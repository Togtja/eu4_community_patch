// music_parallel - ported from EU4Perf's startup_music by neonbones52 (https://github.com/neonbones52/eu4patch,
// src/patches/StartupMusic.cpp, GPL-3.0), re-derived on the Linux build, plus a guard for reloaded tracks.
//
// The game: while loading audio assets (NAssetFactoryAudio::LoadAssetsAudio, main thread, before the databases),
// CAssetFactoryAudio::ReadMember calls AudioMusicCreate for every music track. AudioMusicCreate copies the track's
// SMusicDesc into a new entity, inserts it into the audio context's map, then calls AudioMusicOpen(desc, true) and
// passes the result straight to AudioMusicClose. AudioMusicOpen reads the whole .ogg into memory (from a DLC zip:
// inflating it - 1.1 GB on the Steam copy), opens it with vorbisfile and writes four fields of the desc: total PCM,
// length in ms, channels, rate ([ResultBegin, ResultEnd) in the field table). Nothing else: it only reads the path.
// ~1.6 s of the main thread with zip_libdeflate (perf, 2026-12-07).
//
// The patch: inside LoadAssetsAudio, AudioMusicOpen calls made from that call site in AudioMusicCreate (recognised by
// their return address) are queued for worker threads and return null - AudioMusicClose(null) does nothing. A worker
// runs the game's own AudioMusicOpen on the same desc, then AudioMusicClose on its result: what AudioMusicCreate
// would have done. When LoadAssetsAudio returns, the patch waits for every worker, so from then on each entity is as
// the game leaves it. Same function, same input, same four fields; only when they are written changes.
//
// Nothing reads those fields before that: AudioMusicCreate returns the entity right after AudioMusicClose; its caller
// ReadMember does not use the result. AudioMusicOpen opens the file through the game's VFS (CVirtualFile, its own
// lock) and PhysFS, and vorbisfile on its own OggVorbis_File - as the loading thread does in parallel with the main
// thread later in start-up.
//
// Reloaded tracks (not in EU4Perf): ReadMember sets g_bReloadingAudio for music/065_music.asset, and then
// AudioMusicCreate, for a name that already has an entity, copies the new desc over that entity's desc *before* it
// calls AudioMusicOpen - over a desc a worker may still be reading and writing. So before any AudioMusicCreate inside
// LoadAssetsAudio, the patch waits until no queued or running job has a track of the same name.
//
// [music_parallel] verify = 1: the main thread also runs the game's AudioMusicOpen on a copy of each desc, as the
// game would, and after the wait the four fields are compared (log line per difference). Slower; for checking.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <format>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

#if defined(_MSC_VER)
#    include <intrin.h>
#    define EU4CP_RETURN_ADDRESS() _ReturnAddress()
#else
#    define EU4CP_RETURN_ADDRESS() __builtin_return_address(0)
#endif

namespace eu4cp::music_parallel {
namespace {

using Clock    = std::chrono::steady_clock;
using CreateFn = void* (*)(void* ctx, const void* desc);
using OpenFn   = void* (*)(void* desc, bool inMemory);
using CloseFn  = void (*)(void* file);
using LoadFn   = void (*)(void*, bool, const char*, const char*, const void*, const char*);

CreateFn g_create               = nullptr;
OpenFn g_open                   = nullptr;
CloseFn g_close                 = nullptr; // the game's AudioMusicClose, or InlinedClose
int (*g_ovClear)(void*)         = nullptr;
void (*g_delete)(void*, size_t) = nullptr;
size_t g_fileSize               = 0;
LoadFn g_load                   = nullptr;
const void* g_openReturn        = nullptr; // the instruction after AudioMusicCreate's call to AudioMusicOpen

size_t g_nameMax = 0x40, g_descSize = 0xe8, g_resultBegin = 0xc8, g_resultEnd = 0xe8;
int g_workerCount = 4;
bool g_verify     = false;

// The thread inside LoadAssetsAudio defers its AudioMusicOpen calls.
#if defined(__GNUC__) && !defined(_WIN32)
thread_local bool t_deferring __attribute__((tls_model("initial-exec"))) = false;
#else
thread_local bool t_deferring = false;
#endif

struct Job {
    void* desc = nullptr;
    std::string name;
};

// All under g_mutex. Pointers: allocated once in Install, never freed (the library is never unloaded).
std::mutex g_mutex;
std::condition_variable g_wake; // workers: a job or closing
std::condition_variable g_done; // main thread: a job finished
std::deque<Job>* g_queue                        = nullptr;
std::unordered_map<std::string, int>* g_pending = nullptr; // queued or running jobs per track name
std::vector<std::thread>* g_workers             = nullptr;
bool g_closing                                  = false;

struct Check {
    void* desc = nullptr;
    std::string name;
    std::vector<uint8_t> game; // the result fields from the game's own call on a copy
};
std::vector<Check>* g_checks = nullptr; // main thread only

std::atomic<uint64_t> g_deferred{0};
uint64_t g_nameWaits = 0, g_mismatches = 0, g_verified = 0;
double g_loadMs = 0, g_waitMs = 0;

std::string NameOf(const void* desc) {
    const char* s = static_cast<const char*>(desc);
    return std::string(s, strnlen(s, g_nameMax));
}

void Worker() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(g_mutex);
            g_wake.wait(lock, [] { return g_closing || !g_queue->empty(); });
            if (g_queue->empty())
                return;
            job = std::move(g_queue->front());
            g_queue->pop_front();
        }
        g_close(g_open(job.desc, true)); // what AudioMusicCreate does with it
        {
            std::scoped_lock lock(g_mutex);
            if (--(*g_pending)[job.name] == 0)
                g_pending->erase(job.name);
        }
        g_done.notify_all();
    }
}

void* OpenDetour(void* desc, bool inMemory) {
    if (!inMemory || !t_deferring || EU4CP_RETURN_ADDRESS() != g_openReturn)
        return g_open(desc, inMemory);
    std::string name = NameOf(desc);
    if (g_verify) { // the game's result on a copy, now, on this thread
        std::vector<uint8_t> copy(static_cast<uint8_t*>(desc), static_cast<uint8_t*>(desc) + g_descSize);
        g_close(g_open(copy.data(), true));
        g_checks->push_back({desc, name, std::vector<uint8_t>(copy.begin() + g_resultBegin, copy.begin() + g_resultEnd)});
    }
    {
        std::scoped_lock lock(g_mutex);
        if (g_workers->empty()) {
            g_closing = false;
            for (int i = 0; i < g_workerCount; ++i)
                g_workers->emplace_back(Worker);
        }
        ++(*g_pending)[name];
        g_queue->push_back({desc, std::move(name)});
    }
    g_wake.notify_one();
    g_deferred.fetch_add(1, std::memory_order_relaxed);
    return nullptr; // AudioMusicClose(nullptr) does nothing; the worker closes its own
}

void* CreateDetour(void* ctx, const void* desc) {
    if (t_deferring && desc) { // see "Reloaded tracks" above
        const std::string name = NameOf(desc);
        std::unique_lock lock(g_mutex);
        if (g_pending->contains(name)) {
            ++g_nameWaits;
            g_done.wait(lock, [&] { return !g_pending->contains(name); });
        }
    }
    return g_create(ctx, desc);
}

// Waits for every queued job and stops the workers.
void Drain() {
    {
        std::scoped_lock lock(g_mutex);
        g_closing = true;
    }
    g_wake.notify_all();
    for (auto& t : *g_workers)
        t.join();
    g_workers->clear();
}

void LoadDetour(void* a1, bool a2, const char* a3, const char* a4, const void* a5, const char* a6) {
    struct Guard { // also when the game's function throws: no job may outlive LoadAssetsAudio
        bool prev            = t_deferring;
        Clock::time_point t0 = Clock::now(), t1;
        Guard() { t_deferring = true; }
        ~Guard() {
            t_deferring = prev;
            t1          = Clock::now();
            Drain();
            g_loadMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
            g_waitMs += std::chrono::duration<double, std::milli>(Clock::now() - t1).count();
        }
    };
    {
        Guard guard;
        g_load(a1, a2, a3, a4, a5, a6);
    }
    for (const Check& c : *g_checks) {
        ++g_verified;
        if (std::memcmp(static_cast<uint8_t*>(c.desc) + g_resultBegin, c.game.data(), c.game.size()) != 0 && g_mismatches++ < 16)
            log::Error("music_parallel: track '{}' DIFFERS from the game's own result", c.name);
    }
    g_checks->clear();
}

// AudioMusicClose where the game inlines it (Windows): the same two steps.
void InlinedClose(void* file) {
    if (!file)
        return;
    g_ovClear(file);
    g_delete(file, g_fileSize);
}

// The return address of the one direct call (E8 rel32) from `caller` to `callee` within its first `span` bytes.
const void* FindCallReturn(const void* caller, const void* callee, size_t span) {
    const uint8_t* p  = static_cast<const uint8_t*>(caller);
    const void* found = nullptr;
    for (size_t i = 0; i + 5 <= span; ++i) {
        if (p[i] != 0xE8)
            continue;
        int32_t rel;
        std::memcpy(&rel, p + i + 1, 4);
        if (p + i + 5 + rel == callee) {
            if (found)
                return nullptr; // more than one: ambiguous
            found = p + i + 5;
        }
    }
    return found;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("music_parallel",
                   "verify",
                   "0",
                   "1 = also run the game's own code on every track and compare the results in eu4cp.log (slower; for testing)");
}

void Report() {
    log::Info("music_parallel: {} music files opened on {} worker threads; LoadAssetsAudio {:.0f} ms, then waited "
              "{:.0f} ms for the workers; {} waits for a reloaded track; {}",
              g_deferred.load(),
              g_workerCount,
              g_loadMs,
              g_waitMs,
              g_nameWaits,
              g_verify ? std::format("{} of {} tracks differ from the game's own result", g_mismatches, g_verified) :
                         std::string("not verified"));
}

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    g_create      = reinterpret_cast<CreateFn>(g.Get(GameFn::AudioMusicCreate));
    g_open        = reinterpret_cast<OpenFn>(g.Get(GameFn::AudioMusicOpen));
    g_close       = reinterpret_cast<CloseFn>(g.Get(GameFn::AudioMusicClose));
    if (!g_close) {
        g_ovClear  = reinterpret_cast<int (*)(void*)>(g.Get(GameFn::AudioMusic_ovClear));
        g_delete   = reinterpret_cast<void (*)(void*, size_t)>(g.Get(GameFn::Game_OperatorDeleteSized));
        g_fileSize = size_t(std::max(g.Offset(GameField::AudioMusicFile_Size), 0));
        if (!g_ovClear || !g_delete || g_fileSize == 0)
            return log::Error("music_parallel: neither AudioMusicClose nor what it is inlined as is bound"), false;
        g_close = &InlinedClose;
    }
    g_nameMax     = size_t(g.Offset(GameField::SMusicDesc_Path));
    g_descSize    = size_t(g.Offset(GameField::SMusicDesc_Size));
    g_resultBegin = size_t(g.Offset(GameField::SMusicDesc_ResultBegin));
    g_resultEnd   = size_t(g.Offset(GameField::SMusicDesc_ResultEnd));
    if (g_resultBegin >= g_resultEnd || g_resultEnd > g_descSize || g_nameMax >= g_resultBegin)
        return log::Error("music_parallel: SMusicDesc layout does not add up"), false;

    // Before any hook is written (the hooks overwrite function entries, not this call site, but be safe).
    g_openReturn = FindCallReturn(reinterpret_cast<const void*>(g_create), reinterpret_cast<const void*>(g_open), 0x400);
    if (!g_openReturn)
        return log::Error("music_parallel: no single call to AudioMusicOpen found in AudioMusicCreate"), false;

    g_verify          = ctx.config.GetBool("music_parallel", "verify");
    const unsigned hw = std::thread::hardware_concurrency();
    g_workerCount     = int(std::clamp(hw > 1 ? hw - 1 : 1u, 2u, 8u)); // each holds up to two copies of a track
    g_queue           = new std::deque<Job>();
    g_pending         = new std::unordered_map<std::string, int>();
    g_workers         = new std::vector<std::thread>();
    g_checks          = new std::vector<Check>();

    ctx.hooks.Add(reinterpret_cast<void*>(g_create), &CreateDetour, &g_create, "AudioMusicCreate");
    ctx.hooks.Add(reinterpret_cast<void*>(g_open), &OpenDetour, &g_open, "AudioMusicOpen");
    ctx.hooks.Add(g.Get(GameFn::NAssetFactoryAudio_LoadAssetsAudio), &LoadDetour, &g_load, "NAssetFactoryAudio::LoadAssetsAudio");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::music_parallel
