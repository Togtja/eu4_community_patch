// modifiers_fast - the idea (a faster CModifier::operator+= that gives the same result) comes from EU4Perf by
// neonbones52 (https://github.com/neonbones52/eu4patch, GPL-3.0) and EU4 Performance Accelerator by nsYW
// (https://github.com/nsYW/EU4-Perf-Accelerator). This implementation is written for the Linux build's code, which
// differs from the Windows build's.
//
// The game (Linux 1.37.5, from the disassembly of CModifier::operator+= and CModifier::AddValue):
//   A CModifier holds (type, value) elements. A dense one keeps the element of type t at index t (0x287 slots,
//   empty slots have type 0x286 = _MODIFIER_NONE_); a sparse one only holds the elements it has.
//   operator+=(src): for each source element i, in order:
//       type  = src[i].type
//       value = (src dense && type <= 0x286) ? src[type].value : src[i].value
//       AddValue(type, value):
//           type == 0x286                -> nothing
//           type <= 0x285 && this dense  -> this[type] = {type, this[type].value + value}
//           otherwise                    -> linear search for the first element of that type: add to it, or
//                                           EmplaceBack({type, value}) (the game's array growth)
//   then _Added.push_back(&src).
//   Adding a dense source (~650 slots) into a sparse modifier therefore searches the destination ~650 times.
//
// The patch: the same additions and appends, in the same order, with the same EmplaceBack and push_back (the game's
// own functions for anything that allocates), but the search is a per-thread index of the destination built once
// per call. Integer additions wrap exactly like the game's. Anything unusual - a modifier added to itself, a negative
// type, a dense source or destination of an unexpected size, or a few searches between sparse modifiers (where the
// game's loop is already cheap) - goes to the game's own code.
//
// Second part, CCountryCachedData::GetModifiers (read whenever anything reads a country's modifiers, on every thread):
//   the game asks IsCalculatingOnLocalThread() - a TBB thread-local lookup - first, and only then checks whether the
//   modifiers are being calculated at all (state == 1). When they are not, it returns them either way. The patch
//   checks the state first and returns them without the lookup; when state == 1 the game's code runs unchanged.
//   (The lookup can create this thread's TBB slot early; TBB creates it on first real use anyway.)
//
// Third part, the cannon count (option cannon_count, idea from Bellows' cannon_merge, MIT; written for the Linux code):
//   CUnit::GetTotalNumOfCannons (the monthly ranking's fleet score, the AI's naval checks) builds, for each ship,
//   CSubUnit::GetAllModifiers: the ship's own modifiers, then += the country's cached modifiers (hundreds of
//   entries), then the leader's and the flagship's; CShip::GetCannons(ship, list, no description) then reads only
//   CModifier::GetValue of 8 types, and the list is thrown away. GetValue is GetRawValue (the dense slot, else the
//   first element of the type) passed through the type's DLC transformer (_Definitions[type] + 0x40), which sees the
//   whole list only when the type has one. So for that one call (recognised by return addresses) the country merge
//   adds only the source elements of those 8 types, in the same order with the same values and the same additions or
//   appends, and records the source in _Added as the game does: the 8 values come out the same. When any of the 8
//   types has a transformer, or the lists are not of the expected shape, the full merge runs. cannon_verify = 1 also
//   builds the full list and compares GetCannons on both.
//
// Self-test: with EU4CP_SELFTEST=modifiers in the environment, Install() first runs the game's operator+= and this
// fast path side by side on thousands of random modifiers built with the game's own constructor and SetValue (before
// main(), see tools/test/selftest.sh), compares every byte the operator can change, and refuses to install on any
// difference.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <new>
#include <string_view>
#include <vector>

#include "core/Config.h"
#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::modifiers_fast {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

constexpr int32_t kNone      = 0x286;   // _MODIFIER_NONE_
constexpr int32_t kDenseSize = 0x287;   // slots in a dense modifier (CModifier::Clear: SetSize(0x287, NONE))
constexpr int32_t kIndexMax  = 1 << 14; // types indexed; larger ones (none in vanilla) are searched linearly
// The index costs a write per destination element; it pays off only with enough searches. Below this many, the
// destination is searched linearly (inline, same first-match rule as the game).
constexpr int32_t kIndexMinLookups = 8;
constexpr int32_t kIndexMinSize    = 32;

struct Element {
    int32_t type;
    int32_t value;
};

struct Layout {
    int32_t dense, addedBegin, addedEnd, addedCap, elements, data, capacity, size;
};

using AddAssignFn   = void* (*)(void* self, const void* other);
using EmplaceBackFn = void (*)(void* array, int32_t* type, int32_t* value);
using GrowInsertFn  = void (*)(void* vector, const void** position, const void** value);

// Set once in Install(), before the hook goes live; read-only afterwards.
Layout L{};
AddAssignFn g_original      = nullptr;
EmplaceBackFn g_emplaceBack = nullptr;
GrowInsertFn g_growInsert   = nullptr;

template<class T>
T& At(const void* object, int32_t offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(const_cast<void*>(object)) + offset);
}

// CPdxHybridArray<SModifierElement>::EmplaceBack where the build has no copy of its own (Windows: operator+= and
// SetValue have it inline). The steps of that inline code: at a full array, grow to max(2 * capacity, count + 1) with
// the game's operator new[], copy, free the old data with the array's own slot 2 (it keeps the count), then append.
using NewArrayFn      = void* (*)(uint64_t bytes);
NewArrayFn g_newArray = nullptr;

// The game's EmplaceBack takes (ModifierType&, CFixedPoint&): the same type as g_emplaceBack, so not const.
void InlineEmplaceBack(void* array, int32_t* type, int32_t* value) { // NOLINT(readability-non-const-parameter)
    Element*& data   = At<Element*>(array, L.data - L.elements);
    int32_t& cap     = At<int32_t>(array, L.capacity - L.elements);
    const auto count = At<int32_t>(array, L.size - L.elements);
    if (count + 1 > cap) {
        const int32_t grown = std::max(cap * 2, count + 1);
        auto* fresh         = static_cast<Element*>(g_newArray(sizeof(Element) * uint64_t(uint32_t(grown))));
        if (count > 0)
            std::memcpy(fresh, data, sizeof(Element) * size_t(count));
        (*reinterpret_cast<void (***)(void*)>(array))[2](array);
        data = fresh;
        cap  = grown;
    }
    data[count]                             = {*type, *value};
    At<int32_t>(array, L.size - L.elements) = count + 1;
}

// type -> position of its first element in the destination; an entry is valid when its stamp is the current
// generation, so a new destination costs no clearing.
struct Index {
    std::vector<uint32_t> stamp   = std::vector<uint32_t>(kIndexMax, 0);
    std::vector<int32_t> position = std::vector<int32_t>(kIndexMax, 0);
    uint32_t generation           = 0;

    void Build(const Element* data, int32_t size) {
        if (++generation == 0) { // wrapped: clear once every 2^32 builds
            std::ranges::fill(stamp, 0);
            generation = 1;
        }
        for (int32_t j = 0; j < size; ++j)
            Set(data[j].type, j);
    }
    void Set(int32_t type, int32_t pos) { // keeps the first occurrence, as the game's linear search finds it
        if (type >= 0 && type < kIndexMax && stamp[type] != generation) {
            stamp[type]    = generation;
            position[type] = pos;
        }
    }
    int32_t Find(int32_t type) const { return stamp[type] == generation ? position[type] : -1; }
};

// initial-exec: a static TLS slot instead of a __tls_get_addr call per access (fine for a library loaded at
// process start; Windows has no such distinction).
#if defined(__GNUC__) && !defined(_WIN32)
#    define EU4CP_FAST_TLS __attribute__((tls_model("initial-exec")))
#else
#    define EU4CP_FAST_TLS
#endif
thread_local Index* t_index EU4CP_FAST_TLS = nullptr;

// Returns false (and changes nothing) when the game's own code should handle the call.
bool FastAddAssign(void* dst, const void* src) {
    if (dst == src)
        return false;
    const int32_t n       = At<int32_t>(src, L.size);
    const Element* s      = At<Element*>(src, L.data);
    const bool srcDense   = At<bool>(src, L.dense);
    const bool dstDense   = At<bool>(dst, L.dense);
    const int32_t dstSize = At<int32_t>(dst, L.size);
    if (n < 0 || dstSize < 0)
        return false;
    if (srcDense && n < kDenseSize)
        return false;
    if (dstDense && dstSize < kDenseSize)
        return false;
    // Validate, and count the elements that will need a search of the destination.
    int32_t lookups = 0;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t type = s[i].type;
        if (type < 0)
            return false;
        lookups += type != kNone && (!dstDense || type >= kNone);
    }

    // The destination can grow by up to `lookups` elements during the call, so count that growth too.
    // A few searches of a sparse destination from a sparse source: the game's own loop is as cheap as ours.
    if (!srcDense && !dstDense && lookups < kIndexMinLookups)
        return false;
    const bool useIndex = lookups >= kIndexMinLookups && dstSize + lookups >= kIndexMinSize;
    if (useIndex && !t_index)
        t_index = new Index(); // per thread, kept for the thread's life
    Index* index    = t_index;
    bool indexBuilt = false;

    for (int32_t i = 0; i < n; ++i) {
        const int32_t type = s[i].type;
        if (type == kNone)
            continue;
        const int32_t value = (srcDense && type <= kNone) ? s[type].value : s[i].value;
        Element* d          = At<Element*>(dst, L.data); // re-read: EmplaceBack may move the array

        if (dstDense && type < kNone) {
            d[type].type  = type;
            d[type].value = int32_t(uint32_t(d[type].value) + uint32_t(value));
            continue;
        }

        int32_t found      = -1;
        const int32_t size = At<int32_t>(dst, L.size);
        if (useIndex && type < kIndexMax) {
            if (!indexBuilt) {
                index->Build(d, size);
                indexBuilt = true;
            }
            found = index->Find(type);
        }
        else {
            for (int32_t j = 0; j < size; ++j)
                if (d[j].type == type) {
                    found = j;
                    break;
                }
        }
        if (found >= 0) {
            d[found].value = int32_t(uint32_t(d[found].value) + uint32_t(value));
        }
        else {
            int32_t t = type, v = value;
            g_emplaceBack(&At<char>(dst, L.elements), &t, &v);
            if (indexBuilt)
                index->Set(type, At<int32_t>(dst, L.size) - 1);
        }
    }

    // _Added.push_back(&src)
    const void**& end = At<const void**>(dst, L.addedEnd);
    if (end != At<const void**>(dst, L.addedCap)) {
        *end = src;
        ++end;
    }
    else {
        const void* p = src;
        g_growInsert(&At<char>(dst, L.addedBegin), end, &p);
    }
    return true;
}

// GetModifiers: offsets set in Install().
int32_t g_cachedModifiers = 0, g_modifiersState = 0;
using GetModifiersFn                  = void* (*)(const void* self);
GetModifiersFn g_getModifiersOriginal = nullptr;
constexpr int32_t kCalculating        = 1;

void* GetModifiersDetour(const void* self) {
    char* modifiers = static_cast<char*>(const_cast<void*>(self)) + g_cachedModifiers;
    if (On() && *reinterpret_cast<const int32_t*>(modifiers + g_modifiersState) != kCalculating)
        return modifiers;
    return g_getModifiersOriginal(self);
}

// --- cannon count -------------------------------------------------------------------------------------------
constexpr int32_t kCannonTypes[] = {0x15b, 0x15c, 0x1fa, 0x201, 0x202, 0x203, 0x204, 0x23f}; // CShip::GetCannons
bool IsCannonType(int32_t t) {
    for (int32_t c : kCannonTypes)
        if (t == c)
            return true;
    return false;
}
using GetAllModifiersFn             = void* (*)(void* result, const void* subUnit, bool a, bool b);
using GetCannonsFn                  = int32_t (*)(const void* ship, const void* modifier, void* description);
using ModifierDtorFn                = void (*)(void* modifier);
GetAllModifiersFn g_getAllModifiers = nullptr;
GetCannonsFn g_getCannons           = nullptr;
ModifierDtorFn g_modifierDtor       = nullptr;
const void* g_cannonsReturn         = nullptr; // in CUnit::GetTotalNumOfCannons, after its GetAllModifiers call
const void* g_countryMergeReturn    = nullptr; // after the country's += (in GetAllModifiers, else in the count)
bool g_cannonDirect                 = false;   // that += is in GetTotalNumOfCannons itself (GetAllModifiers inlined)
char* const* g_definitions          = nullptr; // CModifier::_Definitions (an array of 0x60-byte entries)
int32_t g_definitionSize = 0, g_definitionTransformer = 0;
bool g_cannonVerify = false;
std::atomic<bool> g_cannonOff{false};
std::atomic<uint64_t> g_cannonCalls{0}, g_cannonFiltered{0}, g_cannonFull{0}, g_cannonChecked{0}, g_cannonDiffer{0};
thread_local bool t_cannonOnly EU4CP_FAST_TLS     = false;
thread_local bool t_cannonFullOnly EU4CP_FAST_TLS = false; // direct mode's verify: this count runs unreduced
using TotalCannonsFn                              = int (*)(const void* unit);
TotalCannonsFn g_totalCannons                     = nullptr;

bool CannonTypesPlain() {
    const char* defs = *g_definitions;
    if (!defs)
        return false;
    for (int32_t t : kCannonTypes)
        if (*reinterpret_cast<void* const*>(defs + size_t(t) * size_t(g_definitionSize) + g_definitionTransformer))
            return false;
    return true;
}

// The game's operator+= restricted to the source elements of the cannon types (see the header). False: full merge.
bool CannonAddAssign(void* dst, const void* src) {
    if (dst == src)
        return false;
    const int32_t n     = At<int32_t>(src, L.size);
    const Element* s    = At<Element*>(src, L.data);
    const bool srcDense = At<bool>(src, L.dense);
    const bool dstDense = At<bool>(dst, L.dense);
    if (n < 0 || At<int32_t>(dst, L.size) < 0)
        return false;
    if (srcDense && n < kDenseSize)
        return false;
    if (dstDense && At<int32_t>(dst, L.size) < kDenseSize)
        return false;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t type = s[i].type;
        if (!IsCannonType(type))
            continue;
        const int32_t value = srcDense ? s[type].value : s[i].value; // cannon types are < kNone
        Element* d          = At<Element*>(dst, L.data);
        if (dstDense) {
            d[type].type  = type;
            d[type].value = int32_t(uint32_t(d[type].value) + uint32_t(value));
            continue;
        }
        const int32_t size = At<int32_t>(dst, L.size);
        int32_t found      = -1;
        for (int32_t j = 0; j < size; ++j)
            if (d[j].type == type) {
                found = j;
                break;
            }
        if (found >= 0) {
            d[found].value = int32_t(uint32_t(d[found].value) + uint32_t(value));
        }
        else {
            int32_t t = type, v = value;
            g_emplaceBack(&At<char>(dst, L.elements), &t, &v);
        }
    }
    const void**& end = At<const void**>(dst, L.addedEnd);
    if (end != At<const void**>(dst, L.addedCap)) {
        *end = src;
        ++end;
    }
    else {
        const void* p = src;
        g_growInsert(&At<char>(dst, L.addedBegin), end, &p);
    }
    return true;
}

void* GetAllModifiersDetour(void* result, const void* subUnit, bool a, bool b) {
    if (__builtin_return_address(0) != g_cannonsReturn || !On() || g_cannonOff.load(std::memory_order_relaxed))
        return g_getAllModifiers(result, subUnit, a, b);
    g_cannonCalls.fetch_add(1, std::memory_order_relaxed);
    if (!CannonTypesPlain()) {
        g_cannonFull.fetch_add(1, std::memory_order_relaxed);
        return g_getAllModifiers(result, subUnit, a, b);
    }
    t_cannonOnly = true;
    g_getAllModifiers(result, subUnit, a, b);
    t_cannonOnly = false;
    if (g_cannonVerify) {
        alignas(16) unsigned char full[0x100]; // a CModifier is 0xb8 bytes
        g_getAllModifiers(full, subUnit, a, b);
        const int32_t game = g_getCannons(subUnit, full, nullptr), ours = g_getCannons(subUnit, result, nullptr);
        g_modifierDtor(full);
        g_cannonChecked.fetch_add(1, std::memory_order_relaxed);
        if (game != ours) {
            g_cannonOff.store(true);
            if (g_cannonDiffer.fetch_add(1) == 0)
                log::Error("modifiers_fast: cannon count differs ({} cannons, the game's list gives {}); cannon_count off",
                           ours,
                           game);
        }
    }
    return result;
}

// The country's += in a ship's cannon count: true if reduced to the cannon types. Where GetAllModifiers is inlined,
// that += is reached only from the count, so this is where the call is counted and the definitions checked.
bool CannonMerge(void* self, const void* other) {
    if (g_cannonDirect) {
        if (t_cannonFullOnly || g_cannonOff.load(std::memory_order_relaxed))
            return false;
        g_cannonCalls.fetch_add(1, std::memory_order_relaxed);
        if (!CannonTypesPlain()) {
            g_cannonFull.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
    }
    else if (!t_cannonOnly) {
        return false;
    }
    if (CannonAddAssign(self, other)) {
        g_cannonFiltered.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    g_cannonFull.fetch_add(1, std::memory_order_relaxed);
    return false;
}

// Direct mode's cannon_verify: each count runs twice, as the game does and reduced; the game's value is returned.
int TotalCannonsVerifyDetour(const void* unit) {
    t_cannonFullOnly = true;
    const int game   = g_totalCannons(unit);
    t_cannonFullOnly = false;
    const int ours   = g_totalCannons(unit);
    g_cannonChecked.fetch_add(1, std::memory_order_relaxed);
    if (game != ours && g_cannonDiffer.fetch_add(1) < 5)
        log::Error("modifiers_fast: cannon count differs ({} cannons, the game's list gives {})", ours, game);
    return game;
}

void* AddAssignDetour(void* self, const void* other) {
    if (!On())
        return g_original(self, other);
    if (__builtin_return_address(0) == g_countryMergeReturn && CannonMerge(self, other))
        return self;
    if (FastAddAssign(self, other))
        return self;
    return g_original(self, other);
}

// ---------------------------------------------------------------------------------------------------------------
// Self-test against the game's own operator+=.

struct SelfTestFns {
    void (*construct)(void*);
    void (*destruct)(void*);
    void (*makeDense)(void*);
    void (*setValue)(void*, int32_t type, const int32_t* value);
};

// Where the constructor, MakeDenseAndClear and SetValue are inlined (Windows), the self-test does their part: the
// object as the inlined constructor leaves it (zeroed, the element array's vtable, its 8 elements inline after the
// count), the dense flag then the game's Clear, and SetValue's rule (the dense slot below _MODIFIER_NONE_, else the
// first element of the type, else a new one).
void* g_elementsVtable = nullptr;
void (*g_clear)(void*) = nullptr;

void OwnConstruct(void* m) { // m is zeroed (NewModifier)
    At<void*>(m, L.elements)   = g_elementsVtable;
    At<Element*>(m, L.data)    = reinterpret_cast<Element*>(static_cast<char*>(m) + L.data + 16);
    At<int32_t>(m, L.capacity) = 8;
}
void OwnMakeDense(void* m) {
    At<bool>(m, L.dense) = true;
    g_clear(m);
}
void OwnSetValue(void* m, int32_t type, const int32_t* value) {
    if (type == kNone)
        return;
    Element* d = At<Element*>(m, L.data);
    if (type < kNone && At<bool>(m, L.dense)) {
        d[type] = {type, *value};
        return;
    }
    for (int32_t j = 0; j < At<int32_t>(m, L.size); ++j)
        if (d[j].type == type) {
            d[j].value = *value;
            return;
        }
    int32_t t = type, v = *value;
    g_emplaceBack(&At<char>(m, L.elements), &t, &v);
}

// What CShip::GetCannons reads of a type: the dense slot, else the first element of the type.
int32_t CannonValue(const void* m, int32_t type) {
    const Element* d = At<Element*>(m, L.data);
    if (At<bool>(m, L.dense))
        return d[type].value;
    for (int32_t j = 0; j < At<int32_t>(m, L.size); ++j)
        if (d[j].type == type)
            return d[j].value;
    return 0;
}

struct Rng {
    uint64_t s = 0x9E3779B97F4A7C15ull;
    uint32_t Next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return uint32_t(s >> 11);
    }
    uint32_t Below(uint32_t n) { return Next() % n; }
};

constexpr size_t kObjectBytes = 0x100; // CModifier is 0xb8 bytes (CModifier::CModifier)

void* NewModifier(const SelfTestFns& f) {
    void* p = ::operator new(kObjectBytes, std::align_val_t(16));
    std::memset(p, 0, kObjectBytes);
    f.construct(p);
    return p;
}
void DeleteModifier(const SelfTestFns& f, void* p) {
    f.destruct(p);
    ::operator delete(p, std::align_val_t(16));
}

// Fills `m` with a random set of values; the same seed gives the same modifier. sizeClass: 0 = 1-4 values,
// 1 = up to 40, 2 = up to 200, 3 = 200-700, -1 = any of these.
void Fill(const SelfTestFns& f, void* m, uint64_t seed, bool dense, int sizeClass = -1) {
    Rng r{seed};
    if (dense)
        f.makeDense(m);
    const uint32_t kind  = sizeClass < 0 ? r.Below(4) : uint32_t(sizeClass);
    const uint32_t count = kind == 0 ? 1 + r.Below(4) : kind == 1 ? r.Below(40) : kind == 2 ? r.Below(200) : 200 + r.Below(500);
    for (uint32_t k = 0; k < count; ++k) {
        int32_t type;
        const uint32_t pick = r.Below(100);
        if (pick < 90)
            type = int32_t(r.Below(kNone)); // ordinary types
        else if (pick < 95)
            type = kNone + 1 + int32_t(r.Below(64)); // beyond the dense range
        else
            type = int32_t(r.Below(24));                       // repeats of a few types
        int32_t value = int32_t(r.Next()) >> int(r.Below(24)); // wide range, both signs, overflow possible
        f.setValue(m, type, &value);
    }
    // SetValue never repeats a type, but the array itself allows it: sometimes append duplicates directly, so the
    // "first element of that type" rule is exercised too.
    if (!dense && r.Below(4) == 0) {
        const uint32_t dups = 1 + r.Below(6);
        for (uint32_t k = 0; k < dups; ++k) {
            int32_t type = int32_t(r.Below(24)), value = int32_t(r.Next()) >> 8;
            g_emplaceBack(&At<char>(m, L.elements), &type, &value);
        }
    }
}

// Compares what operator+= can change: dense flag, elements (count, capacity, bytes), the _Added list.
bool Same(const void* a, const void* b, std::string& why) {
    if (At<bool>(a, L.dense) != At<bool>(b, L.dense))
        return why = "dense flag", false;
    const int32_t na = At<int32_t>(a, L.size), nb = At<int32_t>(b, L.size);
    if (na != nb)
        return why = std::format("size {} vs {}", na, nb), false;
    if (At<int32_t>(a, L.capacity) != At<int32_t>(b, L.capacity))
        return why = std::format("capacity {} vs {}", At<int32_t>(a, L.capacity), At<int32_t>(b, L.capacity)), false;
    if (na > 0 && std::memcmp(At<Element*>(a, L.data), At<Element*>(b, L.data), size_t(na) * sizeof(Element)) != 0)
        return why = "element bytes", false;
    const auto addedA = At<const void**>(a, L.addedEnd) - At<const void**>(a, L.addedBegin);
    const auto addedB = At<const void**>(b, L.addedEnd) - At<const void**>(b, L.addedBegin);
    if (addedA != addedB)
        return why = "_Added size", false;
    return true;
}

bool RunSelfTest(const GameBinding& game) {
    SelfTestFns f{
        reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_Construct)),
        reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_Destruct)),
        reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_MakeDenseAndClear)),
        reinterpret_cast<void (*)(void*, int32_t, const int32_t*)>(game.Get(GameFn::CModifier_SetValue)),
    };
    if (!f.construct && game.Has(GameVar::CModifier_ElementsVtable) && game.Has(GameFn::CModifier_Clear)) {
        g_elementsVtable = game.Get(GameVar::CModifier_ElementsVtable);
        g_clear          = reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_Clear));
        f.construct      = &OwnConstruct;
        f.makeDense      = &OwnMakeDense;
        f.setValue       = &OwnSetValue;
    }
    if (!f.construct || !f.destruct || !f.makeDense || !f.setValue) {
        log::Error("modifiers_fast self-test: a CModifier helper is missing");
        return false;
    }
    // Scenarios, each timed on its own (game's code vs ours):
    struct Scenario {
        const char* name;
        int dstDense, dstSize, srcDense, srcSize; // -1 = random
    };
    constexpr Scenario kScenarios[] = {
        {"mixed", -1, -1, -1, -1},
        {"tiny sparse -> large sparse", 0, 3, 0, 0},
        {"dense -> sparse", 0, -1, 1, -1},
        {"dense -> dense", 1, -1, 1, -1},
        {"sparse -> dense", 1, -1, 0, -1},
        {"sparse -> sparse", 0, -1, 0, -1},
    };
    constexpr int kScenarioCount = int(std::size(kScenarios));
    constexpr int kCases         = 6000;
    int fast = 0, cannonFast = 0, failures = 0;
    using Clock = std::chrono::steady_clock;
    Clock::duration gameTime[kScenarioCount]{}, ourTime[kScenarioCount]{};
    Rng r{12345};
    for (int c = 0; c < kCases && failures < 5; ++c) {
        const int sc             = c % kScenarioCount;
        const Scenario& scenario = kScenarios[sc];
        const bool dstDense      = scenario.dstDense < 0 ? r.Below(2) : scenario.dstDense;
        const bool selfAdd       = sc == 0 && r.Below(50) == 0;
        const uint64_t dstSeed   = r.Next() | uint64_t(c) << 32;
        void* a                  = NewModifier(f);
        void* b                  = NewModifier(f);
        void* cannon             = NewModifier(f); // the cannon count's merge: only the 8 values the count reads
        Fill(f, a, dstSeed, dstDense, scenario.dstSize);
        Fill(f, b, dstSeed, dstDense, scenario.dstSize);
        Fill(f, cannon, dstSeed, dstDense, scenario.dstSize);

        // One to four sources added in a row, each into both destinations: the game's code into `a`, ours into `b`.
        const int adds = 1 + int(r.Below(4));
        std::vector<void*> sources;
        for (int k = 0; k < adds; ++k) {
            if (selfAdd) {
                g_original(a, a);
                AddAssignDetour(b, b);
                continue;
            }
            void* src = NewModifier(f);
            Fill(f, src, r.Next() | uint64_t(k) << 40, scenario.srcDense < 0 ? r.Below(2) : scenario.srcDense, scenario.srcSize);
            sources.push_back(src);
            auto t0 = Clock::now();
            g_original(a, src);
            auto t1 = Clock::now();
            fast += FastAddAssign(b, src) ? 1 : (g_original(b, src), 0);
            auto t2 = Clock::now();
            cannonFast += CannonAddAssign(cannon, src) ? 1 : (g_original(cannon, src), 0);
            gameTime[sc] += t1 - t0;
            ourTime[sc] += t2 - t1;
        }
        if (!selfAdd)
            for (int32_t type : kCannonTypes)
                if (CannonValue(a, type) != CannonValue(cannon, type)) {
                    ++failures;
                    log::Error("modifiers_fast self-test: case {} ({}): cannon type {:#x} is {} after the cannon "
                               "merge, {} after the game's",
                               c,
                               scenario.name,
                               type,
                               CannonValue(cannon, type),
                               CannonValue(a, type));
                    break;
                }
        std::string why;
        if (!Same(a, b, why)) {
            ++failures;
            log::Error("modifiers_fast self-test: case {} ({}) differs: {}", c, scenario.name, why);
        }
        else {
            // Also the _Added pointers themselves: both must list the same source objects in the same order.
            const void** pa  = At<const void**>(a, L.addedBegin);
            const void** pb  = At<const void**>(b, L.addedBegin);
            const auto count = At<const void**>(a, L.addedEnd) - pa;
            for (ptrdiff_t k = 0; k < count; ++k)
                if (pa[k] != pb[k] && !selfAdd) {
                    ++failures;
                    log::Error("modifiers_fast self-test: case {} differs (_Added[{}])", c, k);
                    break;
                }
        }
        DeleteModifier(f, a);
        DeleteModifier(f, b);
        DeleteModifier(f, cannon);
        for (void* s : sources)
            DeleteModifier(f, s);
    }
    if (failures) {
        log::Error("modifiers_fast self-test: FAILED ({} differing case(s)); patch not installed", failures);
        return false;
    }
    const auto ms = [](Clock::duration d) {
        return std::chrono::duration<double, std::milli>(d).count();
    };
    log::Info("modifiers_fast self-test: {} cases identical to the game's operator+= ({} additions on the fast path); "
              "the cannon merge gives the game's 8 cannon values in every case ({} reduced merges)",
              kCases,
              fast,
              cannonFast);
    for (int k = 0; k < kScenarioCount; ++k)
        log::Info("modifiers_fast self-test:   {:28} game {:7.2f} ms, patch {:7.2f} ms ({:.1f}x)",
                  kScenarios[k].name,
                  ms(gameTime[k]),
                  ms(ourTime[k]),
                  ms(ourTime[k]) > 0 ? ms(gameTime[k]) / ms(ourTime[k]) : 0.0);
    return true;
}

bool SelfTestRequested() {
    const char* env = std::getenv("EU4CP_SELFTEST");
    return env && std::string_view(env).find("modifiers") != std::string_view::npos;
}

} // namespace

// "call rel32" just before `ret`, to `target`?
static bool CallsBefore(const void* ret, const void* target) {
    const auto* r = static_cast<const uint8_t*>(ret);
    int32_t rel   = 0;
    std::memcpy(&rel, r - 4, 4);
    return r[-5] == 0xe8 && r + rel == target;
}

void DeclareOptions(Config& config) {
    config.Declare("modifiers_fast",
                   "cannon_count",
                   "1",
                   "1 = counting a ship's cannons (monthly fleet score, AI naval checks) merges only the 8 modifier "
                   "types the count reads (idea from Bellows' cannon_merge); same counts");
    config.Declare("modifiers_fast",
                   "cannon_verify",
                   "0",
                   "1 = also build each ship's full list and compare the cannon count (slower; for testing)");
}

void Report() {
    if (!g_cannonCalls.load())
        return;
    log::Info("modifiers_fast: cannon count: {} ships, {} country merges reduced to the cannon types, {} full; "
              "verify: {} checked, {} differ",
              g_cannonCalls.load(),
              g_cannonFiltered.load(),
              g_cannonFull.load(),
              g_cannonChecked.load(),
              g_cannonDiffer.load());
}

// Where the count calls GetAllModifiers (Linux), that call is hooked and marks the thread while it runs; where
// GetAllModifiers is inlined (Windows), the country's += is in the count itself, so its return address is enough.
static void InstallCannonCount(PatchContext& ctx) {
    const auto& g           = ctx.game;
    g_definitions           = g.As<char*>(GameVar::CModifier_Definitions);
    g_definitionSize        = g.Offset(GameField::ModifierDefinition_Size);
    g_definitionTransformer = g.Offset(GameField::ModifierDefinition_Transformer);
    const auto* cannons     = static_cast<const uint8_t*>(g.Get(GameFn::CUnit_GetTotalNumOfCannons));
    void* const addAssign   = g.Get(GameFn::CModifier_AddAssign);
    if (cannons && g.Has(GameFn::CSubUnit_GetAllModifiers) && g.Has(GameFn::CShip_GetCannons) &&
        g.Has(GameFn::CModifier_Destructor) && g.Has(GameField::CUnit_GetTotalNumOfCannons_AllModifiersReturn) &&
        g.Has(GameField::CSubUnit_GetAllModifiers_CountryMergeReturn)) {
        g_cannonVerify  = ctx.config.GetBool("modifiers_fast", "cannon_verify");
        g_getCannons    = reinterpret_cast<GetCannonsFn>(g.Get(GameFn::CShip_GetCannons));
        g_modifierDtor  = reinterpret_cast<ModifierDtorFn>(g.Get(GameFn::CModifier_Destructor));
        void* all       = g.Get(GameFn::CSubUnit_GetAllModifiers);
        g_cannonsReturn = cannons + g.Offset(GameField::CUnit_GetTotalNumOfCannons_AllModifiersReturn);
        g_countryMergeReturn =
            static_cast<const uint8_t*>(all) + g.Offset(GameField::CSubUnit_GetAllModifiers_CountryMergeReturn);
        if (!CallsBefore(g_cannonsReturn, all) || !CallsBefore(g_countryMergeReturn, addAssign)) {
            g_countryMergeReturn = nullptr;
            log::Error("modifiers_fast: the cannon count's calls are not where expected; cannon_count not installed");
            return;
        }
        ctx.hooks.Add(all, &GetAllModifiersDetour, &g_getAllModifiers, "CSubUnit::GetAllModifiers");
        return;
    }
    if (cannons && g.Has(GameField::CUnit_GetTotalNumOfCannons_CountryMergeReturn)) {
        const void* ret = cannons + g.Offset(GameField::CUnit_GetTotalNumOfCannons_CountryMergeReturn);
        if (!CallsBefore(ret, addAssign)) {
            log::Error("modifiers_fast: the cannon count's += is not where expected; cannon_count not installed");
            return;
        }
        g_cannonDirect       = true;
        g_countryMergeReturn = ret;
        if (ctx.config.GetBool("modifiers_fast", "cannon_verify"))
            ctx.hooks.Add(const_cast<uint8_t*>(cannons),
                          &TotalCannonsVerifyDetour,
                          &g_totalCannons,
                          "CUnit::GetTotalNumOfCannons");
        return;
    }
    log::Warn("modifiers_fast: this build's cannon count is not known; cannon_count left to the game");
}

bool Install(PatchContext& ctx) {
    g_on = ctx.on;
    static_assert(sizeof(Element) == 8);
    const auto& g = ctx.game;
    L             = {g.Offset(GameField::CModifier_bDense),
                     g.Offset(GameField::CModifier_AddedBegin),
                     g.Offset(GameField::CModifier_AddedEnd),
                     g.Offset(GameField::CModifier_AddedCap),
                     g.Offset(GameField::CModifier_Elements),
                     g.Offset(GameField::CModifier_ElementsData),
                     g.Offset(GameField::CModifier_ElementsCapacity),
                     g.Offset(GameField::CModifier_ElementsSize)};
    g_original    = reinterpret_cast<AddAssignFn>(g.Get(GameFn::CModifier_AddAssign));
    g_growInsert  = reinterpret_cast<GrowInsertFn>(g.Get(GameFn::CModifier_AddedGrowInsert));
    if (g.Has(GameFn::CModifier_ElementsEmplaceBack)) {
        g_emplaceBack = reinterpret_cast<EmplaceBackFn>(g.Get(GameFn::CModifier_ElementsEmplaceBack));
    }
    else if (g.Has(GameFn::Game_OperatorNewArray)) {
        g_newArray    = reinterpret_cast<NewArrayFn>(g.Get(GameFn::Game_OperatorNewArray));
        g_emplaceBack = &InlineEmplaceBack;
    }
    else {
        log::Error("modifiers_fast: neither EmplaceBack nor operator new[] is known; not installed");
        return false;
    }

    // Before the hook: g_original is still the game's untouched function.
    if (SelfTestRequested() && !RunSelfTest(g))
        return false;

    AddAssignFn trampoline = nullptr;
    if (!ctx.hooks.Add(g.Get(GameFn::CModifier_AddAssign), &AddAssignDetour, &trampoline, "CModifier::operator+="))
        return false;
    // The detour calls the original through the trampoline once installed; the runtime installs right after this.
    g_original = trampoline;

    if (ctx.config.GetBool("modifiers_fast", "cannon_count"))
        InstallCannonCount(ctx);

    g_cachedModifiers = g.Offset(GameField::CCountryCachedData_Modifiers);
    g_modifiersState  = g.Offset(GameField::CCountryModifiers_State);
    return ctx.hooks.Add(g.Get(GameFn::CCountryCachedData_GetModifiers),
                         &GetModifiersDetour,
                         &g_getModifiersOriginal,
                         "CCountryCachedData::GetModifiers");
}

} // namespace eu4cp::modifiers_fast
