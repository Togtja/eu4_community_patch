// tradition_refresh (from EU4Perf): the monthly tradition decay no longer forces a full country refresh.
//
// CCountry::SetArmyTradition / SetNavyTradition raise the country's "needs refresh" flag whenever the value changes,
// and the country's next DailyUpdateSerial then rebuilds everything derived from it: knowledge of other countries,
// the opinion cache, modifiers, casus belli, power projection. Tradition decays every month for almost every
// country (in CCountry::MonthlyUpdateSerial), so every country did a full rebuild every month for that alone.
//
// Of that rebuild only the modifiers read the tradition, and on this build MonthlyUpdateSerial recalculates the
// modifiers itself (CalculateModifier) a few calls after the decay, unconditionally. So the patch takes back the
// refresh flag that the two decay calls raise - recognised by their return addresses in MonthlyUpdateSerial, and
// only when the flag was not already set - and leaves everything else to the game. Tradition changes anywhere else
// (battles, events, piracy, regiment costs, player commands) keep the game's refresh.
//
// The drawback, as in EU4Perf: that decay was an incidental monthly full refresh of every country, and some data is
// refreshed only there (loan size, average unrest and autonomy, ships protecting trade, state development, AI
// opinions of others). Without it that data updates when something else refreshes the country.
//
// Not while a save loads, and only while the patch's gate is open.
//
// Windows: MonthlyUpdateSerial decays through CCountry::AddArmyTradition / AddNavyTradition (Set with the sum), which
// the Linux build inlines; the patch hooks those there, at their return addresses in MonthlyUpdateSerial. Checked in
// that build too: CalculateModifier follows the decay, and no branch between them passes it.

#include <atomic>
#include <cstdint>
#include <cstring>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::tradition_refresh {
namespace {

using SetFn     = void (*)(void* country, const void* value);
SetFn g_setArmy = nullptr, g_setNavy = nullptr;
const void* g_armyReturn = nullptr; // return addresses of the decay calls in CCountry::MonthlyUpdateSerial
const void* g_navyReturn = nullptr;
void** g_gameState       = nullptr;
size_t g_loaderOffset = 0, g_needsOffset = 0, g_lineOffset = 0;
const session::Gate* g_gate = nullptr;
std::atomic<uint64_t> g_kept{0}, g_dropped{0};

void Report(uint64_t dropped, uint64_t kept) {
    log::Info("tradition_refresh: {} full refreshes after the monthly tradition decay dropped, {} kept (already "
              "pending or no change)",
              dropped,
              kept);
}

bool Active() {
    if (!g_gate->active.load(std::memory_order_relaxed))
        return false;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    return gs && *reinterpret_cast<void* const*>(gs + g_loaderOffset) == nullptr;
}

void Set(SetFn orig, const void* decayReturn, const void* ret, void* country, const void* value) {
    if (ret != decayReturn || !Active())
        return orig(country, value);
    auto* c              = static_cast<uint8_t*>(country);
    bool& needs          = *reinterpret_cast<bool*>(c + g_needsOffset);
    const char*& line    = *reinterpret_cast<const char**>(c + g_lineOffset);
    const bool wasNeeded = needs;
    const char* wasLine  = line;
    orig(country, value);
    // cppcheck-suppress incorrectLogicOperator ; orig() may have set needs
    if (wasNeeded || !needs) {
        g_kept.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    needs = false;
    line  = wasLine;
    if (g_dropped.fetch_add(1, std::memory_order_relaxed) + 1 == 100000)
        Report(100000, g_kept.load());
}

void SetArmyDetour(void* country, const void* value) {
    Set(g_setArmy, g_armyReturn, __builtin_return_address(0), country, value);
}
void SetNavyDetour(void* country, const void* value) {
    Set(g_setNavy, g_navyReturn, __builtin_return_address(0), country, value);
}

// The 5 bytes before `ret` must be "call target" (e8 rel32).
bool CallsAt(const uint8_t* ret, const void* target) {
    int32_t rel = 0;
    std::memcpy(&rel, ret - 4, 4);
    return ret[-5] == 0xe8 && ret + rel == target;
}

} // namespace

bool Install(PatchContext& ctx) {
    const GameBinding& g = ctx.game;
    if (!ctx.gate)
        return false;
    g_gate              = ctx.gate;
    g_gameState         = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_loaderOffset      = size_t(g.Offset(GameField::CGameState_Loader));
    g_needsOffset       = size_t(g.Offset(GameField::CCountry_NeedsRefresh));
    g_lineOffset        = size_t(g.Offset(GameField::CCountry_NeedsRefreshFileline));
    const auto* monthly = static_cast<const uint8_t*>(g.Get(GameFn::CCountry_MonthlyUpdateSerial));
    const auto* army    = monthly + g.Offset(GameField::CCountry_MonthlyUpdate_ArmyTraditionReturn);
    const auto* navy    = monthly + g.Offset(GameField::CCountry_MonthlyUpdate_NavyTraditionReturn);
    const auto* calc    = monthly + g.Offset(GameField::CCountry_MonthlyUpdate_CalculateModifierReturn);
#ifdef _WIN32
    const GameFn armyFn = GameFn::CCountry_AddArmyTradition, navyFn = GameFn::CCountry_AddNavyTradition;
#else
    const GameFn armyFn = GameFn::CCountry_SetArmyTradition, navyFn = GameFn::CCountry_SetNavyTradition;
#endif
    // The decay calls, and the modifier recalculation after them that makes the dropped refresh safe, must be where
    // this build has them; and the recalculation must come after the decay.
    if (!CallsAt(army, g.Get(armyFn)) || !CallsAt(navy, g.Get(navyFn)) ||
        !CallsAt(calc, g.Get(GameFn::CCountry_CalculateModifier)) || army >= navy || navy >= calc) {
        log::Error("tradition_refresh: CCountry::MonthlyUpdateSerial does not have the expected decay and "
                   "CalculateModifier calls");
        return false;
    }
    g_armyReturn = army;
    g_navyReturn = navy;
    ctx.hooks.Add(g.Get(armyFn), &SetArmyDetour, &g_setArmy, GameFnId(armyFn));
    ctx.hooks.Add(g.Get(navyFn), &SetNavyDetour, &g_setNavy, GameFnId(navyFn));
    return ctx.hooks.Ok();
}

void Report() {
    if (g_kept.load() + g_dropped.load())
        Report(g_dropped.load(), g_kept.load());
}

} // namespace eu4cp::tradition_refresh
