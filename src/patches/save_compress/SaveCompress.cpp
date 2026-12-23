// save_compress - the idea (a save's zip entries deflated in parallel) is EU4 Performance Accelerator's by nsYW
// (https://github.com/nsYW/EU4-Perf-Accelerator, Hook_DeflateStream) and EU4Perf's by neonbones52
// (https://github.com/neonbones52/eu4patch, src/patches/SaveZip.cpp, GPL-3.0); this code is written for the Linux build
// and deflates with the game's own zlib.
//
// The game: CGameStateSaveTask::operator() (main thread for an autosave) writes the save's parts into memory files -
// SaveGame::SaveToSaveGame computes the save's checksum over that content and writes it in, so the checksum is fixed
// before anything is compressed - then zips them: CZipArchive::AddFile(part, name, deflate, level 3) for meta,
// gamestate, ai (and rnw), each calling CZipArchive::WriteDeflateCompressed(this, src, scratch, scratchSize, &crc,
// level). That function (its assembly):
//   - deflates src raw (zlib 1.2.8, windowBits -15, memLevel 9, default strategy) in scratch/2-sized pieces read with
//     src's virtual SeekStart/Read, and writes the output through this->_pFile's virtual WriteData;
//   - updates crc (the caller starts it at 0xFFFFFFFF) over the bytes deflate consumed and inverts it at the end:
//     the CRC-32 of src;
//   - returns the number of compressed bytes (0 on a deflate error). AddFile writes them into the entry's headers.
// ~190 ms per autosave on one thread (perf, 2026-12-07: 21 autosaves of an ironman game at speed 5).
//
// The patch: for those four AddFile calls only (recognised by their return address in CGameStateSaveTask) and parts of
// at least 1 MiB, WriteDeflateCompressed reads src whole, cuts it into 1 MiB chunks and deflates them on worker
// threads with the game's own zlib at the same level, pigz style: each chunk primed with the 32 KiB before it as the
// dictionary and ended with a sync flush (empty stored block, not final), the last one with Z_FINISH. Put one after
// another the chunks are one valid raw deflate stream of src. The CRC-32 is computed over src (libdeflate, same value);
// the return value is the stream's length, written with one WriteData.
//
// The compressed bytes differ from the game's (other block boundaries); what they inflate to is the same - the user's
// decision, 2026-12-07: acceptable as long as the save loads in both a patched and an unpatched game. Any failure
// before the first write (a read that fails, a deflate error) leaves the part to the game's own function.
//
// Self-test (EU4CP_SELFTEST=save): before main(), game files and edge-case sizes are compressed by the game's
// WriteDeflateCompressed and by the patch through a stand-in CFile with the four virtual functions both use; the
// patch's stream is inflated by the game's own zlib inflate (the decoder an unpatched game loads saves with) and must
// give back the input, with the game's CRC and a return value equal to the bytes written.
//
// [saves] save_compress.verify = 1: the game's own function writes the save (the file stays the game's), the patch's
// stream is made as well, inflated by the game's zlib and compared with the part, its CRC with the game's.

#include <libdeflate.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

#if defined(_MSC_VER)
#    include <intrin.h>
#    define EU4CP_RETURN_ADDRESS() _ReturnAddress()
#else
#    define EU4CP_RETURN_ADDRESS() __builtin_return_address(0)
#endif

namespace eu4cp::save_compress {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

using Clock = std::chrono::steady_clock;
double Ms(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}

// zlib 1.2.8's z_stream, uLong being unsigned long: 64-bit on Linux (112 bytes), 32-bit on Windows (88 bytes). The game
// passes that size to deflateInit2_, and zlib refuses another.
struct ZStream {
    const uint8_t* next_in;
    unsigned avail_in;
    unsigned long total_in;
    uint8_t* next_out;
    unsigned avail_out;
    unsigned long total_out;
    const char* msg;
    void* state;
    void* zalloc;
    void* zfree;
    void* opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
};
static_assert(sizeof(ZStream) == (sizeof(long) == 8 ? 112 : 88), "zlib 1.2.8 z_stream");

constexpr int Z_OK = 0, Z_STREAM_END = 1, Z_SYNC_FLUSH = 2, Z_FINISH = 4, Z_BUF_ERROR = -5;
constexpr int kWindowBits = -15, kMemLevel = 9, kDeflated = 8; // as the game's WriteDeflateCompressed
constexpr size_t kChunk = size_t(1) << 20, kDict = 32768;
constexpr size_t kMinSize = kChunk; // smaller parts (meta) are left to the game

struct Zlib {
    const char* (*version)()                                                  = nullptr;
    int (*deflateInit2_)(ZStream*, int, int, int, int, int, const char*, int) = nullptr;
    int (*deflate)(ZStream*, int)                                             = nullptr;
    int (*deflateEnd)(ZStream*)                                               = nullptr;
    int (*deflateSetDictionary)(ZStream*, const uint8_t*, unsigned)           = nullptr;
    int (*inflateInit2_)(ZStream*, int, const char*, int)                     = nullptr;
    int (*inflate)(ZStream*, int)                                             = nullptr;
    int (*inflateEnd)(ZStream*)                                               = nullptr;
    unsigned long (*crc32)(unsigned long, const uint8_t*, unsigned)           = nullptr; // self-test only
};
Zlib z; // version, deflateSetDictionary and crc32 may be missing: the Windows build has none of them

// What the init functions are given: zlib checks its first character and the z_stream size. Where zlibVersion is
// missing (Windows), the game itself passes "1.2.3" (its headers'); its deflate banner says 1.2.8.
const char* ZlibVersion() {
    return z.version ? z.version() : "1.2.8";
}

// scratchSize: the game reads all 64 bits of it on both systems.
using WriteFn       = unsigned (*)(void* self, void* src, uint8_t* scratch, uint64_t scratchSize, uint32_t* crc, int level);
using AddFileFn     = uint64_t (*)(void* self, void* file, const void* name, uint64_t method, uint64_t level);
WriteFn g_write     = nullptr;
AddFileFn g_addFile = nullptr;

// The CFile virtual functions used (slots from the field table).
size_t g_vRead = 0x20, g_vWrite = 0x58, g_vSeek = 0x68, g_vSize = 0x90, g_archiveFile = 0;
template<class Fn>
Fn Virtual(void* obj, size_t slot) {
    const uint8_t* vtable = *static_cast<const uint8_t* const*>(obj);
    Fn fn;
    std::memcpy(&fn, vtable + slot, sizeof(fn));
    return fn;
}
size_t FileSize(void* f) { // an int on Windows: only the low 32 bits are its value (saves are far smaller)
    return Virtual<uint32_t (*)(void*)>(f, g_vSize)(f);
}
bool FileSeek(void* f, int pos) {
    return Virtual<bool (*)(void*, int)>(f, g_vSeek)(f, pos);
}
bool FileRead(void* f, void* dst, int n) {
    return Virtual<bool (*)(void*, void*, int)>(f, g_vRead)(f, dst, n);
}
void FileWrite(void* f, const void* p, uint64_t n) {
    Virtual<void (*)(void*, const void*, uint64_t)>(f, g_vWrite)(f, p, n);
}

std::vector<const void*> g_saveCallReturns; // the instructions after CGameStateSaveTask's calls to AddFile
// ... and after its direct calls to WriteDeflateCompressed, where an AddFile is inlined in it (Windows: one).
std::vector<const void*> g_directReturns;
int g_workers = 4;
bool g_verify = false;

#if defined(__GNUC__) && !defined(_WIN32)
thread_local int t_inSave __attribute__((tls_model("initial-exec"))) = 0;
#else
thread_local int t_inSave = 0;
#endif

// Statistics (under g_lock: saves can in principle run on two threads).
std::mutex g_lock;
uint64_t g_parts = 0, g_fallbacks = 0, g_mismatches = 0, g_verified = 0;
double g_inMb = 0, g_outMb = 0, g_ms = 0, g_gameMs = 0;

// --- the parallel deflate --------------------------------------------------------------------------------------

// One chunk of `data` [begin, end) as part of a raw deflate stream: primed with the 32 KiB before it, ended with a sync
// flush or, for the last chunk, Z_FINISH. Appends to `out`. False on a zlib error. Without deflateSetDictionary
// (Windows) the chunk is not primed: still one valid stream (no back-reference crosses a chunk start), ~0.9% larger
// (a 76 MB gamestate at level 3).
bool DeflateChunk(std::span<const uint8_t> data, size_t begin, size_t end, int level, std::vector<uint8_t>& out) {
    ZStream s{};
    if (z.deflateInit2_(&s, level, kDeflated, kWindowBits, kMemLevel, 0, ZlibVersion(), int(sizeof(ZStream))) != Z_OK)
        return false;
    bool ok = true;
    if (begin > 0 && z.deflateSetDictionary) {
        const size_t dict = std::min(kDict, begin);
        ok                = z.deflateSetDictionary(&s, data.data() + begin - dict, unsigned(dict)) == Z_OK;
    }
    const bool last = end == data.size();
    s.next_in       = data.data() + begin;
    s.avail_in      = uint32_t(end - begin);
    out.resize(end - begin + (end - begin) / 8 + 1024); // incompressible data grows by ~0.03%
    size_t used = 0;
    while (ok) {
        if (used == out.size())
            out.resize(out.size() * 2);
        s.next_out  = out.data() + used;
        s.avail_out = uint32_t(out.size() - used);
        const int r = z.deflate(&s, last ? Z_FINISH : Z_SYNC_FLUSH);
        used        = out.size() - s.avail_out;
        if (last) {
            if (r == Z_STREAM_END)
                break;
            ok = r == Z_OK || r == Z_BUF_ERROR;
        }
        else {
            // A sync flush is complete when deflate returns with output space left.
            if ((r == Z_OK || r == Z_BUF_ERROR) && s.avail_in == 0 && s.avail_out > 0)
                break;
            ok = r == Z_OK || r == Z_BUF_ERROR;
        }
    }
    z.deflateEnd(&s);
    out.resize(used);
    return ok;
}

// `data` as one raw deflate stream, chunks deflated on up to `workers` threads (this one included).
bool DeflateParallel(std::span<const uint8_t> data, int level, int workers, std::vector<uint8_t>& out) {
    const size_t chunks = (data.size() + kChunk - 1) / kChunk;
    std::vector<std::vector<uint8_t>> parts(chunks);
    std::atomic<size_t> next{0};
    std::atomic<bool> ok{true};
    auto work = [&] {
        for (size_t i; ok.load(std::memory_order_relaxed) && (i = next.fetch_add(1)) < chunks;)
            if (!DeflateChunk(data, i * kChunk, std::min(data.size(), (i + 1) * kChunk), level, parts[i]))
                ok = false;
    };
    std::vector<std::thread> threads;
    for (int t = 1; t < std::min<int>(workers, int(chunks)); ++t)
        threads.emplace_back(work);
    work();
    for (auto& t : threads)
        t.join();
    if (!ok)
        return false;
    size_t total = 0;
    for (const auto& p : parts)
        total += p.size();
    out.clear();
    out.reserve(total);
    for (const auto& p : parts)
        out.insert(out.end(), p.begin(), p.end());
    return true;
}

// The game's zlib inflate of a raw stream: true if it ends exactly and gives back `expected`.
bool InflatesTo(std::span<const uint8_t> stream, std::span<const uint8_t> expected) {
    ZStream s{};
    if (z.inflateInit2_(&s, kWindowBits, ZlibVersion(), int(sizeof(ZStream))) != Z_OK)
        return false;
    std::vector<uint8_t> got(expected.size() + 1); // one spare byte: more output than expected is a failure
    s.next_in     = stream.data();
    s.avail_in    = uint32_t(stream.size());
    s.next_out    = got.data();
    s.avail_out   = uint32_t(got.size());
    const int r   = z.inflate(&s, Z_FINISH);
    const bool ok = r == Z_STREAM_END && s.avail_in == 0 && s.total_out == expected.size() &&
                    std::memcmp(got.data(), expected.data(), expected.size()) == 0;
    z.inflateEnd(&s);
    return ok;
}

uint32_t Crc32Continue(uint32_t gameCrc, std::span<const uint8_t> data) {
    // The game: crc = ~update(crc, data) with the raw table update. libdeflate_crc32(c) = ~update(~c, data).
    return libdeflate_crc32(~gameCrc, data.data(), data.size());
}

// --- the hooks -------------------------------------------------------------------------------------------------

void ReportLocked(); // Report() with g_lock held

// After the first part and then every 20th: saves happen while playing, long after the main menu's report.
void ProgressLocked() {
    const uint64_t n = g_verify ? g_verified : g_parts;
    if (n == 1 || n % 20 == 0)
        ReportLocked();
}

// The part's bytes, read whole through its virtual functions. Empty on failure (the game's function then runs and
// seeks to the start itself).
bool ReadWhole(void* src, std::vector<uint8_t>& buf) {
    const size_t size = FileSize(src);
    if (size < kMinSize || size > size_t(INT_MAX))
        return false;
    buf.resize(size);
    return FileSeek(src, 0) && FileRead(src, buf.data(), int(size));
}

bool DirectSaveCall(const void* ret) {
    return std::ranges::find(g_directReturns, ret) != g_directReturns.end();
}

unsigned WriteDetour(void* self, void* src, uint8_t* scratch, uint64_t scratchSize, uint32_t* crc, int level) {
    if ((t_inSave == 0 && !DirectSaveCall(EU4CP_RETURN_ADDRESS())) || !On() || !src || !crc)
        return g_write(self, src, scratch, scratchSize, crc, level);
    static std::vector<uint8_t> input, stream; // reused: an autosave every few seconds at speed 5
    static std::mutex busy;
    std::unique_lock lock(busy, std::try_to_lock);
    if (!lock.owns_lock())
        return g_write(self, src, scratch, scratchSize, crc, level);

    const auto t0 = Clock::now();
    if (!ReadWhole(src, input)) {
        if (FileSize(src) >= kMinSize) {
            std::scoped_lock s(g_lock);
            ++g_fallbacks;
        }
        return g_write(self, src, scratch, scratchSize, crc, level);
    }
    if (!DeflateParallel(input, level, g_workers, stream) || stream.size() > UINT32_MAX) {
        std::scoped_lock s(g_lock);
        ++g_fallbacks;
        log::Warn("save_compress: deflate failed for a {:.1f} MB part; left to the game", input.size() / 1e6);
        return g_write(self, src, scratch, scratchSize, crc, level);
    }
    const uint32_t ours = Crc32Continue(*crc, input);
    const auto t1       = Clock::now();

    if (g_verify) { // the game writes the save; the patch's stream is only checked
        const unsigned n = g_write(self, src, scratch, scratchSize, crc, level);
        const auto t2    = Clock::now();
        const bool same  = InflatesTo(stream, input) && ours == *crc;
        std::scoped_lock s(g_lock);
        ++g_verified;
        g_gameMs += Ms(t2 - t1);
        g_ms += Ms(t1 - t0);
        if (!same && g_mismatches++ < 16)
            log::Error("save_compress: verify: a {:.1f} MB part DIFFERS (CRC game {:08x}, patch {:08x})",
                       input.size() / 1e6,
                       *crc,
                       ours);
        ProgressLocked();
        return n;
    }

    FileWrite(*reinterpret_cast<void**>(static_cast<uint8_t*>(self) + g_archiveFile), stream.data(), stream.size());
    *crc = ours;
    std::scoped_lock s(g_lock);
    ++g_parts;
    g_inMb += input.size() / 1e6;
    g_outMb += stream.size() / 1e6;
    g_ms += Ms(Clock::now() - t0);
    ProgressLocked();
    return unsigned(stream.size());
}

uint64_t AddFileDetour(void* self, void* file, const void* name, uint64_t method, uint64_t level) {
    const void* ret = EU4CP_RETURN_ADDRESS();
    const bool save = std::ranges::find(g_saveCallReturns, ret) != g_saveCallReturns.end();
    if (save)
        ++t_inSave;
    struct Leave { // also when the game's function throws (CFileException)
        bool on;
        ~Leave() {
            if (on)
                --t_inSave;
        }
    } leave{save};
    return g_addFile(self, file, name, method, level);
}

// The return addresses of the direct calls (E8 rel32) from `caller` [0, span) to `callee`.
std::vector<const void*> FindCallReturns(const void* caller, const void* callee, size_t span) {
    const uint8_t* p = static_cast<const uint8_t*>(caller);
    std::vector<const void*> found;
    for (size_t i = 0; i + 5 <= span; ++i) {
        if (p[i] != 0xE8)
            continue;
        int32_t rel;
        std::memcpy(&rel, p + i + 1, 4);
        if (p + i + 5 + rel == callee)
            found.push_back(p + i + 5);
    }
    return found;
}

// --- self-test -------------------------------------------------------------------------------------------------

// A stand-in CFile: a vtable whose GetSize/SeekStart/Read/WriteData slots work on a byte vector; every other slot
// aborts (neither function may call it).
struct FakeFile {
    const void* const* vtable;
    std::vector<uint8_t>* bytes;
    size_t pos;
};
[[noreturn]] void FakeOther() {
    log::Error("save_compress self-test: an unexpected CFile virtual function was called");
    std::abort();
}
uint32_t FakeSize(void* f) {
    return uint32_t(static_cast<FakeFile*>(f)->bytes->size());
}
bool FakeSeek(void* f, int pos) {
    auto* x = static_cast<FakeFile*>(f);
    if (pos < 0 || size_t(pos) > x->bytes->size())
        return false;
    x->pos = size_t(pos);
    return true;
}
bool FakeRead(void* f, void* dst, int n) {
    auto* x = static_cast<FakeFile*>(f);
    if (n < 0 || x->pos + size_t(n) > x->bytes->size())
        return false; // all or nothing, as CMemoryFile::Read
    std::memcpy(dst, x->bytes->data() + x->pos, size_t(n));
    x->pos += size_t(n);
    return true;
}
void FakeWrite(void* f, const void* p, uint64_t n) {
    auto* x = static_cast<FakeFile*>(f);
    x->bytes->insert(x->bytes->end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
}

std::vector<uint8_t> GameFilesSample(const std::filesystem::path& gameDir, size_t want, const char* ext) {
    std::vector<uint8_t> out;
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(gameDir, ec);
         !ec && it != std::filesystem::recursive_directory_iterator() && out.size() < want;
         it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != ext)
            continue;
        std::ifstream in(it->path(), std::ios::binary);
        out.insert(out.end(), std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    out.resize(std::min(out.size(), want));
    return out;
}

bool RunSelfTest(const std::filesystem::path& gameDir) {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> inputs;
    inputs.emplace_back("game .txt files", GameFilesSample(gameDir, 24u << 20, ".txt"));
    inputs.emplace_back("game .dds files", GameFilesSample(gameDir, 9u << 20, ".dds"));
    uint64_t seed = 0x9e3779b97f4a7c15ull;
    auto noise    = [&](size_t n) {
        std::vector<uint8_t> v(n);
        for (auto& b : v)
            b = uint8_t((seed = seed * 6364136223846793005ull + 1442695040888963407ull) >> 56);
        return v;
    };
    inputs.emplace_back("random 3 MiB + 1", noise(3 * kChunk + 1));
    for (size_t n : {kMinSize, kChunk + 1, 2 * kChunk - 1, 2 * kChunk, 2 * kChunk + kDict + 3}) {
        std::vector<uint8_t> v(inputs[0].second.begin(), inputs[0].second.begin() + std::min(n, inputs[0].second.size()));
        v.resize(n, 'x'); // repeats across the chunk boundary: back-references into the dictionary
        inputs.emplace_back(std::format("{} bytes", n), std::move(v));
    }
    if (inputs[0].second.size() < (8u << 20))
        return log::Error("save_compress self-test: too few game files"), false;

    void* vt[0xb0 / sizeof(void*)];
    for (auto& s : vt)
        s = reinterpret_cast<void*>(&FakeOther);
    vt[g_vSize / sizeof(void*)]  = reinterpret_cast<void*>(&FakeSize);
    vt[g_vSeek / sizeof(void*)]  = reinterpret_cast<void*>(&FakeSeek);
    vt[g_vRead / sizeof(void*)]  = reinterpret_cast<void*>(&FakeRead);
    vt[g_vWrite / sizeof(void*)] = reinterpret_cast<void*>(&FakeWrite);

    // The normal mode is tested (verify mode would run the game's function a second time).
    struct NoVerify {
        bool saved = g_verify;
        NoVerify() { g_verify = false; }
        ~NoVerify() { g_verify = saved; }
    } noVerify;
    std::vector<uint8_t> scratch(4u << 20);
    double gameMs = 0, ourMs = 0, gameMb = 0, ourMb = 0, inMb = 0;
    bool ok = true;
    for (auto& [label, data] : inputs) {
        std::vector<uint8_t> gameOut, ourOut, src = data;
        FakeFile s1{vt, &src, 0}, s2{vt, &src, 0}, d1{vt, &gameOut, 0}, d2{vt, &ourOut, 0};
        // The archive object: only its _pFile is read by either function.
        std::vector<uint8_t> a1(64), a2(64);
        void* p1 = &d1;
        void* p2 = &d2;
        std::memcpy(a1.data() + g_archiveFile, &p1, sizeof(p1));
        std::memcpy(a2.data() + g_archiveFile, &p2, sizeof(p2));
        uint32_t crcGame = 0xFFFFFFFF, crcOurs = 0xFFFFFFFF;
        uint64_t partsBefore, fallbacksBefore;
        {
            std::scoped_lock s(g_lock);
            partsBefore = g_parts, fallbacksBefore = g_fallbacks;
        }
        const auto t0        = Clock::now();
        const unsigned nGame = g_write(a1.data(), &s1, scratch.data(), scratch.size(), &crcGame, 3);
        const auto t1        = Clock::now();
        ++t_inSave;
        const unsigned nOurs = WriteDetour(a2.data(), &s2, scratch.data(), scratch.size(), &crcOurs, 3);
        --t_inSave;
        const auto t2 = Clock::now();
        gameMs += Ms(t1 - t0), ourMs += Ms(t2 - t1);
        gameMb += gameOut.size() / 1e6, ourMb += ourOut.size() / 1e6, inMb += data.size() / 1e6;

        const uint32_t zlibCrc = z.crc32 ? uint32_t(z.crc32(0, data.data(), unsigned(data.size()))) : crcGame;
        bool byPatch; // the patch's own stream, not its fallback to the game's function
        {
            std::scoped_lock s(g_lock);
            byPatch = g_parts == partsBefore + 1 && g_fallbacks == fallbacksBefore;
        }
        const bool good = byPatch && nGame == gameOut.size() && nOurs == ourOut.size() && crcGame == zlibCrc &&
                          crcOurs == crcGame && InflatesTo(gameOut, data) && InflatesTo(ourOut, data) && src == data;
        if (!good) {
            ok = false;
            log::Error("save_compress self-test: {} ({} bytes) FAILED: {}; returned game {} patch {}, written game {} patch "
                       "{}, CRC game {:08x} patch {:08x} zlib {:08x}, game's inflate of the patch's stream {}",
                       label,
                       data.size(),
                       byPatch ? "compressed by the patch" : "LEFT TO THE GAME",
                       nGame,
                       nOurs,
                       gameOut.size(),
                       ourOut.size(),
                       crcGame,
                       crcOurs,
                       zlibCrc,
                       InflatesTo(ourOut, data) ? "matches" : "DIFFERS");
        }
    }
    {
        std::scoped_lock s(g_lock);
        g_parts = g_fallbacks = 0, g_inMb = g_outMb = g_ms = 0;
    }
    if (!ok)
        return false;
    log::Info("save_compress self-test: {} inputs ({:.0f} MB), the game's inflate gives back every one from the patch's "
              "stream, same CRC and return values; game {:.0f} ms -> {:.1f} MB, patch {:.0f} ms -> {:.1f} MB "
              "({} threads)",
              inputs.size(),
              inMb,
              gameMs,
              gameMb,
              ourMs,
              ourMb,
              g_workers);
    return true;
}

bool SelfTestRequested() {
    const char* env = std::getenv("EU4CP_SELFTEST");
    return env && std::string_view(env).find("save") != std::string_view::npos;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("save_compress",
                   "verify",
                   "0",
                   "1 = the game compresses the save itself and the patch's version is only checked against it in "
                   "eu4cp.log (for testing)");
}

void Report() {
    std::scoped_lock s(g_lock);
    ReportLocked();
}

namespace {
void ReportLocked() {
    if (g_verify)
        log::Info("save_compress: verify: {} parts checked, {} differ; patch {:.0f} ms, game {:.0f} ms",
                  g_verified,
                  g_mismatches,
                  g_ms,
                  g_gameMs);
    else
        log::Info("save_compress: {} parts compressed on {} threads ({:.0f} -> {:.0f} MB) in {:.0f} ms, {} left to the "
                  "game",
                  g_parts,
                  g_workers,
                  g_inMb,
                  g_outMb,
                  g_ms,
                  g_fallbacks);
}
} // namespace

bool Install(PatchContext& ctx) {
    g_on                   = ctx.on;
    const auto& g          = ctx.game;
    z.version              = reinterpret_cast<const char* (*)()>(g.Get(GameFn::zlib_zlibVersion));
    z.deflateInit2_        = reinterpret_cast<decltype(z.deflateInit2_)>(g.Get(GameFn::zlib_deflateInit2_));
    z.deflate              = reinterpret_cast<decltype(z.deflate)>(g.Get(GameFn::zlib_deflate));
    z.deflateEnd           = reinterpret_cast<decltype(z.deflateEnd)>(g.Get(GameFn::zlib_deflateEnd));
    z.deflateSetDictionary = reinterpret_cast<decltype(z.deflateSetDictionary)>(g.Get(GameFn::zlib_deflateSetDictionary));
    z.inflateInit2_        = reinterpret_cast<decltype(z.inflateInit2_)>(g.Get(GameFn::zlib_inflateInit2_));
    z.inflate              = reinterpret_cast<decltype(z.inflate)>(g.Get(GameFn::zlib_inflate));
    z.inflateEnd           = reinterpret_cast<decltype(z.inflateEnd)>(g.Get(GameFn::zlib_inflateEnd));
    z.crc32                = reinterpret_cast<decltype(z.crc32)>(g.Get(GameFn::zlib_crc32));
    if (z.version && std::string_view(z.version()) != "1.2.8")
        return log::Error("save_compress: the game's zlib is {}, not 1.2.8", z.version()), false;

    g_vRead       = size_t(g.Offset(GameField::CFile_vRead));
    g_vWrite      = size_t(g.Offset(GameField::CFile_vWriteData));
    g_vSeek       = size_t(g.Offset(GameField::CFile_vSeekStart));
    g_vSize       = size_t(g.Offset(GameField::CFile_vGetSize));
    g_archiveFile = size_t(g.Offset(GameField::CZipArchive_File));
    for (size_t slot : {g_vRead, g_vWrite, g_vSeek, g_vSize})
        if (slot % sizeof(void*) || slot >= 0xb0)
            return log::Error("save_compress: odd CFile vtable slot"), false;

    g_saveCallReturns = FindCallReturns(g.Get(GameFn::CGameStateSaveTask_Run),
                                        g.Get(GameFn::CZipArchive_AddFile),
                                        size_t(g.Offset(GameField::CGameStateSaveTask_RunSize)));
    g_directReturns   = FindCallReturns(g.Get(GameFn::CGameStateSaveTask_Run),
                                        g.Get(GameFn::CZipArchive_WriteDeflateCompressed),
                                        size_t(g.Offset(GameField::CGameStateSaveTask_RunSize)));
    if (g_saveCallReturns.size() + g_directReturns.size() != 4) // meta, gamestate, ai, rnw
        return log::Error("save_compress: expected 4 parts in the save task, found {} AddFile and {} direct calls",
                          g_saveCallReturns.size(),
                          g_directReturns.size()),
               false;

    g_verify          = ctx.config.GetBool("save_compress", "verify");
    const unsigned hw = std::thread::hardware_concurrency();
    g_workers         = int(std::clamp(hw > 1 ? hw - 1 : 1u, 1u, 8u));
    g_write           = reinterpret_cast<WriteFn>(g.Get(GameFn::CZipArchive_WriteDeflateCompressed));
    g_addFile         = reinterpret_cast<AddFileFn>(g.Get(GameFn::CZipArchive_AddFile));

    if (SelfTestRequested() && !RunSelfTest(ctx.gameDir))
        return false; // before the hooks: g_write is the game's

    ctx.hooks.Add(g.Get(GameFn::CZipArchive_WriteDeflateCompressed),
                  &WriteDetour,
                  &g_write,
                  "CZipArchive::WriteDeflateCompressed");
    ctx.hooks.Add(g.Get(GameFn::CZipArchive_AddFile), &AddFileDetour, &g_addFile, "CZipArchive::AddFile");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::save_compress
