// measure: game speed per game month, for benchmarking patches against vanilla.
//
// Hooks CGameState::HandleDailyTick (one whole game day, monthly work included) and CGameState::MonthlyUpdate
// (the monthly part; HandleDailyTick calls it after DailyUpdate on the first of the month). MonthlyUpdate calls
// from outside a tick (new-game setup) are ignored.
//
// Two figures per month:
//   tick ms   - main-thread time inside the game's day ticks: independent of game speed and pausing.
//   days/s    - game days per wall-clock second. Gaps between ticks longer than [measure] pause_gap are treated as
//               pauses and left out. Only meaningful at speed 5 (speeds 1-4 wait for the game's day timer).
//
// Start-up: seconds from the library's load (process start) to the start and end of the big loading phases, and to
// the first time the main menu is shown. Phases can nest (the log shows each one's start and duration).

#include <atomic>
#include <chrono>
#include <cstdio>
#include <format>
#include <type_traits>
#include <utility>

#include "core/Log.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::measure {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

using Clock     = std::chrono::steady_clock;
using TickFn    = void (*)(void* gameState);
using MonthlyFn = void (*)(void* gameState, bool arg);

double Ms(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}

struct Period {
    long days     = 0;
    double tickMs = 0, tickMaxMs = 0, monthlyMs = 0, activeWallS = 0;

    void Add(const Period& o) {
        days += o.days;
        tickMs += o.tickMs;
        tickMaxMs = std::max(tickMaxMs, o.tickMaxMs);
        monthlyMs += o.monthlyMs;
        activeWallS += o.activeWallS;
    }
    double DaysPerSecond() const { return activeWallS > 0 ? days / activeWallS : 0; }
    double AvgTickMs() const { return days ? tickMs / days : 0; }
};

// Only touched on the game's main thread (the daily tick runs there). All trivially constructible: this file's
// globals may be initialised after the library's load-time constructor has started.
TickFn g_tickOriginal       = nullptr;
MonthlyFn g_monthlyOriginal = nullptr;
bool g_inTick               = false;
double g_pauseGapS          = 1.0;
std::FILE* g_csv            = nullptr;
bool g_haveLastTickEnd      = false;
constinit Clock::time_point g_lastTickEnd{};
Period g_month, g_year;
long g_monthIndex = 0;

void ReportMonth() {
    ++g_monthIndex;
    const Period& m = g_month;
    log::Info("measure: month {:4}: {:2} days, {:6.2f} d/s, tick {:7.1f} ms/day (max {:7.1f}), monthly {:7.1f} ms",
              g_monthIndex,
              m.days,
              m.DaysPerSecond(),
              m.AvgTickMs(),
              m.tickMaxMs,
              m.monthlyMs);
    if (g_csv) {
        const std::string row = std::format("{},{},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f}\n",
                                            g_monthIndex,
                                            m.days,
                                            m.activeWallS,
                                            m.DaysPerSecond(),
                                            m.AvgTickMs(),
                                            m.tickMaxMs,
                                            m.monthlyMs);
        std::fwrite(row.data(), 1, row.size(), g_csv);
        std::fflush(g_csv);
    }
    g_year.Add(m);
    g_month = {};
    if (g_monthIndex % 12 == 0) {
        log::Info("measure: == months {}-{}: {} days in {:.1f} s = {:.2f} d/s, tick {:.1f} ms/day, monthly {:.1f} ms/month",
                  g_monthIndex - 11,
                  g_monthIndex,
                  g_year.days,
                  g_year.activeWallS,
                  g_year.DaysPerSecond(),
                  g_year.AvgTickMs(),
                  g_year.monthlyMs / 12);
        g_year = {};
    }
}

void TickDetour(void* gameState) {
    if (!On())
        return g_tickOriginal(gameState);
    const auto start = Clock::now();
    if (g_haveLastTickEnd) {
        const double gapS = std::chrono::duration<double>(start - g_lastTickEnd).count();
        if (gapS <= g_pauseGapS)
            g_month.activeWallS += gapS;
    }
    g_inTick = true;
    g_tickOriginal(gameState);
    g_inTick       = false;
    const auto end = Clock::now();

    const double ms = Ms(end - start);
    g_month.activeWallS += ms / 1000;
    g_month.tickMs += ms;
    g_month.tickMaxMs = std::max(g_month.tickMaxMs, ms);
    ++g_month.days;
    g_lastTickEnd     = end;
    g_haveLastTickEnd = true;
}

void MonthlyDetour(void* gameState, bool arg) {
    if (!g_inTick)
        return g_monthlyOriginal(gameState, arg);
    // Report the month that just ended (this tick's day counts toward the new month).
    if (g_month.days > 0)
        ReportMonth();
    const auto start = Clock::now();
    g_monthlyOriginal(gameState, arg);
    g_month.monthlyMs += Ms(Clock::now() - start);
}

// --- start-up timing -------------------------------------------------------------------------------------------

constinit Clock::time_point g_loadTime{};
bool g_menuShown = false;

double SinceLoad(Clock::time_point t) {
    return std::chrono::duration<double>(t - g_loadTime).count();
}

// One timed detour per game function: Phase<Id, R, Args...>::Detour calls Phase::original.
template<GameFn Fn, class R, class... Args>
struct Phase {
    static inline R (*original)(Args...) = nullptr;
    static inline const char* name       = nullptr;
    static R Detour(Args... args) {
        if (!On())
            return original(args...);
        const auto start = Clock::now();
        log::Info("measure: startup: {} begins at {:.2f} s", name, SinceLoad(start));
        if constexpr (std::is_void_v<R>) {
            original(args...);
            log::Info("measure: startup: {} took {:.2f} s", name, std::chrono::duration<double>(Clock::now() - start).count());
        }
        else {
            R r = original(args...);
            log::Info("measure: startup: {} took {:.2f} s", name, std::chrono::duration<double>(Clock::now() - start).count());
            return r;
        }
    }
    static void Add(PatchContext& ctx, const char* label) {
        name = label;
        if (ctx.game.Has(Fn))
            ctx.hooks.Add(ctx.game.Get(Fn), &Detour, &original, label);
    }
};

// --- save timing ------------------------------------------------------------------------------------------------

using SaveTaskFn          = void (*)(const void*);
SaveTaskFn g_saveOriginal = nullptr;
uint64_t g_saves          = 0;
double g_saveMsTotal      = 0;
void SaveDetour(const void* task) {
    if (!On())
        return g_saveOriginal(task);
    const auto start = Clock::now();
    g_saveOriginal(task);
    const double ms = Ms(Clock::now() - start);
    ++g_saves;
    g_saveMsTotal += ms;
    log::Info("measure: save {} took {:.0f} ms (average {:.0f} ms)", g_saves, ms, g_saveMsTotal / g_saves);
}

using FrontEndShowFn          = void (*)(void*);
FrontEndShowFn g_showOriginal = nullptr;
void ShowDetour(void* self) {
    if (!std::exchange(g_menuShown, true) && On()) {
        log::Info("measure: startup: main menu shown {:.2f} s after process start", SinceLoad(Clock::now()));
        ReportInstalledPatches();
    }
    g_showOriginal(self);
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("measure", "pause_gap", "1.0", "seconds without a new game day after which the time counts as paused");
}

bool Install(PatchContext& ctx) {
    g_on        = ctx.on;
    g_loadTime  = Clock::now();
    g_pauseGapS = ctx.config.GetDouble("measure", "pause_gap");
    if (g_pauseGapS <= 0)
        g_pauseGapS = 1.0;

    ctx.hooks.Add(ctx.game.Get(GameFn::CGameState_HandleDailyTick), &TickDetour, &g_tickOriginal, "CGameState::HandleDailyTick");
    ctx.hooks.Add(ctx.game.Get(GameFn::CGameState_MonthlyUpdate),
                  &MonthlyDetour,
                  &g_monthlyOriginal,
                  "CGameState::MonthlyUpdate");
    // Start-up phases are optional: a missing one just is not timed.
    Phase<GameFn::CApplication_Init, void, void*>::Add(ctx, "CApplication::Init");
    Phase<GameFn::CEU4Application_LoadDatabases, void, void*>::Add(ctx, "CEU4Application::LoadDatabases");
    Phase<GameFn::CApplication_LoadAssets, void, void*, bool, bool, const char*>::Add(ctx, "CApplication::LoadAssets");
    Phase<GameFn::CApplication_InitPostRead, void, void*>::Add(ctx, "CApplication::InitPostRead");
    // The game's DLC ownership check: on some launches it MD5-hashes every DLC archive (~1.9 s). Timed only, so start-up
    // comparisons can tell it apart; never changed by any patch.
    Phase<GameFn::CDLCManager_VerifyAllDLCOwnership, void, void*, bool>::Add(ctx, "CDLCManager::VerifyAllDLCOwnership");
    // The whole save (content, checksum, zip): on the main thread for an autosave.
    if (ctx.game.Has(GameFn::CGameStateSaveTask_Run))
        ctx.hooks.Add(ctx.game.Get(GameFn::CGameStateSaveTask_Run),
                      &SaveDetour,
                      &g_saveOriginal,
                      "CGameStateSaveTask::operator()");
    if (ctx.game.Has(GameFn::CFrontEndState_Show))
        ctx.hooks.Add(ctx.game.Get(GameFn::CFrontEndState_Show), &ShowDetour, &g_showOriginal, "CFrontEndState::Show");
    return ctx.hooks.Ok();
}

void Switched(bool on) {
    g_month           = {};
    g_haveLastTickEnd = false;
    if (!on || g_csv)
        return;
    const auto csvPath = platform::DataDirectory() / "eu4cp_measure.csv";
    g_csv              = platform::OpenFile(csvPath, "wb");
    if (g_csv)
        std::fputs("month,days,active_wall_s,days_per_s,tick_ms_avg,tick_ms_max,monthly_ms\n", g_csv);
    else
        log::Warn("measure: cannot write {}", csvPath.string());
}

} // namespace eu4cp::measure
