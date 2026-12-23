// speed5_frame_interval - ported from EU4Perf by neonbones52 (https://github.com/neonbones52/eu4patch, GPL-3.0).
//
// The game: inside a game day, CGameState::RenderFrameIfNeeded draws an extra frame whenever more than
// gGameSpeedRenderInterval[speed] * vFrameTimeFactor seconds have passed since the last one. The table is
// {0.02, 0.02, 0.02, 0.02, 0.05}, indexed by speed - 1 (CGameState+0x1dd8, clamped to 0..4 by SetGamespeed), so the
// long monthly tick at speed 5 stops to draw a frame every 0.05 s.
//
// The patch: sets the speed-5 entry to [speed5_frame_interval] seconds (default 0.25). Linux 1.37.5: the table is
// plain .data, read only by RenderFrameIfNeeded and written by nothing (no static initialiser), so one write at load
// time is the whole patch. Speeds 1-4 are untouched. Only the drawing cadence changes; the simulation does not.
//
// Input (speed5_frame_interval.input_draw, idea from Bellows' frame_pacing, MIT, happy-dwarf-team/bellows): with a long
// interval a key press or click waits for the next frame, up to the whole interval. So a hook on RenderFrameIfNeeded
// looks, at speed 5 and at most every 2 ms, whether a key, mouse button or wheel event waits (SDL_PumpEvents moves
// what the window system has into SDL's queue, then SDL_PeepEvents counts without taking anything out; mouse motion
// does not count), and if so lets that one call draw at once by giving it an interval of 0: the game's own code then
// draws the frame, which handles the input. At most one such frame every 10 ms. Main thread only (the thread that
// loaded the patch, the one that owns the window).

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <pthread.h>

#include "core/Log.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::frame_interval {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

constexpr int kSpeed5          = 4;
constexpr float kVanillaSpeed5 = 0.05f;

// SDL2 (stable values): SDL_PEEKEVENT; keys 0x300..0x304; mouse button down, up and wheel 0x401..0x403.
constexpr int kSdlPeekEvent  = 1;
constexpr uint32_t kKeyFirst = 0x300, kKeyLast = 0x304;
constexpr uint32_t kButtonFirst = 0x401, kButtonLast = 0x403;
constexpr auto kProbeEvery       = std::chrono::milliseconds(2);
constexpr auto kForcedFrameEvery = std::chrono::milliseconds(10);

using RenderFn        = void (*)(void* gameState, bool force, const char* where, int line);
using PumpFn          = void (*)();
using PeepFn          = int (*)(void* events, int count, int action, uint32_t minType, uint32_t maxType);
RenderFn g_render     = nullptr;
PumpFn g_pump         = nullptr;
PeepFn g_peep         = nullptr;
float* g_table        = nullptr;
int32_t g_speedOffset = 0;
pthread_t g_mainThread{};
constinit std::chrono::steady_clock::time_point g_lastProbe{}, g_lastForced{};
float g_seconds         = kVanillaSpeed5; // the table's value while the patch is on
bool g_inputWaits       = false;
uint64_t g_forcedFrames = 0;

bool InputWaits() {
    const auto now = std::chrono::steady_clock::now();
    if (now - g_lastProbe < kProbeEvery)
        return g_inputWaits;
    g_lastProbe = now;
    g_pump();
    g_inputWaits = g_peep(nullptr, 0, kSdlPeekEvent, kKeyFirst, kKeyLast) > 0 ||
                   g_peep(nullptr, 0, kSdlPeekEvent, kButtonFirst, kButtonLast) > 0;
    return g_inputWaits;
}

void RenderDetour(void* gameState, bool force, const char* where, int line) {
    if (!On() || !pthread_equal(pthread_self(), g_mainThread) ||
        *reinterpret_cast<const int32_t*>(static_cast<const char*>(gameState) + g_speedOffset) != kSpeed5 || !InputWaits()) {
        g_render(gameState, force, where, line);
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - g_lastForced < kForcedFrameEvery) {
        g_render(gameState, force, where, line);
        return;
    }
    g_lastForced = now;
    g_inputWaits = false; // the frame takes the input; probe again next time
    ++g_forcedFrames;
    g_table[kSpeed5] = 0.0f;
    g_render(gameState, force, where, line);
    g_table[kSpeed5] = On() ? g_seconds : kVanillaSpeed5; // that frame's click may have switched the patch
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("speed5_frame_interval", "seconds", "0.25", "seconds between those redraws (the game: 0.05; 0.02 to 1.0)");
    config.Declare("speed5_frame_interval",
                   "input_draw",
                   "1",
                   "1 = a waiting key press, click or wheel turn gets a frame at once instead of waiting for the interval");
}

bool Install(PatchContext& ctx) {
    g_on         = ctx.on;
    float* table = ctx.game.As<float>(GameVar::gGameSpeedRenderInterval);
    // The vanilla value proves the address is the table we expect.
    if (table[kSpeed5] != kVanillaSpeed5) {
        log::Error("speed5_frame_interval: table holds {} at speed 5, expected {}; not changed", table[kSpeed5], kVanillaSpeed5);
        return false;
    }
    double seconds = ctx.config.GetDouble("speed5_frame_interval", "seconds");
    if (!std::isfinite(seconds) || seconds < 0.02 || seconds > 1.0) {
        log::Warn("speed5_frame_interval: seconds = {} out of range 0.02..1.0; using 0.25", seconds);
        seconds = 0.25;
    }
    const float value = float(seconds);
    // In .rdata on Windows; RenderDetour writes to it too, so it has to stay writable.
    if (!platform::MakeWritable(&table[kSpeed5], sizeof value))
        return log::Error("speed5_frame_interval: the table could not be written"), false;
    g_table   = table;
    g_seconds = value;
    if (ctx.config.GetBool("speed5_frame_interval", "input_draw")) {
        const auto& g = ctx.game;
        g_speedOffset = g.Offset(GameField::CGameState_GameSpeed);
        g_pump        = reinterpret_cast<PumpFn>(g.Get(GameFn::SDL_PumpEvents));
        g_peep        = reinterpret_cast<PeepFn>(g.Get(GameFn::SDL_PeepEvents));
        g_mainThread  = pthread_self();
        ctx.hooks.Add(g.Get(GameFn::CGameState_RenderFrameIfNeeded), &RenderDetour, &g_render, "CGameState::RenderFrameIfNeeded");
        log::Info("speed5_frame_interval: a waiting key press or click gets a frame at once");
    }
    return ctx.hooks.Ok();
}

void Switched(bool on) {
    g_table[kSpeed5] = on ? g_seconds : kVanillaSpeed5;
    if (on)
        log::Info("speed5_frame_interval: speed 5 frame interval {} s -> {} s", kVanillaSpeed5, g_seconds);
}

void Report() {
    if (g_render)
        log::Info("speed5_frame_interval: {} frames drawn at once for waiting input", g_forcedFrames);
}

} // namespace eu4cp::frame_interval
