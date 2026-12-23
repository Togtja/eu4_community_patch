// save_numbers - the idea (numbers in a binary save written without the text round trip) is EU4Perf's by neonbones52
// (https://github.com/neonbones52/eu4patch, src/patches/SaveWriter.cpp, GPL-3.0); on the Linux build the patch sits
// where every number passes: the CToken constructors and CWriter::Write(const CToken&).
//
// The game (their assembly): a number to be saved becomes a CToken - { int type; char text[0x200]; bool flag } - by
//   CToken(int)                type 0xC,  sprintf(text, "%d", v)
//   CToken(unsigned)           type 0x14, sprintf(text, "%u", v)
//   CToken(const CFixedPoint&) type 0xD,  snprintf(text, 0x1ff, "%d.%03d", v/1000, |v%1000|), or "-%d.%03d" with
//                              0 for -999..-1 (the fixed point's raw int is the value times 1000)
// each with flag = 0. CWriter::Write(const CToken&), when the writer's file is binary (an ironman or compressed save),
// unless CLexer::IsDynamic(type): writes the type as 2 bytes, then for
//   0xC  atoi(text)                 as 4 bytes
//   0x14 atoll(text)                as 4 bytes (the low half)
//   0xD  StringToFixedPoint(text)   as 4 bytes: ip = atoi(text); up to 3 digits after the '.' (f); the sign of f is
//        ip's, or for ip == 0 the text's leading '-'; result ip*1000 + f in 32 bits
// each with two virtual WriteData calls. ~80-100 ms of a ~315 ms autosave (perf, 2026-12-07: printf internals 52 ms,
// strtol/atoi 14 ms, CToken constructors 10 ms, part of Write).
//
// The patch: the three constructors write the same text with a short integer formatter (no printf); Write, for a
// binary writer and one of those three types whose text is in exactly the form the constructors write (-?digits for
// 0xC/0x14; -?digits.ddd for 0xD), computes the value the way the game's parser does and writes the same 6 bytes in
// one WriteData call. Any other text, type or a text-mode writer is left to the game's Write. Same tokens, same bytes.
//
// Windows (eu4.pdb): the same classes and the same Write, but CToken(int) and CToken(unsigned) are inlined at each
// call, sprintf included, and so is IsDynamic. There the patch replaces CToken(CFixedPoint) and Write(CToken) as above,
// plus two whole callers, where most numbers pass (for a binary writer as in EU4Perf's SaveWriter.cpp):
//   CWriter::Write(CFixedPoint)                          0D 00 and the raw value, which is what its text parses back to
//   CWriter::WriteUniformWithSpace(label, CArray<short>) the game's own label and list writers around one write of
//                                                        0C 00 and the value as 4 bytes for each element
// For a text writer (a plain save, not ironman) both write the game's tokens, their text made without printf.
//
// Self-test (EU4CP_SELFTEST=numbers): before main(), for every short, every fixed point in -200000..200000, the
// int32 extremes and random values: the game's constructor and the patch's give the same token; the game's Write and
// the patch's write the same bytes through a stand-in binary CFile; and odd texts (" 12", "+5", "1.5", "1.2345",
// "-.5", 11 digits, ...) give the game's bytes as well.

#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::save_numbers {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

using Clock = std::chrono::steady_clock;
double Ms(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}

constexpr int kInt = 0xC, kFixed = 0xD, kUInt = 0x14;

// Constructors: they return `this` on MSVC (the caller may use it), nothing on Linux (the value is then ignored).
using CtorIntFn         = void* (*)(void* token, int value);
using CtorUIntFn        = void* (*)(void* token, unsigned value);
using CtorFixedFn       = void* (*)(void* token, const int32_t* value);
using WriteFn           = void (*)(void* writer, const void* token);
using IsDynamicFn       = bool (*)(int token);
CtorIntFn g_ctorInt     = nullptr;
CtorUIntFn g_ctorUInt   = nullptr;
CtorFixedFn g_ctorFixed = nullptr;
WriteFn g_write         = nullptr;
IsDynamicFn g_isDynamic = nullptr;
// Windows.
using WriteFixedFn           = void (*)(void* writer, const int32_t* value);
using WriteShortsFn          = void (*)(void* writer, int label, const int16_t* const* array);
using WriteLabelFn           = void (*)(void* writer, int label);
using WriterFn               = void (*)(void* writer);
WriteFixedFn g_writeFixed    = nullptr;
WriteShortsFn g_writeShorts  = nullptr;
WriteLabelFn g_writeLabel    = nullptr;
WriterFn g_writeStartList    = nullptr;
WriterFn g_writeIndent       = nullptr;
WriterFn g_writeSpace        = nullptr;
WriterFn g_writeNewLine      = nullptr;
WriterFn g_writeEndList      = nullptr;
const int* g_lexerBase       = nullptr;
const int* g_lexerUsedLookup = nullptr;

bool IsDynamic(int token) {
    return g_isDynamic ? g_isDynamic(token) : *g_lexerBase < token && token < *g_lexerUsedLookup;
}

size_t g_text = 4, g_flag = 0x204, g_tokenSize = 0x208, g_writerFile = 0x10, g_writerBinary = 0x18, g_vWrite = 0x58;

template<class T>
T& At(void* p, size_t off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}
template<class T>
const T& At(const void* p, size_t off) {
    return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(p) + off);
}

// --- formatting: the constructors' texts without printf ----------------------------------------------------------

char* PutUnsigned(char* p, uint64_t v) {
    char tmp[24];
    int n = 0;
    do
        tmp[n++] = char('0' + v % 10);
    while (v /= 10);
    while (n)
        *p++ = tmp[--n];
    return p;
}
char* PutSigned(char* p, int64_t v) {
    if (v < 0) {
        *p++ = '-';
        return PutUnsigned(p, uint64_t(0) - uint64_t(v));
    }
    return PutUnsigned(p, uint64_t(v));
}

// The two int constructors are also called from WriteShortsFast, on Windows without a hook (no original).
void* CtorIntDetour(void* token, int value) {
    if (g_ctorInt && !On())
        return g_ctorInt(token, value);
    char* text              = &At<char>(token, g_text);
    *PutSigned(text, value) = '\0'; // "%d"
    At<int>(token, 0)       = kInt;
    At<bool>(token, g_flag) = false;
    return token;
}

void* CtorUIntDetour(void* token, unsigned value) {
    if (g_ctorUInt && !On())
        return g_ctorUInt(token, value);
    char* text                = &At<char>(token, g_text);
    *PutUnsigned(text, value) = '\0'; // "%u"
    At<int>(token, 0)         = kUInt;
    At<bool>(token, g_flag)   = false;
    return token;
}

void* CtorFixedDetour(void* token, const int32_t* value) {
    if (!On())
        return g_ctorFixed(token, value);
    const int32_t v = *value;
    const int32_t q = v / 1000; // truncated, as the game's multiply-shift
    int32_t r       = v - q * 1000;
    char* p         = &At<char>(token, g_text);
    if (r < 0) {
        r = -r;
        if (v >= -999)
            *p++ = '-'; // "-%d.%03d" with q == 0; below -999, q carries the sign
    }
    p                       = PutSigned(p, q);
    *p++                    = '.';
    *p++                    = char('0' + r / 100);
    *p++                    = char('0' + r / 10 % 10);
    *p++                    = char('0' + r % 10);
    *p                      = '\0';
    At<int>(token, 0)       = kFixed;
    At<bool>(token, g_flag) = false;
    return token;
}

// --- parsing: the game's value for texts in the constructors' form --------------------------------------------------

// -?digits{1,maxDigits} and the end of the string. The value as an int64 (maxDigits <= 18).
bool ParseInteger(const char* s, int maxDigits, int64_t& out, const char** end = nullptr) {
    const bool neg = *s == '-';
    if (neg)
        ++s;
    int n     = 0;
    int64_t v = 0;
    while (s[n] >= '0' && s[n] <= '9') {
        if (n == maxDigits)
            return false;
        v = v * 10 + (s[n] - '0');
        ++n;
    }
    if (n == 0)
        return false;
    if (end)
        *end = s + n;
    else if (s[n] != '\0')
        return false;
    out = neg ? -v : v;
    return true;
}

// The 4 bytes the game's Write writes for this token's text, if the text is in the constructors' form.
bool GameValue(int type, const char* s, uint32_t& out) {
    int64_t v;
    switch (type) {
        case kInt: // atoi; past an int the two C libraries differ (MSVC's clamps): left to the game
            if (!ParseInteger(s, 10, v) || v != int32_t(v))
                return false;
            out = uint32_t(uint64_t(v));
            return true;
        case kUInt: // atoll, low 32 bits
            if (!ParseInteger(s, 18, v))
                return false;
            out = uint32_t(uint64_t(v));
            return true;
        case kFixed: {
            const char* dot;
            if (!ParseInteger(s, 9, v, &dot) || dot[0] != '.')
                return false;
            for (int i = 1; i <= 3; ++i)
                if (dot[i] < '0' || dot[i] > '9')
                    return false;
            if (dot[4] != '\0')
                return false;
            const int32_t ip = int32_t(v); // atoi: 9 digits fit
            const int32_t f  = (dot[1] - '0') * 100 + (dot[2] - '0') * 10 + (dot[3] - '0');
            const int32_t fs = ip != 0 ? (ip < 0 ? -f : f) : (s[0] == '-' ? -f : f);
            out              = uint32_t(ip) * 1000u + uint32_t(fs);
            return true;
        }
        default: // not a number type: the game's Write handles it
            return false;
    }
}

std::atomic<uint64_t> g_fast{0}, g_slow{0}, g_verified{0}, g_mismatches{0};

// For the log only: no locked add, as a save has over ten million numbers (two threads at once could lose a count).
void Count(std::atomic<uint64_t>& counter, uint64_t n = 1) {
    counter.store(counter.load(std::memory_order_relaxed) + n, std::memory_order_relaxed);
}
bool g_verify       = false;
size_t g_writerSize = 0x20;

// [saves] save_numbers.verify: the game's Write also runs, on a copy of the writer whose file collects its bytes.
#if defined(__GNUC__) && !defined(_WIN32)
thread_local std::vector<uint8_t>* t_verifySink __attribute__((tls_model("initial-exec"))) = nullptr;
#else
thread_local std::vector<uint8_t>* t_verifySink = nullptr;
#endif
[[noreturn]] void VerifyOther() {
    log::Error("save_numbers verify: an unexpected CFile virtual function was called");
    std::abort();
}
void VerifyWrite(void*, const void* p, unsigned long n) {
    t_verifySink->insert(t_verifySink->end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
}
void VerifyWriteString(void*, const char* s) {
    t_verifySink->insert(t_verifySink->end(), s, s + std::strlen(s));
}
void* g_verifyVtable[0xb0 / sizeof(void*)];

// The bytes `write` writes through a copy of this writer. Nests: the game's array writer calls the hooked Write.
template<class F>
std::vector<uint8_t> Capture(const void* writer, F&& write) {
    std::vector<uint8_t> bytes;
    alignas(16) uint8_t file[0x80] = {};
    const void* vt                 = g_verifyVtable;
    std::memcpy(file, &vt, sizeof(vt));
    alignas(16) uint8_t copy[0x80] = {};
    std::memcpy(copy, writer, g_writerSize);
    void* fp = file;
    std::memcpy(copy + g_writerFile, &fp, sizeof(fp));
    auto* outer  = t_verifySink;
    t_verifySink = &bytes;
    write(static_cast<void*>(copy));
    t_verifySink = outer;
    return bytes;
}

void CountVerified(uint64_t numbers) {
    const uint64_t n = g_verified.fetch_add(numbers, std::memory_order_relaxed) + numbers;
    if (n / 1000000 != (n - numbers) / 1000000)
        log::Info("save_numbers: verify: {} numbers checked, {} differ", n, g_mismatches.load());
}

void VerifyAgainstGame(const void* writer, const void* token, const uint8_t* ours, size_t n) {
    const std::vector<uint8_t> bytes = Capture(writer, [&](void* w) { g_write(w, token); });
    CountVerified(1);
    if ((bytes.size() != n || std::memcmp(bytes.data(), ours, n) != 0) && (g_mismatches.fetch_add(1) < 16))
        log::Error("save_numbers: verify: type {:#x} text '{}' DIFFERS from the game's bytes",
                   At<int>(token, 0),
                   &At<char>(token, g_text));
}

void WriteData(void* writer, const void* bytes, unsigned long n) {
    void* file            = At<void*>(writer, g_writerFile);
    const uint8_t* vtable = *static_cast<const uint8_t* const*>(file);
    void (*writeData)(void*, const void*, unsigned long);
    std::memcpy(&writeData, vtable + g_vWrite, sizeof(writeData));
    writeData(file, bytes, n);
}

constexpr size_t kNumberSize = 6;
void PutNumber(uint8_t* p, int type, uint32_t value) {
    const uint16_t t = uint16_t(type); // the game writes the int's low 2 bytes
    std::memcpy(p, &t, 2);
    std::memcpy(p + 2, &value, 4);
}

void WriteDetour(void* writer, const void* token) {
    const int type = At<int>(token, 0);
    uint32_t value;
    if (!At<bool>(writer, g_writerBinary) || !On()) // a text save: nothing to gain here, so no work at all
        return g_write(writer, token);
    if ((type != kInt && type != kFixed && type != kUInt) || IsDynamic(type) ||
        !GameValue(type, &At<char>(token, g_text), value)) {
        if (type == kInt || type == kFixed || type == kUInt)
            Count(g_slow);
        return g_write(writer, token);
    }
    uint8_t bytes[kNumberSize];
    PutNumber(bytes, type, value);
    WriteData(writer, bytes, sizeof(bytes));
    Count(g_fast);
    if (g_verify)
        VerifyAgainstGame(writer, token, bytes, sizeof(bytes));
}

// --- Windows: two callers as a whole ------------------------------------------------------------------------------

constexpr size_t kTokenRoom = 0x210; // a CToken on the stack; Install checks the size

void WriteFixedFast(void* writer, const int32_t* value) {
    if (At<bool>(writer, g_writerBinary) && !IsDynamic(kFixed)) {
        uint8_t bytes[kNumberSize];
        PutNumber(bytes, kFixed, uint32_t(*value));
        return WriteData(writer, bytes, sizeof(bytes));
    }
    alignas(8) uint8_t token[kTokenRoom];
    g_write(writer, CtorFixedDetour(token, value));
}

void WriteFixedDetour(void* writer, const int32_t* value) {
    if (!On())
        return g_writeFixed(writer, value);
    if (g_verify) {
        const auto game = Capture(writer, [&](void* w) { g_writeFixed(w, value); });
        const auto ours = Capture(writer, [&](void* w) { WriteFixedFast(w, value); });
        CountVerified(1);
        if (game != ours && g_mismatches.fetch_add(1) < 16)
            log::Error("save_numbers: verify: fixed point {} DIFFERS from the game's bytes", *value);
    }
    WriteFixedFast(writer, value);
    Count(g_fast);
}

void WriteShortsFast(void* writer, int label, const int16_t* first, const int16_t* last) {
    g_writeLabel(writer, label);
    g_writeStartList(writer);
    g_writeIndent(writer);
    if (At<bool>(writer, g_writerBinary) && !IsDynamic(kInt)) {
        thread_local std::vector<uint8_t> bytes;
        bytes.resize(size_t(last - first) * kNumberSize);
        uint8_t* p = bytes.data();
        for (const int16_t* v = first; v != last; ++v, p += kNumberSize)
            PutNumber(p, kInt, uint32_t(int32_t(*v)));
        WriteData(writer, bytes.data(), static_cast<unsigned long>(bytes.size()));
    }
    else {
        alignas(8) uint8_t token[kTokenRoom];
        for (const int16_t* v = first; v != last; ++v) {
            g_write(writer, CtorIntDetour(token, *v));
            if (!At<bool>(writer, g_writerBinary))
                g_writeSpace(writer);
        }
    }
    g_writeNewLine(writer);
    g_writeEndList(writer);
}

// array: CArray<short>, a std::vector: first, last.
void WriteShortsDetour(void* writer, int label, const int16_t* const* array) {
    const int16_t *first = array[0], *last = array[1];
    if (first == last || !On())
        return g_writeShorts(writer, label, array); // writes nothing
    const uint64_t n = uint64_t(last - first);
    if (g_verify) {
        const auto game = Capture(writer, [&](void* w) { g_writeShorts(w, label, array); });
        const auto ours = Capture(writer, [&](void* w) { WriteShortsFast(w, label, first, last); });
        CountVerified(n);
        if (game != ours && g_mismatches.fetch_add(1) < 16)
            log::Error("save_numbers: verify: {} shorts with label {:#x} DIFFER from the game's bytes", n, label);
    }
    WriteShortsFast(writer, label, first, last);
    Count(g_fast, n);
}

// --- self-test -------------------------------------------------------------------------------------------------

// A stand-in binary CFile: WriteData appends; any other virtual function aborts.
std::vector<uint8_t>* g_sink = nullptr;
[[noreturn]] void FakeOther() {
    log::Error("save_numbers self-test: an unexpected CFile virtual function was called");
    std::abort();
}
void FakeWrite(void*, const void* p, unsigned long n) {
    g_sink->insert(g_sink->end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
}
void FakeWriteString(void*, const char* s) {
    g_sink->insert(g_sink->end(), s, s + std::strlen(s));
}

bool RunSelfTest(const GameBinding& g) {
    const auto writerCtor     = reinterpret_cast<void (*)(void*, void*, bool)>(g.Get(GameFn::CWriter_Ctor));
    const size_t fileType     = size_t(g.Offset(GameField::CFile_Type));
    const size_t vWriteString = size_t(g.Offset(GameField::CFile_vWriteString)); // what a text writer's Write calls
    void* vt[0xb0 / sizeof(void*)];
    for (auto& s : vt)
        s = reinterpret_cast<void*>(&FakeOther);
    vt[g_vWrite / sizeof(void*)]     = reinterpret_cast<void*>(&FakeWrite);
    vt[vWriteString / sizeof(void*)] = reinterpret_cast<void*>(&FakeWriteString);
    alignas(16) uint8_t file[0x80]   = {};
    const void* vtp                  = vt;
    std::memcpy(file, &vtp, sizeof(vtp));
    At<int>(file, fileType)          = 0; // binary
    alignas(16) uint8_t writer[0x80] = {};
    writerCtor(writer, file, false);
    if (!At<bool>(writer, g_writerBinary) || At<void*>(writer, g_writerFile) != file)
        return log::Error("save_numbers self-test: CWriter layout does not match"), false;
    // A text writer (a plain-text save): its file's type is not 0.
    alignas(16) uint8_t textFile[0x80] = {};
    std::memcpy(textFile, &vtp, sizeof(vtp));
    At<int>(textFile, fileType)          = 1;
    alignas(16) uint8_t textWriter[0x80] = {};
    writerCtor(textWriter, textFile, false);
    if (At<bool>(textWriter, g_writerBinary))
        return log::Error("save_numbers self-test: text CWriter is binary"), false;

    std::vector<uint8_t> gameBytes, ourBytes;
    std::vector<uint8_t> tg(g_tokenSize), to(g_tokenSize);
    uint64_t checked = 0, failures = 0;
    auto sameToken = [&] {
        return At<int>(tg.data(), 0) == At<int>(to.data(), 0) && At<bool>(tg.data(), g_flag) == At<bool>(to.data(), g_flag) &&
               std::strcmp(&At<char>(tg.data(), g_text), &At<char>(to.data(), g_text)) == 0;
    };
    // The same bytes from the game's code and the patch's, through the binary and the text writer.
    auto sameBytes = [&](auto&& game, auto&& ours) {
        for (void* w : {static_cast<void*>(writer), static_cast<void*>(textWriter)}) {
            gameBytes.clear(), ourBytes.clear();
            g_sink = &gameBytes;
            game(w);
            g_sink = &ourBytes;
            ours(w);
            if (gameBytes != ourBytes)
                return false;
        }
        return true;
    };
    auto writeBoth = [&](const void* gameToken, const void* ourToken) {
        return sameBytes([&](void* w) { g_write(w, gameToken); }, [&](void* w) { WriteDetour(w, ourToken); });
    };
    // Inlined constructors (Windows): the text by printf, as the game's inlined code does.
    auto printed = [&](int type, const std::string& text) {
        At<int>(tg.data(), 0)       = type;
        At<bool>(tg.data(), g_flag) = false;
        std::memcpy(&At<char>(tg.data(), g_text), text.c_str(), text.size() + 1);
    };
    auto fail = [&](const std::string& what) {
        if (failures++ < 8)
            log::Error("save_numbers self-test: {} DIFFERS", what);
    };
    auto checkInt = [&](int v) {
        std::memset(tg.data(), 0x5a, tg.size()), std::memset(to.data(), 0xa5, to.size());
        g_ctorInt ? void(g_ctorInt(tg.data(), v)) : printed(kInt, std::to_string(v));
        CtorIntDetour(to.data(), v);
        ++checked;
        if (!sameToken())
            fail(std::format("CToken({}) '{}' vs '{}'", v, &At<char>(tg.data(), g_text), &At<char>(to.data(), g_text)));
        else if (!writeBoth(tg.data(), to.data()))
            fail(std::format("Write(CToken({}))", v));
    };
    auto checkUInt = [&](unsigned v) {
        std::memset(tg.data(), 0x5a, tg.size()), std::memset(to.data(), 0xa5, to.size());
        g_ctorUInt ? void(g_ctorUInt(tg.data(), v)) : printed(kUInt, std::to_string(v));
        CtorUIntDetour(to.data(), v);
        ++checked;
        if (!sameToken())
            fail(std::format("CToken({}u)", v));
        else if (!writeBoth(tg.data(), to.data()))
            fail(std::format("Write(CToken({}u))", v));
    };
    auto checkFixed = [&](int32_t v) {
        std::memset(tg.data(), 0x5a, tg.size()), std::memset(to.data(), 0xa5, to.size());
        g_ctorFixed(tg.data(), &v), CtorFixedDetour(to.data(), &v);
        ++checked;
        if (!sameToken())
            fail(std::format("CToken(fixed {}) '{}' vs '{}'", v, &At<char>(tg.data(), g_text), &At<char>(to.data(), g_text)));
        else if (!writeBoth(tg.data(), to.data()))
            fail(std::format("Write(CToken(fixed {}))", v));
        else if (g_writeFixed && !sameBytes([&](void* w) { g_writeFixed(w, &v); }, [&](void* w) { WriteFixedDetour(w, &v); }))
            fail(std::format("Write(fixed {})", v));
    };

    uint64_t seed = 0x2545f4914f6cdd1dull;
    auto rnd      = [&] {
        return uint32_t((seed = seed * 6364136223846793005ull + 1442695040888963407ull) >> 32);
    };
    for (int v = SHRT_MIN; v <= SHRT_MAX; ++v)
        checkInt(v);
    for (int v : {INT_MIN, INT_MIN + 1, INT_MAX, INT_MAX - 1, 999999999, -999999999, 1000000000, -1000000000})
        checkInt(v);
    for (int i = 0; i < 200000; ++i)
        checkInt(int(rnd()));
    for (unsigned v : {0u, 1u, 9u, 10u, UINT_MAX, UINT_MAX - 1, 2147483648u})
        checkUInt(v);
    for (int i = 0; i < 100000; ++i)
        checkUInt(rnd());
    for (int32_t v = -200000; v <= 200000; ++v)
        checkFixed(v);
    for (int32_t v : {INT_MIN, INT_MIN + 1, INT_MAX, INT_MAX - 1, -1000, -999, -1001, 999, 1000})
        checkFixed(v);
    for (int i = 0; i < 200000; ++i)
        checkFixed(int32_t(rnd()));

    // Texts not in the constructors' form: the game's own bytes (the patch leaves them to it or parses them alike).
    const std::pair<int, const char*> odd[] = {{kInt, " 12"},
                                               {kInt, "+5"},
                                               {kInt, "1.5"},
                                               {kInt, ""},
                                               {kInt, "-"},
                                               {kInt, "12abc"},
                                               {kInt, "99999999999"},
                                               {kInt, "-2147483649"},
                                               {kInt, "007"},
                                               {kInt, "0x10"},
                                               {kInt, "4294967296"},
                                               {kFixed, "1.5"},
                                               {kFixed, "1.50000"},
                                               {kFixed, "-.5"},
                                               {kFixed, "1.2345"},
                                               {kFixed, "abc"},
                                               {kFixed, "1."},
                                               {kFixed, "-0.000"},
                                               {kFixed, "9999999.999"},
                                               {kFixed, "-0.5"},
                                               {kFixed, "2147483.648"},
                                               {kFixed, "1234567890.123"},
                                               {kFixed, "-007.010"},
                                               {kUInt, "-1"},
                                               {kUInt, "4294967296"},
                                               {kUInt, "18446744073709551615"},
                                               {kUInt, " 5"}};
    for (const auto& [type, text] : odd) {
        std::memset(tg.data(), 0, tg.size());
        At<int>(tg.data(), 0) = type;
        std::memcpy(&At<char>(tg.data(), g_text), text, std::strlen(text) + 1);
        ++checked;
        if (!writeBoth(tg.data(), tg.data()))
            fail(std::format("Write of type {:#x} text '{}'", type, text));
    }

    if (g_writeShorts)
        for (size_t n : {size_t(0), size_t(1), size_t(2), size_t(7), size_t(1000), size_t(65536)}) {
            std::vector<int16_t> values(n);
            for (size_t i = 0; i < n; ++i)
                values[i] = n == 65536 ? int16_t(uint16_t(i)) : int16_t(rnd());
            const int16_t* array[3] = {values.data(), values.data() + n, values.data() + n};
            ++checked;
            if (!sameBytes([&](void* w) { g_writeShorts(w, 0x2dd8, array); },
                           [&](void* w) { WriteShortsDetour(w, 0x2dd8, array); }))
                fail(std::format("{} shorts", n));
        }

    // Speed: the game's constructor + Write against the patch's, for random ints and fixed points.
    constexpr int kBench = 300000;
    std::vector<uint8_t> sink;
    sink.reserve(kBench * 12);
    g_sink        = &sink;
    const auto t0 = Clock::now();
    for (int i = 0; i < kBench; ++i) {
        const int32_t v = int32_t(rnd() % 2000000) - 1000000;
        g_ctorInt ? void(g_ctorInt(tg.data(), v)) : void(CtorIntDetour(tg.data(), v)); // inlined: not timed
        g_write(writer, tg.data());
        g_ctorFixed(tg.data(), &v), g_write(writer, tg.data());
    }
    const auto t1 = Clock::now();
    sink.clear();
    for (int i = 0; i < kBench; ++i) {
        const int32_t v = int32_t(rnd() % 2000000) - 1000000;
        CtorIntDetour(to.data(), v), WriteDetour(writer, to.data());
        CtorFixedDetour(to.data(), &v), WriteDetour(writer, to.data());
    }
    const auto t2 = Clock::now();
    g_sink        = nullptr;
    g_fast = 0, g_slow = 0;

    if (failures)
        return log::Error("save_numbers self-test: {} of {} cases differ", failures, checked), false;
    log::Info("save_numbers self-test: {} cases (every short, fixed points -200.000..200.000, extremes, random, {} odd "
              "texts): same tokens and the same bytes as the game through a binary and a text writer; {} numbers: game {:.0f} "
              "ms, patch {:.0f} ms",
              checked,
              std::size(odd),
              2 * kBench,
              Ms(t1 - t0),
              Ms(t2 - t1));
    return true;
}

bool SelfTestRequested() {
    const char* env = std::getenv("EU4CP_SELFTEST");
    return env && std::string_view(env).find("numbers") != std::string_view::npos;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("save_numbers",
                   "verify",
                   "0",
                   "1 = also run the game's own code on every number and compare the bytes in eu4cp.log (slower; for "
                   "testing)");
}

void Report() {
    log::Info("save_numbers: {} numbers written directly, {} in binary saves left to the game's Write{}",
              g_fast.load(),
              g_slow.load(),
              g_verify ? std::format("; verify: {} checked, {} differ", g_verified.load(), g_mismatches.load()) : "");
}

bool Install(PatchContext& ctx) {
    g_on              = ctx.on;
    const auto& g     = ctx.game;
    g_ctorInt         = reinterpret_cast<CtorIntFn>(g.Get(GameFn::CToken_CtorInt));
    g_ctorUInt        = reinterpret_cast<CtorUIntFn>(g.Get(GameFn::CToken_CtorUInt));
    g_ctorFixed       = reinterpret_cast<CtorFixedFn>(g.Get(GameFn::CToken_CtorFixed));
    g_write           = reinterpret_cast<WriteFn>(g.Get(GameFn::CWriter_WriteToken));
    g_isDynamic       = reinterpret_cast<IsDynamicFn>(g.Get(GameFn::CLexer_IsDynamic));
    g_text            = size_t(g.Offset(GameField::CToken_Text));
    g_flag            = size_t(g.Offset(GameField::CToken_Flag));
    g_tokenSize       = size_t(g.Offset(GameField::CToken_Size));
    g_writeFixed      = reinterpret_cast<WriteFixedFn>(g.Get(GameFn::CWriter_WriteFixed));
    g_writeShorts     = reinterpret_cast<WriteShortsFn>(g.Get(GameFn::CWriter_WriteShorts));
    g_writeLabel      = reinterpret_cast<WriteLabelFn>(g.Get(GameFn::CWriter_WriteLabel));
    g_writeStartList  = reinterpret_cast<WriterFn>(g.Get(GameFn::CWriter_WriteStartList));
    g_writeIndent     = reinterpret_cast<WriterFn>(g.Get(GameFn::CWriter_WriteIndent));
    g_writeSpace      = reinterpret_cast<WriterFn>(g.Get(GameFn::CWriter_WriteSpace));
    g_writeNewLine    = reinterpret_cast<WriterFn>(g.Get(GameFn::CWriter_WriteNewLine));
    g_writeEndList    = reinterpret_cast<WriterFn>(g.Get(GameFn::CWriter_WriteEndList));
    g_lexerBase       = g.As<const int>(GameVar::CLexer_nBase);
    g_lexerUsedLookup = g.As<const int>(GameVar::CLexer_nUsedLookupIndicies);
    if (!g_isDynamic && !(g_lexerBase && g_lexerUsedLookup))
        return log::Error("save_numbers: neither CLexer::IsDynamic nor its two variables found"), false;
    const bool ints = g_ctorInt && g_ctorUInt;
    const bool shorts =
        g_writeShorts && g_writeLabel && g_writeStartList && g_writeIndent && g_writeSpace && g_writeNewLine && g_writeEndList;
    if (!ints && !(g_writeFixed && shorts))
        return log::Error("save_numbers: neither the int constructors nor the callers they are inlined in found"), false;
    g_writerFile   = size_t(g.Offset(GameField::CWriter_File));
    g_writerBinary = size_t(g.Offset(GameField::CWriter_Binary));
    g_vWrite       = size_t(g.Offset(GameField::CFile_vWriteData));
    // The longest text written: "-2147483648" / "-2147483.648" / "4294967295" (12 bytes with the NUL).
    if (g_text + 16 > g_flag || size_t(g.Offset(GameField::CToken_TextSize)) < 16 || g_flag >= g_tokenSize ||
        g_tokenSize > kTokenRoom)
        return log::Error("save_numbers: CToken layout does not add up"), false;

    g_writerSize = size_t(g.Offset(GameField::CWriter_Size));
    if (g_writerSize > 0x80 || g_writerFile + sizeof(void*) > g_writerSize)
        return log::Error("save_numbers: CWriter layout does not add up"), false;
    for (auto& s : g_verifyVtable)
        s = reinterpret_cast<void*>(&VerifyOther);
    g_verifyVtable[g_vWrite / sizeof(void*)]                                        = reinterpret_cast<void*>(&VerifyWrite);
    g_verifyVtable[size_t(g.Offset(GameField::CFile_vWriteString)) / sizeof(void*)] = reinterpret_cast<void*>(&VerifyWriteString);
    g_verify = ctx.config.GetBool("save_numbers", "verify");

    if (SelfTestRequested() && !RunSelfTest(g))
        return false; // before the hooks: the g_ pointers are the game's

    if (ints) {
        ctx.hooks.Add(g.Get(GameFn::CToken_CtorInt), &CtorIntDetour, &g_ctorInt, "CToken::CToken(int)");
        ctx.hooks.Add(g.Get(GameFn::CToken_CtorUInt), &CtorUIntDetour, &g_ctorUInt, "CToken::CToken(unsigned)");
    }
    else {
        ctx.hooks.Add(g.Get(GameFn::CWriter_WriteFixed), &WriteFixedDetour, &g_writeFixed, "CWriter::Write(CFixedPoint)");
        ctx.hooks.Add(g.Get(GameFn::CWriter_WriteShorts),
                      &WriteShortsDetour,
                      &g_writeShorts,
                      "CWriter::WriteUniformWithSpace<short>");
    }
    ctx.hooks.Add(g.Get(GameFn::CToken_CtorFixed), &CtorFixedDetour, &g_ctorFixed, "CToken::CToken(const CFixedPoint&)");
    ctx.hooks.Add(g.Get(GameFn::CWriter_WriteToken), &WriteDetour, &g_write, "CWriter::Write(const CToken&)");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::save_numbers
