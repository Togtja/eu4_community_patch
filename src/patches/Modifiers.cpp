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
// type, a dense source or destination of an unexpected size, or a small sparse case with nothing to gain - goes to
// the game's own code.
//
// Self-test: with EU4CP_SELFTEST=modifiers in the environment, Install() first runs the game's operator+= and this
// fast path side by side on thousands of random modifiers built with the game's own constructor and SetValue (before
// main(), see tools/check_in_game.sh), compares every byte the operator can change, and refuses to install on any
// difference.

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <new>
#include <string_view>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::modifiers_fast {
namespace {

constexpr int32_t kNone = 0x286;        // _MODIFIER_NONE_
constexpr int32_t kDenseSize = 0x287;   // slots in a dense modifier (CModifier::Clear: SetSize(0x287, NONE))
constexpr int32_t kIndexMax = 1 << 14;  // types indexed; larger ones (none in vanilla) are searched linearly
constexpr int64_t kMinWork = 64;        // sparse into sparse below this many comparisons: the game's code

struct Element {
  int32_t type;
  int32_t value;
};

struct Layout {
  int32_t dense, addedBegin, addedEnd, addedCap, elements, data, capacity, size;
};

using AddAssignFn = void* (*)(void* self, const void* other);
using EmplaceBackFn = void (*)(void* array, int32_t* type, int32_t* value);
using GrowInsertFn = void (*)(void* vector, const void** position, const void** value);

// Set once in Install(), before the hook goes live; read-only afterwards.
Layout L{};
AddAssignFn g_original = nullptr;
EmplaceBackFn g_emplaceBack = nullptr;
GrowInsertFn g_growInsert = nullptr;

template <class T>
T& At(const void* object, int32_t offset) {
  return *reinterpret_cast<T*>(static_cast<char*>(const_cast<void*>(object)) + offset);
}

// type -> position of its first element in the destination; an entry is valid when its stamp is the current
// generation, so a new destination costs no clearing.
struct Index {
  std::vector<uint32_t> stamp = std::vector<uint32_t>(kIndexMax, 0);
  std::vector<int32_t> position = std::vector<int32_t>(kIndexMax, 0);
  uint32_t generation = 0;

  void Build(const Element* data, int32_t size) {
    if (++generation == 0) {  // wrapped: clear once every 2^32 builds
      std::fill(stamp.begin(), stamp.end(), 0);
      generation = 1;
    }
    for (int32_t j = 0; j < size; ++j) Set(data[j].type, j);
  }
  void Set(int32_t type, int32_t pos) {  // keeps the first occurrence, as the game's linear search finds it
    if (type >= 0 && type < kIndexMax && stamp[type] != generation) {
      stamp[type] = generation;
      position[type] = pos;
    }
  }
  int32_t Find(int32_t type) const { return stamp[type] == generation ? position[type] : -1; }
};

thread_local Index* t_index = nullptr;

// Returns false (and changes nothing) when the game's own code should handle the call.
bool FastAddAssign(void* dst, const void* src) {
  if (dst == src) return false;
  const int32_t n = At<int32_t>(src, L.size);
  const Element* s = At<Element*>(src, L.data);
  const bool srcDense = At<bool>(src, L.dense);
  const bool dstDense = At<bool>(dst, L.dense);
  const int32_t dstSize = At<int32_t>(dst, L.size);
  if (n < 0 || dstSize < 0) return false;
  if (srcDense && n < kDenseSize) return false;
  if (dstDense && dstSize < kDenseSize) return false;
  if (!srcDense && !dstDense && int64_t(n) * dstSize < kMinWork) return false;
  for (int32_t i = 0; i < n; ++i)
    if (s[i].type < 0) return false;

  if (!t_index) t_index = new Index();  // per thread, kept for the thread's life
  Index& index = *t_index;
  bool indexBuilt = false;

  for (int32_t i = 0; i < n; ++i) {
    const int32_t type = s[i].type;
    if (type == kNone) continue;
    const int32_t value = (srcDense && type <= kNone) ? s[type].value : s[i].value;
    Element* d = At<Element*>(dst, L.data);  // re-read: EmplaceBack may move the array

    if (dstDense && type < kNone) {
      d[type].type = type;
      d[type].value = int32_t(uint32_t(d[type].value) + uint32_t(value));
      continue;
    }

    int32_t found = -1;
    const int32_t size = At<int32_t>(dst, L.size);
    if (type < kIndexMax) {
      if (!indexBuilt) {
        index.Build(d, size);
        indexBuilt = true;
      }
      found = index.Find(type);
    } else {
      for (int32_t j = 0; j < size; ++j)
        if (d[j].type == type) {
          found = j;
          break;
        }
    }
    if (found >= 0) {
      d[found].value = int32_t(uint32_t(d[found].value) + uint32_t(value));
    } else {
      int32_t t = type, v = value;
      g_emplaceBack(&At<char>(dst, L.elements), &t, &v);
      if (indexBuilt) index.Set(type, At<int32_t>(dst, L.size) - 1);
    }
  }

  // _Added.push_back(&src)
  const void**& end = At<const void**>(dst, L.addedEnd);
  if (end != At<const void**>(dst, L.addedCap)) {
    *end = src;
    ++end;
  } else {
    const void* p = src;
    g_growInsert(&At<char>(dst, L.addedBegin), end, &p);
  }
  return true;
}

void* AddAssignDetour(void* self, const void* other) {
  if (FastAddAssign(self, other)) return self;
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

constexpr size_t kObjectBytes = 0x100;  // CModifier is 0xb8 bytes (CModifier::CModifier)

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

// Fills `m` with a random set of values; the same seed gives the same modifier.
void Fill(const SelfTestFns& f, void* m, uint64_t seed, bool dense) {
  Rng r{seed};
  if (dense) f.makeDense(m);
  const uint32_t kind = r.Below(4);
  const uint32_t count = kind == 0 ? r.Below(4) : kind == 1 ? r.Below(40) : kind == 2 ? r.Below(200) : r.Below(700);
  for (uint32_t k = 0; k < count; ++k) {
    int32_t type;
    const uint32_t pick = r.Below(100);
    if (pick < 90) type = int32_t(r.Below(kNone));                // ordinary types
    else if (pick < 95) type = kNone + 1 + int32_t(r.Below(64));  // beyond the dense range
    else type = int32_t(r.Below(24));                             // repeats of a few types
    int32_t value = int32_t(r.Next()) >> int(r.Below(24));  // wide range, both signs, overflow possible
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
  if (At<bool>(a, L.dense) != At<bool>(b, L.dense)) return why = "dense flag", false;
  const int32_t na = At<int32_t>(a, L.size), nb = At<int32_t>(b, L.size);
  if (na != nb) return why = std::format("size {} vs {}", na, nb), false;
  if (At<int32_t>(a, L.capacity) != At<int32_t>(b, L.capacity))
    return why = std::format("capacity {} vs {}", At<int32_t>(a, L.capacity), At<int32_t>(b, L.capacity)), false;
  if (na > 0 && std::memcmp(At<Element*>(a, L.data), At<Element*>(b, L.data), size_t(na) * sizeof(Element)) != 0)
    return why = "element bytes", false;
  const auto addedA = At<const void**>(a, L.addedEnd) - At<const void**>(a, L.addedBegin);
  const auto addedB = At<const void**>(b, L.addedEnd) - At<const void**>(b, L.addedBegin);
  if (addedA != addedB) return why = "_Added size", false;
  return true;
}

bool RunSelfTest(const GameBinding& game) {
  const SelfTestFns f{
      reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_Construct)),
      reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_Destruct)),
      reinterpret_cast<void (*)(void*)>(game.Get(GameFn::CModifier_MakeDenseAndClear)),
      reinterpret_cast<void (*)(void*, int32_t, const int32_t*)>(game.Get(GameFn::CModifier_SetValue)),
  };
  if (!f.construct || !f.destruct || !f.makeDense || !f.setValue) {
    log::Error("modifiers_fast self-test: a CModifier helper is missing");
    return false;
  }
  constexpr int kCases = 4000;
  int fast = 0, failures = 0;
  using Clock = std::chrono::steady_clock;
  Clock::duration gameTime{}, ourTime{};
  Rng r{12345};
  for (int c = 0; c < kCases && failures < 5; ++c) {
    const bool dstDense = r.Below(2), selfAdd = r.Below(50) == 0;
    const uint64_t dstSeed = r.Next() | uint64_t(c) << 32;
    void* a = NewModifier(f);
    void* b = NewModifier(f);
    Fill(f, a, dstSeed, dstDense);
    Fill(f, b, dstSeed, dstDense);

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
      Fill(f, src, r.Next() | uint64_t(k) << 40, r.Below(2));
      sources.push_back(src);
      auto t0 = Clock::now();
      g_original(a, src);
      auto t1 = Clock::now();
      fast += FastAddAssign(b, src) ? 1 : (g_original(b, src), 0);
      auto t2 = Clock::now();
      gameTime += t1 - t0;
      ourTime += t2 - t1;
    }
    std::string why;
    if (!Same(a, b, why)) {
      ++failures;
      log::Error("modifiers_fast self-test: case {} differs ({}): dst {}", c, why, dstDense ? "dense" : "sparse");
    } else {
      // Also the _Added pointers themselves: both must list the same source objects in the same order.
      const void** pa = At<const void**>(a, L.addedBegin);
      const void** pb = At<const void**>(b, L.addedBegin);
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
    for (void* s : sources) DeleteModifier(f, s);
  }
  if (failures) {
    log::Error("modifiers_fast self-test: FAILED ({} differing case(s)); patch not installed", failures);
    return false;
  }
  const auto ms = [](Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); };
  log::Info("modifiers_fast self-test: {} cases identical to the game's operator+= ({} additions on the fast path); "
            "time {:.1f} ms -> {:.1f} ms",
            kCases, fast, ms(gameTime), ms(ourTime));
  return true;
}

bool SelfTestRequested() {
  const char* env = std::getenv("EU4CP_SELFTEST");
  return env && std::string_view(env).find("modifiers") != std::string_view::npos;
}

}  // namespace

bool Install(PatchContext& ctx) {
  static_assert(sizeof(Element) == 8);
  const auto& g = ctx.game;
  L = {g.Offset(GameField::CModifier_bDense),       g.Offset(GameField::CModifier_AddedBegin),
       g.Offset(GameField::CModifier_AddedEnd),     g.Offset(GameField::CModifier_AddedCap),
       g.Offset(GameField::CModifier_Elements),     g.Offset(GameField::CModifier_ElementsData),
       g.Offset(GameField::CModifier_ElementsCapacity), g.Offset(GameField::CModifier_ElementsSize)};
  g_original = reinterpret_cast<AddAssignFn>(g.Get(GameFn::CModifier_AddAssign));
  g_emplaceBack = reinterpret_cast<EmplaceBackFn>(g.Get(GameFn::CModifier_ElementsEmplaceBack));
  g_growInsert = reinterpret_cast<GrowInsertFn>(g.Get(GameFn::CModifier_AddedGrowInsert));

  // Before the hook: g_original is still the game's untouched function.
  if (SelfTestRequested() && !RunSelfTest(g)) return false;

  AddAssignFn trampoline = nullptr;
  if (!ctx.hooks.Add(g.Get(GameFn::CModifier_AddAssign), &AddAssignDetour, &trampoline, "CModifier::operator+="))
    return false;
  // The detour calls the original through the trampoline once installed; the runtime installs right after this.
  g_original = trampoline;
  return true;
}

}  // namespace eu4cp::modifiers_fast
