// zip_libdeflate - ported from EU4Perf's startup_zip by neonbones52 (https://github.com/neonbones52/eu4patch,
// src/patches/StartupZip.cpp, GPL-3.0), adapted to the Linux build (offsets from GameBinding: the miniz stream's
// unsigned long fields are 8 bytes here) and given an in-process self-test.
//
// The game: PhysFS 3.0.1's ZIP_read inflates zip entries with miniz, 16 KB of compressed input at a time. At start-up
// AudioMusicOpen (CAssetFactoryAudio::ReadMember -> AudioMusicCreate) reads every DLC music track whole out of the
// DLC zips on the main thread: on the Linux build ~2.6 s of the main thread is tinfl_decompress before the databases
// even start loading (perf, 2026-12-07).
//
// The patch (EU4Perf's design): on the first read of a deflated entry from its start, read the entry's compressed
// bytes in one go and inflate them with libdeflate - straight into the caller's buffer when it asks for the whole
// entry, otherwise into a shadow copy the following reads are served from. Deflate output is defined by its input,
// so the bytes are the same; any failure (short read, a stream libdeflate rejects, a size that does not match) puts
// the archive position back and leaves the read to the game's ZIP_read.
//
// A file served from a shadow has compressed_position == compressed_size, a fresh stream (avail_in 0, total_out 0)
// and its uncompressed_position where the reader is: a state the game's own reads never produce, so the patch
// recognises its files without bookkeeping. tell/length read those fields; the game's ZIP_seek backwards resets the
// stream and archive position as for any file, forwards it reads through ZIP_read (here: from the shadow). Each
// successful read sets the PhysFS error code to 0, as the game's last successful inflate step does. At most
// kMaxShadows half-read files keep a shadow; an evicted one is put back the game's way on its next read.
// A shadow is freed when its file is read to the end, when the file is closed (ZIP_destroy), and when the file is
// back on the game's own path (a backward ZIP_seek re-inflates with the game's code up to the new position): EU4Perf
// kept such shadows until evicted, up to kMaxShadows music tracks (~20 MB each) - found by this port's self-test.
//
// Self-test (EU4CP_SELFTEST=zip): before main(), mounts the game's DLC zips in PhysFS, reads files with the game's
// own code and through this patch in several patterns (whole, 128 KB pieces, a backward seek midway, a tiny first
// read), compares every byte, then shuts PhysFS down again.

#include <libdeflate.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::zip_libdeflate {
namespace {

constexpr uint16_t kDeflate  = 8;
constexpr uint64_t kMinBytes = 4096;       // smaller entries: not worth it
constexpr uint64_t kMaxBytes = 1ull << 30; // sanity; nothing in the game is near
constexpr size_t kKeepBuffer = 32u << 20;  // a thread keeps at most this much compressed buffer
constexpr size_t kMaxShadows = 8;          // files half read at once (music: one at a time)
// A first read smaller than this (and smaller than the entry) is left to the game: a reader that only wants a
// header would otherwise get the whole entry inflated for it ([zip_libdeflate] min_first_read; 0 = always shadow).
uint64_t g_minFirstRead = 64 * 1024;

struct Offsets {
    int32_t ioOpaque, ioRead, ioSeek, ioTell, ioDestroy;
    int32_t fiEntry, fiArchive, fiCpos, fiUpos, fiAvailIn, fiTotalOut;
    int32_t enOffset, enBits, enMethod, enCsize, enUsize;
} O{};

template<class T>
T& At(void* p, int32_t off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}

using IoReadFn = int64_t (*)(void* io, void* buf, uint64_t len);
using IoSeekFn = int (*)(void* io, uint64_t pos);
using IoTellFn = int64_t (*)(void* io);
using SetErrFn = void (*)(int32_t);

IoReadFn g_zipRead     = nullptr; // the game's ZIP_read (trampoline once hooked)
using DestroyFn        = void (*)(void* io);
DestroyFn g_zipDestroy = nullptr; // the game's ZIP_destroy (trampoline once hooked)
SetErrFn g_setErr      = nullptr;

int64_t IoRead(void* io, void* buf, uint64_t len) {
    return At<IoReadFn>(io, O.ioRead)(io, buf, len);
}
int IoSeek(void* io, uint64_t pos) {
    return At<IoSeekFn>(io, O.ioSeek)(io, pos);
}
int64_t IoTell(void* io) {
    return At<IoTellFn>(io, O.ioTell)(io);
}

uint32_t& Cpos(void* fi) {
    return At<uint32_t>(fi, O.fiCpos);
}
uint32_t& Upos(void* fi) {
    return At<uint32_t>(fi, O.fiUpos);
}

std::atomic<uint64_t> g_files{0}, g_bytes{0}, g_fallbacks{0}, g_repairs{0}, g_evicted{0};
std::atomic<uint64_t> g_smallFirst{0}; // fresh files whose first read was below min_first_read (left to the game)
std::atomic<uint64_t> g_wasted{0};     // shadow bytes inflated but never read (file closed or back on game path)

struct Shadow {
    void* fi        = nullptr;
    void* entry     = nullptr;
    uint64_t use    = 0;
    uint64_t served = 0; // the furthest position read from it
    std::vector<uint8_t> data;
};
std::mutex g_lock;
std::vector<std::unique_ptr<Shadow>>* g_shadows = nullptr; // under g_lock; allocated in Install()
std::atomic<size_t> g_shadowCount{0};                      // g_shadows->size(), readable without the lock
uint64_t g_useClock = 0;

// Per-thread decompressor and compressed-input buffer.
struct ThreadState {
    libdeflate_decompressor* dec = nullptr;
    std::vector<uint8_t> packed;
};
#if defined(__GNUC__) && !defined(_WIN32)
thread_local ThreadState* t_state __attribute__((tls_model("initial-exec"))) = nullptr;
#else
thread_local ThreadState* t_state = nullptr;
#endif
// Frees a thread's state when the thread ends (music_parallel's workers come and go). Separate from t_state so the
// hot path reads a plain pointer; armed only on the thread's first inflate.
std::atomic<int> g_liveStates{0}; // ThreadStates in existence (self-test: none may outlive its thread)
struct ThreadStateOwner {
    bool armed = false;
    ~ThreadStateOwner() {
        if (!t_state)
            return;
        g_liveStates.fetch_sub(1, std::memory_order_relaxed);
        if (t_state->dec)
            libdeflate_free_decompressor(t_state->dec);
        delete t_state;
        t_state = nullptr;
    }
};
thread_local ThreadStateOwner t_owner;

// Reads the entry's compressed bytes (the archive is at their start) and inflates them into dst (usize bytes).
// On failure the archive is put back where it was.
bool InflateWhole(void* fi, void* entry, void* dst) {
    const uint64_t csize = At<uint64_t>(entry, O.enCsize), usize = At<uint64_t>(entry, O.enUsize);
    void* arc           = At<void*>(fi, O.fiArchive);
    const int64_t start = IoTell(arc);
    if (start < 0)
        return false;
    if (!t_state) {
        t_state = new ThreadState();
        g_liveStates.fetch_add(1, std::memory_order_relaxed);
        t_owner.armed = true; // registers the owner's destructor for this thread
    }
    ThreadState& ts = *t_state;
    if (!ts.dec)
        ts.dec = libdeflate_alloc_decompressor();
    bool ok = ts.dec != nullptr;
    if (ok) {
        if (ts.packed.size() < csize)
            ts.packed.resize(size_t(csize));
        uint64_t got = 0;
        while (got < csize) {
            const int64_t n = IoRead(arc, ts.packed.data() + got, csize - got);
            if (n <= 0)
                break;
            got += uint64_t(n);
        }
        size_t out = 0;
        ok         = got == csize &&
                     libdeflate_deflate_decompress(ts.dec, ts.packed.data(), size_t(csize), dst, size_t(usize), &out) ==
                         LIBDEFLATE_SUCCESS &&
                     out == usize;
    }
    if (ts.packed.size() > kKeepBuffer)
        std::vector<uint8_t>().swap(ts.packed);
    if (!ok) {
        g_fallbacks.fetch_add(1, std::memory_order_relaxed);
        IoSeek(arc, uint64_t(start));
    }
    return ok;
}

Shadow* FindLocked(void* fi, void* entry) {
    for (auto& s : *g_shadows)
        if (s->fi == fi && s->entry == entry)
            return s.get();
    return nullptr;
}

void DropLocked(Shadow* sh) {
    auto& v = *g_shadows;
    v.erase(std::ranges::remove_if(v, [sh](const auto& p) { return p.get() == sh; }).begin(), v.end());
    g_shadowCount.store(v.size(), std::memory_order_relaxed);
}

// Drops the shadow of a file (any entry) that is no longer served by the patch.
void DropFileShadow(void* fi) {
    if (g_shadowCount.load(std::memory_order_relaxed) == 0)
        return;
    std::scoped_lock lock(g_lock);
    for (auto& s : *g_shadows)
        if (s->fi == fi) {
            g_wasted.fetch_add(s->data.size() - s->served, std::memory_order_relaxed);
            DropLocked(s.get());
            return;
        }
}

// Serves len bytes at the file's position from its shadow; drops the shadow at the end. -1: no shadow.
int64_t Serve(void* fi, void* entry, void* buf, uint64_t len) {
    const uint64_t usize = At<uint64_t>(entry, O.enUsize);
    std::unique_lock lock(g_lock);
    Shadow* sh = FindLocked(fi, entry);
    if (!sh)
        return -1;
    const uint64_t pos = Upos(fi);
    const uint64_t n   = len < usize - pos ? len : usize - pos;
    std::memcpy(buf, sh->data.data() + pos, size_t(n));
    Upos(fi)   = uint32_t(pos + n);
    sh->served = std::max(sh->served, pos + n);
    sh->use    = ++g_useClock;
    if (pos + n == usize)
        DropLocked(sh);
    lock.unlock();
    g_setErr(0);
    return int64_t(n);
}

int64_t ZipReadDetour(void* io, void* buf, uint64_t len) {
    void* fi    = io ? At<void*>(io, O.ioOpaque) : nullptr;
    void* entry = fi ? At<void*>(fi, O.fiEntry) : nullptr;
    if (!entry || !buf || len == 0)
        return g_zipRead(io, buf, len);
    const uint64_t csize = At<uint64_t>(entry, O.enCsize), usize = At<uint64_t>(entry, O.enUsize);
    if (At<uint16_t>(entry, O.enMethod) != kDeflate || (At<uint16_t>(entry, O.enBits) & 1) != 0 || usize < kMinBytes ||
        usize > kMaxBytes || csize == 0 || csize > kMaxBytes || At<uint32_t>(fi, O.fiAvailIn) != 0 ||
        At<uint32_t>(fi, O.fiTotalOut) != 0) {
        DropFileShadow(fi); // on the game's path (e.g. after a backward seek): a shadow it had is stale
        return g_zipRead(io, buf, len);
    }

    if (Cpos(fi) == 0 && Upos(fi) == 0) { // a fresh file
        if (len >= usize) {               // the whole entry at once: straight into the caller's buffer
            if (!InflateWhole(fi, entry, buf))
                return g_zipRead(io, buf, len);
            Cpos(fi) = uint32_t(csize);
            Upos(fi) = uint32_t(usize);
            g_setErr(0);
            g_files.fetch_add(1, std::memory_order_relaxed);
            g_bytes.fetch_add(usize, std::memory_order_relaxed);
            return int64_t(usize);
        }
        if (len < g_minFirstRead) { // a small first read (header?): the game's code inflates just that much
            g_smallFirst.fetch_add(1, std::memory_order_relaxed);
            return g_zipRead(io, buf, len);
        }
        auto sh = std::make_unique<Shadow>();
        sh->data.resize(size_t(usize));
        if (!InflateWhole(fi, entry, sh->data.data()))
            return g_zipRead(io, buf, len);
        Cpos(fi)  = uint32_t(csize); // marks the file as served from a shadow (header comment)
        sh->fi    = fi;
        sh->entry = entry;
        {
            std::scoped_lock lock(g_lock);
            if (Shadow* old = FindLocked(fi, entry))
                DropLocked(old); // a destroyed file's, at the same address
            sh->use = ++g_useClock;
            g_shadows->push_back(std::move(sh));
            if (g_shadows->size() > kMaxShadows) { // the least recently read goes; repaired on its next read
                auto lru = std::ranges::min_element(*g_shadows, [](const auto& a, const auto& b) { return a->use < b->use; });
                g_shadows->erase(lru);
                g_evicted.fetch_add(1, std::memory_order_relaxed);
            }
            g_shadowCount.store(g_shadows->size(), std::memory_order_relaxed);
        }
        g_files.fetch_add(1, std::memory_order_relaxed);
        g_bytes.fetch_add(usize, std::memory_order_relaxed);
        const int64_t n = Serve(fi, entry, buf, len);
        return n >= 0 ? n : g_zipRead(io, buf, len);
    }

    if (Cpos(fi) == csize && Upos(fi) > 0 && Upos(fi) < usize) { // one of ours (header comment)
        const int64_t n = Serve(fi, entry, buf, len);
        if (n >= 0)
            return n;
        // Its shadow is gone: back to where it was the game's way (ZIP_seek resets, then reads forward through here).
        g_repairs.fetch_add(1, std::memory_order_relaxed);
        const uint32_t pos = Upos(fi);
        if (!IoSeek(io, 0) || !IoSeek(io, pos))
            return g_zipRead(io, buf, len);
        if (Cpos(fi) == csize && At<uint32_t>(fi, O.fiTotalOut) == 0) {
            const int64_t m = Serve(fi, entry, buf, len);
            if (m >= 0)
                return m;
        }
    }
    DropFileShadow(fi);
    return g_zipRead(io, buf, len);
}

void ZipDestroyDetour(void* io) {
    if (void* fi = io ? At<void*>(io, O.ioOpaque) : nullptr)
        DropFileShadow(fi);
    g_zipDestroy(io);
}

// ---------------------------------------------------------------------------------------------------------------
// Self-test against the game's own ZIP_read, on the game's DLC zips.

struct Physfs {
    int (*init)(const char*);
    int (*deinit)();
    int (*isInit)();
    int (*mount)(const char*, const char*, int);
    void* (*openRead)(const char*);
    int64_t (*readBytes)(void*, void*, uint64_t);
    int (*close)(void*);
    char** (*enumerateFiles)(const char*);
    void (*freeList)(void*);
    int (*stat)(const char*, void*);
};

struct PhysfsStat { // PHYSFS_Stat (public API)
    int64_t filesize, modtime, createtime, accesstime;
    int32_t filetype; // 0 regular, 1 directory
    int32_t readonly;
};

void Collect(const Physfs& fs, const std::string& dir, std::vector<std::pair<std::string, int64_t>>& out, int depth) {
    if (depth > 6 || out.size() > 4000)
        return;
    char** list = fs.enumerateFiles(dir.c_str());
    if (!list)
        return;
    for (char** p = list; *p; ++p) {
        const std::string path = dir.empty() || dir == "/" ? std::string("/") + *p : dir + "/" + *p;
        PhysfsStat st{};
        if (!fs.stat(path.c_str(), &st))
            continue;
        if (st.filetype == 1)
            Collect(fs, path, out, depth + 1);
        else if (st.filetype == 0 && uint64_t(st.filesize) >= kMinBytes)
            out.emplace_back(path, st.filesize);
    }
    fs.freeList(list);
}

bool ReadAllGame(const Physfs& fs, const std::string& path, std::vector<uint8_t>& out, uint64_t piece) {
    void* f = fs.openRead(path.c_str());
    if (!f)
        return false;
    uint64_t got = 0;
    while (got < out.size()) {
        const int64_t n = fs.readBytes(f, out.data() + got, std::min<uint64_t>(piece, out.size() - got));
        if (n <= 0)
            break;
        got += uint64_t(n);
    }
    fs.close(f);
    return got == out.size();
}

// Self-test timing: inside the patch's reads, whole (pattern 0) and in 128 KB pieces (pattern 1).
std::chrono::steady_clock::duration g_testReadTime{}, g_testPieceTime{};

// Reads through the patch with a given pattern; returns false on any byte difference.
bool ReadPatched(const Physfs& fs, const std::string& path, const std::vector<uint8_t>& ref, int pattern, std::string& why) {
    void* f = fs.openRead(path.c_str());
    if (!f)
        return why = "open failed", false;
    void* io            = *static_cast<void**>(f); // FileHandle::io, first member
    const uint64_t size = ref.size();
    std::vector<uint8_t> got(size + 16);
    bool ok      = true;
    uint64_t pos = 0;
    auto readAt  = [&](uint64_t want) {
        const auto t0   = std::chrono::steady_clock::now();
        const int64_t n = ZipReadDetour(io, got.data() + pos, want);
        if (pattern == 0)
            g_testReadTime += std::chrono::steady_clock::now() - t0;
        if (pattern == 1)
            g_testPieceTime += std::chrono::steady_clock::now() - t0;
        if (n < 0)
            return int64_t(-1);
        if (std::memcmp(got.data() + pos, ref.data() + pos, size_t(n)) != 0)
            ok = false, why = "bytes differ";
        pos += uint64_t(n);
        return n;
    };
    switch (pattern) {
        case 0: // whole entry in one call
            if (readAt(size + 16) != int64_t(size))
                ok = false, why = "whole read size";
            break;
        case 1: // 128 KB pieces, as music is read
            while (pos < size && ok)
                if (readAt(128 * 1024) <= 0)
                    ok = false, why = "short piece";
            break;
        case 2: { // pieces, a backward seek (the game's ZIP_seek) a third of the way in, then on to the end
            const uint64_t back = size / 3;
            bool seeked         = false;
            while (pos < size && ok) {
                if (readAt(96 * 1024 + 7) <= 0)
                    ok = false, why = "short piece";
                if (!seeked && pos >= size / 2) {
                    seeked = true;
                    if (!IoSeek(io, back))
                        ok = false, why = "seek failed";
                    if (IoTell(io) != int64_t(back))
                        ok = false, why = "tell after seek";
                    pos = back;
                }
            }
            break;
        }
        case 3: // a tiny first read, then the rest
            if (readAt(4) != 4)
                ok = false, why = "first read";
            while (pos < size && ok)
                if (readAt(size) <= 0)
                    ok = false, why = "rest";
            break;
        case 4: // a piece, then closed half read: closing (ZIP_destroy, as hooked) must free the shadow
            if (readAt(64 * 1024) <= 0)
                ok = false, why = "piece";
            At<void (*)(void*)>(io, O.ioDestroy) = &ZipDestroyDetour; // this file's own copy of the io table
            fs.close(f);
            if (ok && g_shadowCount.load() != 0)
                ok = false, why = "shadow kept after close";
            return ok;
        default: return false;
    }
    if (ok && pos != size)
        ok = false, why = "ended at " + std::to_string(pos);
    if (ok && ZipReadDetour(io, got.data(), 1) != 0)
        ok = false, why = "read at end not 0";
    if (ok && IoTell(io) != int64_t(size))
        ok = false, why = "tell at end";
    if (ok) { // a file read to its end must not keep a shadow (memory)
        std::scoped_lock lock(g_lock);
        if (FindLocked(At<void*>(io, O.ioOpaque), At<void*>(At<void*>(io, O.ioOpaque), O.fiEntry)))
            ok = false, why = "shadow kept after the end";
    }
    fs.close(f);
    return ok;
}

bool RunSelfTest(const GameBinding& g, const std::filesystem::path& gameDir) {
    const Physfs fs{
        reinterpret_cast<int (*)(const char*)>(g.Get(GameFn::PHYSFS_init)),
        reinterpret_cast<int (*)()>(g.Get(GameFn::PHYSFS_deinit)),
        reinterpret_cast<int (*)()>(g.Get(GameFn::PHYSFS_isInit)),
        reinterpret_cast<int (*)(const char*, const char*, int)>(g.Get(GameFn::PHYSFS_mount)),
        reinterpret_cast<void* (*)(const char*)>(g.Get(GameFn::PHYSFS_openRead)),
        reinterpret_cast<int64_t (*)(void*, void*, uint64_t)>(g.Get(GameFn::PHYSFS_readBytes)),
        reinterpret_cast<int (*)(void*)>(g.Get(GameFn::PHYSFS_close)),
        reinterpret_cast<char** (*)(const char*)>(g.Get(GameFn::PHYSFS_enumerateFiles)),
        reinterpret_cast<void (*)(void*)>(g.Get(GameFn::PHYSFS_freeList)),
        reinterpret_cast<int (*)(const char*, void*)>(g.Get(GameFn::PHYSFS_stat)),
    };
    for (void* p : {(void*)fs.init,
                    (void*)fs.deinit,
                    (void*)fs.isInit,
                    (void*)fs.mount,
                    (void*)fs.openRead,
                    (void*)fs.readBytes,
                    (void*)fs.close,
                    (void*)fs.enumerateFiles,
                    (void*)fs.freeList,
                    (void*)fs.stat})
        if (!p)
            return log::Error("zip_libdeflate self-test: a PhysFS function is missing"), false;
    if (fs.isInit())
        return log::Error("zip_libdeflate self-test: PhysFS already initialised"), false;
    if (!fs.init(nullptr))
        return log::Error("zip_libdeflate self-test: PHYSFS_init failed"), false;

    // Each DLC zip at its own mount point, so same-named files do not hide each other. Steam has them in dlc/, GOG
    // in builtin_dlc/.
    int zips = 0;
    for (const char* folder : {"dlc", "builtin_dlc"}) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(gameDir / folder, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec)) {
            const std::u8string path = it->path().u8string(); // PhysFS takes UTF-8 (on Windows a path is wide text)
            if (it->path().extension() == ".zip" &&
                fs.mount(reinterpret_cast<const char*>(path.c_str()), ("/z" + std::to_string(zips)).c_str(), 1))
                ++zips;
        }
    }
    std::vector<std::pair<std::string, int64_t>> files;
    Collect(fs, "/", files, 0);

    // A spread of files: every 7th, plus the largest few (music), capped in total size.
    std::ranges::sort(files, [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::pair<std::string, int64_t>> picked;
    uint64_t total = 0;
    for (size_t i = 0; i < files.size() && picked.size() < 160 && total < (600ull << 20); ++i)
        if (i < 6 || i % 7 == 0) {
            picked.push_back(files[i]);
            total += uint64_t(files[i].second);
        }

    int failures = 0, reads = 0;
    using Clock = std::chrono::steady_clock;
    Clock::duration gameTime{}, gamePieceTime{};
    g_testReadTime = g_testPieceTime = {};
    for (size_t i = 0; i < picked.size() && failures < 5; ++i) {
        const auto& [path, size] = picked[i];
        std::vector<uint8_t> ref(static_cast<size_t>(size));
        auto t0 = Clock::now();
        if (!ReadAllGame(fs, path, ref, ~0ull))
            continue; // not readable by the game either: nothing to compare
        gameTime += Clock::now() - t0;
        t0 = Clock::now();
        if (!ReadAllGame(fs, path, ref, 128 * 1024))
            continue;
        gamePieceTime += Clock::now() - t0;
        for (int pattern = 0; pattern < 5; ++pattern) {
            std::string why;
            ++reads;
            if (!ReadPatched(fs, path, ref, pattern, why)) {
                ++failures;
                log::Error("zip_libdeflate self-test: {} ({} bytes), pattern {}: {}", path, size, pattern, why);
                break;
            }
        }
    }
    // A reading thread that ends must free its decompressor and buffer (music_parallel's workers come and go).
    if (!failures && !picked.empty()) {
        const int before = g_liveStates.load();
        std::vector<uint8_t> ref(static_cast<size_t>(picked[0].second));
        bool read = false;
        std::thread([&] {
            std::string why;
            read = ReadAllGame(fs, picked[0].first, ref, ~0ull) && ReadPatched(fs, picked[0].first, ref, 0, why);
        }).join();
        if (!read || g_liveStates.load() != before) {
            ++failures;
            log::Error("zip_libdeflate self-test: a thread's inflate state outlives it (read ok: {}, states {} -> {})",
                       read,
                       before,
                       g_liveStates.load());
        }
    }
    {
        std::scoped_lock lock(g_lock);
        g_shadows->clear();
        g_shadowCount = 0;
    }
    fs.deinit();
    const uint64_t inflated = g_files.exchange(0), fallbacks = g_fallbacks.exchange(0);
    g_smallFirst = 0;
    g_wasted     = 0;
    g_bytes      = 0;
    g_repairs    = 0;
    g_evicted    = 0;
    if (failures || picked.empty()) {
        log::Error("zip_libdeflate self-test: FAILED ({} failure(s), {} files from {} zips); patch not installed",
                   failures,
                   picked.size(),
                   zips);
        return false;
    }
    log::Info("zip_libdeflate self-test: {} files from {} zips ({:.0f} MB) read {} ways, identical to the game's "
              "ZIP_read, no copy kept after the end, a close or a backward seek ({} inflated by libdeflate, {} left "
              "to the game); whole reads: game {:.0f} ms, patch {:.0f} ms; 128 KB reads: game {:.0f} ms, patch {:.0f} ms",
              picked.size(),
              zips,
              double(total) / (1 << 20),
              reads,
              inflated,
              fallbacks,
              std::chrono::duration<double, std::milli>(gameTime).count(),
              std::chrono::duration<double, std::milli>(g_testReadTime).count(),
              std::chrono::duration<double, std::milli>(gamePieceTime).count(),
              std::chrono::duration<double, std::milli>(g_testPieceTime).count());
    return true;
}

bool SelfTestRequested() {
    const char* env = std::getenv("EU4CP_SELFTEST");
    return env && std::string_view(env).find("zip") != std::string_view::npos;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("zip_libdeflate",
                   "min_first_read",
                   "65536",
                   "bytes: a first read smaller than this is left to the game's own unpacker (0 = always the faster one)");
}

void Report() {
    std::scoped_lock lock(g_lock);
    log::Info("zip_libdeflate: {} zip entries inflated by libdeflate ({:.0f} MB, {:.0f} MB of it never read), {} "
              "small first reads left to the game, {} failed back to the game's code, {} files repaired, {} shadows "
              "evicted, {} held",
              g_files.load(),
              double(g_bytes.load()) / (1 << 20),
              double(g_wasted.load()) / (1 << 20),
              g_smallFirst.load(),
              g_fallbacks.load(),
              g_repairs.load(),
              g_evicted.load(),
              g_shadows ? g_shadows->size() : 0);
}

bool Install(PatchContext& ctx) {
    const auto& g  = ctx.game;
    O              = {g.Offset(GameField::PhysfsIo_Opaque),
                      g.Offset(GameField::PhysfsIo_Read),
                      g.Offset(GameField::PhysfsIo_Seek),
                      g.Offset(GameField::PhysfsIo_Tell),
                      g.Offset(GameField::PhysfsIo_Destroy),
                      g.Offset(GameField::ZipFileInfo_Entry),
                      g.Offset(GameField::ZipFileInfo_ArchiveIo),
                      g.Offset(GameField::ZipFileInfo_CompressedPos),
                      g.Offset(GameField::ZipFileInfo_UncompressedPos),
                      g.Offset(GameField::ZipFileInfo_AvailIn),
                      g.Offset(GameField::ZipFileInfo_TotalOut),
                      g.Offset(GameField::ZipEntry_Offset),
                      g.Offset(GameField::ZipEntry_GeneralBits),
                      g.Offset(GameField::ZipEntry_CompressionMethod),
                      g.Offset(GameField::ZipEntry_CompressedSize),
                      g.Offset(GameField::ZipEntry_UncompressedSize)};
    g_setErr       = reinterpret_cast<SetErrFn>(g.Get(GameFn::PHYSFS_setErrorCode));
    g_minFirstRead = uint64_t(std::max(0L, ctx.config.GetInt("zip_libdeflate", "min_first_read")));
    g_zipRead      = reinterpret_cast<IoReadFn>(g.Get(GameFn::PhysFS_ZIP_read));
    g_zipDestroy   = reinterpret_cast<DestroyFn>(g.Get(GameFn::PhysFS_ZIP_destroy));
    if (!g_shadows)
        g_shadows = new std::vector<std::unique_ptr<Shadow>>();

    // Before the hook: g_zipRead is still the game's untouched ZIP_read.
    if (SelfTestRequested() && !RunSelfTest(g, ctx.gameDir))
        return false;

    IoReadFn trampoline = nullptr;
    if (!ctx.hooks.Add(g.Get(GameFn::PhysFS_ZIP_read), &ZipReadDetour, &trampoline, "PhysFS ZIP_read"))
        return false;
    g_zipRead                   = trampoline;
    DestroyFn destroyTrampoline = nullptr;
    if (!ctx.hooks.Add(g.Get(GameFn::PhysFS_ZIP_destroy), &ZipDestroyDetour, &destroyTrampoline, "PhysFS ZIP_destroy"))
        return false;
    g_zipDestroy = destroyTrampoline;
    return true;
}

} // namespace eu4cp::zip_libdeflate
