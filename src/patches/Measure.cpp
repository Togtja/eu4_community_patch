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

#include <chrono>
#include <cstdio>
#include <format>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::measure {
namespace {

using Clock = std::chrono::steady_clock;
using TickFn = void (*)(void* gameState);
using MonthlyFn = void (*)(void* gameState, bool arg);

double Ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

struct Period {
  long days = 0;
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
TickFn g_tickOriginal = nullptr;
MonthlyFn g_monthlyOriginal = nullptr;
bool g_inTick = false;
double g_pauseGapS = 1.0;
std::FILE* g_csv = nullptr;
bool g_haveLastTickEnd = false;
Clock::time_point g_lastTickEnd;
Period g_month, g_year;
long g_monthIndex = 0;

void ReportMonth() {
  ++g_monthIndex;
  const Period& m = g_month;
  log::Info("measure: month {:4}: {:2} days, {:6.2f} d/s, tick {:7.1f} ms/day (max {:7.1f}), monthly {:7.1f} ms",
            g_monthIndex, m.days, m.DaysPerSecond(), m.AvgTickMs(), m.tickMaxMs, m.monthlyMs);
  if (g_csv) {
    const std::string row = std::format("{},{},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f}\n", g_monthIndex, m.days,
                                        m.activeWallS, m.DaysPerSecond(), m.AvgTickMs(), m.tickMaxMs, m.monthlyMs);
    std::fwrite(row.data(), 1, row.size(), g_csv);
    std::fflush(g_csv);
  }
  g_year.Add(m);
  g_month = {};
  if (g_monthIndex % 12 == 0) {
    log::Info("measure: == months {}-{}: {} days in {:.1f} s = {:.2f} d/s, tick {:.1f} ms/day, monthly {:.1f} ms/month",
              g_monthIndex - 11, g_monthIndex, g_year.days, g_year.activeWallS, g_year.DaysPerSecond(),
              g_year.AvgTickMs(), g_year.monthlyMs / 12);
    g_year = {};
  }
}

void TickDetour(void* gameState) {
  const auto start = Clock::now();
  if (g_haveLastTickEnd) {
    const double gapS = std::chrono::duration<double>(start - g_lastTickEnd).count();
    if (gapS <= g_pauseGapS) g_month.activeWallS += gapS;
  }
  g_inTick = true;
  g_tickOriginal(gameState);
  g_inTick = false;
  const auto end = Clock::now();

  const double ms = Ms(end - start);
  g_month.activeWallS += ms / 1000;
  g_month.tickMs += ms;
  g_month.tickMaxMs = std::max(g_month.tickMaxMs, ms);
  ++g_month.days;
  g_lastTickEnd = end;
  g_haveLastTickEnd = true;
}

void MonthlyDetour(void* gameState, bool arg) {
  if (!g_inTick) return g_monthlyOriginal(gameState, arg);
  // Report the month that just ended (this tick's day counts toward the new month).
  if (g_month.days > 0) ReportMonth();
  const auto start = Clock::now();
  g_monthlyOriginal(gameState, arg);
  g_month.monthlyMs += Ms(Clock::now() - start);
}

}  // namespace

void DeclareOptions(Config& config) {
  config.Declare("measure", "pause_gap", "1.0",
                 "seconds between two game days above which the time counts as paused (measure only)");
}

bool Install(PatchContext& ctx) {
  g_pauseGapS = ctx.config.GetDouble("measure", "pause_gap");
  if (g_pauseGapS <= 0) g_pauseGapS = 1.0;

  const auto csvPath = ctx.dataDir / "eu4cp_measure.csv";
  g_csv = std::fopen(csvPath.string().c_str(), "w");
  if (g_csv) std::fputs("month,days,active_wall_s,days_per_s,tick_ms_avg,tick_ms_max,monthly_ms\n", g_csv);
  else log::Warn("measure: cannot write {}", csvPath.string());

  ctx.hooks.Add(ctx.game.Get(GameFn::CGameState_HandleDailyTick), &TickDetour, &g_tickOriginal,
                "CGameState::HandleDailyTick");
  ctx.hooks.Add(ctx.game.Get(GameFn::CGameState_MonthlyUpdate), &MonthlyDetour, &g_monthlyOriginal,
                "CGameState::MonthlyUpdate");
  return ctx.hooks.Ok();
}

}  // namespace eu4cp::measure
