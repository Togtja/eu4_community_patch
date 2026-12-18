// diplomacy_change_monthly (from EU4Perf): the daily "diplomacy changed" sweep runs on the 1st of each month only.
//
// CCountry::DailyUpdateSerialCheckDiplomacyChange runs for every country every day. It walks all of the country's
// CDiplomacyStatus entries (72 bytes, one per country in the database) and clears their "has changed" bit, which
// CDiplomacyStatus::SetHasChanged raises when a relation changes. Checked on the Linux binary (1.37.5): the bit is
// read only by
//   - this function, which beyond clearing acts only while a save is being loaded (CCurrentGameState +0x7470, the
//     loader, is set): it then refreshes the diplomacy view and rebuilds the trade-node paths of navies;
//   - CDiplomacyStatus::DoWriteMembers / HasAnythingToWrite (the save writer), and
//   - CDiplomacyStatus::TransferRelationsFrom (copies it along with the other flags).
// SetHasChanged does not raise it while a save loads. So skipping the sweep on other days changes no game rule:
// a save written mid-month marks the relations changed since the 1st instead of since yesterday, and loading such
// a save refreshes a few more navies' trade paths. It still changes the save file, so it is a gameplay patch: off
// by default, and in multiplayer only with [multiplayer] multiplayer = 1.
//
// The sweep always runs while a save loads, on the 1st, and whenever the patch's gate is closed (main menu,
// multiplayer without the opt-in).

#include <atomic>
#include <cstdint>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::diplomacy_change_monthly {
namespace {

using CheckFn       = void (*)(void* country);
using DayFn         = int (*)(const void* date);
CheckFn g_check     = nullptr;
DayFn g_dayOfMonth  = nullptr;
void** g_gameState  = nullptr; // &CCurrentGameState::_pInstance
size_t g_dateOffset = 0, g_loaderOffset = 0;
const session::Gate* g_gate = nullptr;
std::atomic<uint64_t> g_ran{0}, g_skipped{0};

bool MustRun() {
    if (!g_gate->active.load(std::memory_order_relaxed))
        return true;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    if (!gs)
        return true;
    if (*reinterpret_cast<void* const*>(gs + g_loaderOffset) != nullptr)
        return true; // a save is loading
    return g_dayOfMonth(gs + g_dateOffset) == 1;
}

void Report(uint64_t ran, uint64_t skipped);

void CheckDetour(void* country) {
    if (MustRun()) {
        g_check(country);
        g_ran.fetch_add(1, std::memory_order_relaxed);
    }
    else {
        // Once, after a while in a game: the counts show the day check works (about 1 run in 30).
        if (g_skipped.fetch_add(1, std::memory_order_relaxed) + 1 == 200000)
            Report(g_ran.load(), 200000);
    }
}

void Report(uint64_t ran, uint64_t skipped) {
    log::Info("diplomacy_change_monthly: {} country sweeps run, {} skipped ({:.0f}%)",
              ran,
              skipped,
              100.0 * double(skipped) / double(ran + skipped));
}

} // namespace

bool Install(PatchContext& ctx) {
    const GameBinding& g = ctx.game;
    if (!ctx.gate)
        return false;
    g_gate         = ctx.gate;
    g_dayOfMonth   = reinterpret_cast<DayFn>(g.Get(GameFn::CGregorianDate_GetDayOfMonth));
    g_gameState    = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_dateOffset   = size_t(g.Offset(GameField::CGameState_Date));
    g_loaderOffset = size_t(g.Offset(GameField::CGameState_Loader));
    ctx.hooks.Add(g.Get(GameFn::CCountry_CheckDiplomacyChange),
                  &CheckDetour,
                  &g_check,
                  "CCountry::DailyUpdateSerialCheckDiplomacyChange");
    return ctx.hooks.Ok();
}

void Report() {
    if (g_ran.load() + g_skipped.load())
        Report(g_ran.load(), g_skipped.load());
}

} // namespace eu4cp::diplomacy_change_monthly
