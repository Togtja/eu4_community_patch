// monthly_skip_dead_tags (from EU4Perf): the monthly tick skips countries that own no provinces.
//
// CGameState::MonthlyUpdate runs CCountry::MonthlyUpdateSerial for every tag in the database (~1360), about half of
// them dead (no provinces). For a dead tag it only ages the tag's own state (relations, temporary modifiers,
// corruption, power projection...); the parts that touch other countries run for living countries only. The patch
// skips that one call (recognised by its return address in CGameState::MonthlyUpdate) for tags with no provinces,
// so their state stays as it was when they died. A tag that comes back is created through
// NDynamicCountries::CreateCountry, which runs its daily and monthly update itself; the other callers
// (CreateCountry, CustomCountryManager::OnStartGame) are never skipped. Tags of type 7, which the game treats
// specially, are always updated, as in EU4Perf.
//
// Not while a save loads, and only while the patch's gate is open (single player with its switch on, or
// multiplayer with [multiplayer] multiplayer = 1).

#include <atomic>
#include <cstdint>
#include <cstring>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::monthly_skip_dead_tags {
namespace {

using UpdateFn              = void (*)(void* country, bool a, bool b);
UpdateFn g_update           = nullptr;
const void* g_monthlyReturn = nullptr; // the return address of the call in CGameState::MonthlyUpdate
void** g_gameState          = nullptr;
size_t g_loaderOffset = 0, g_provincesOffset = 0, g_tagTypeOffset = 0;
const session::Gate* g_gate = nullptr;
std::atomic<uint64_t> g_ran{0}, g_skipped{0};

void Report(uint64_t ran, uint64_t skipped) {
    log::Info("monthly_skip_dead_tags: {} monthly country updates run, {} skipped for tags without provinces", ran, skipped);
}

bool Skip(const void* country) {
    if (!g_gate->active.load(std::memory_order_relaxed))
        return false;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    if (!gs || *reinterpret_cast<void* const*>(gs + g_loaderOffset) != nullptr)
        return false;
    const auto* c = static_cast<const uint8_t*>(country);
    return *reinterpret_cast<const int32_t*>(c + g_provincesOffset) == 0 && c[g_tagTypeOffset] != 7;
}

void UpdateDetour(void* country, bool a, bool b) {
    if (__builtin_return_address(0) == g_monthlyReturn && Skip(country)) {
        if (g_skipped.fetch_add(1, std::memory_order_relaxed) + 1 == 20000)
            Report(g_ran.load(), 20000);
        return;
    }
    g_update(country, a, b);
    g_ran.fetch_add(1, std::memory_order_relaxed);
}

} // namespace

bool Install(PatchContext& ctx) {
    const GameBinding& g = ctx.game;
    if (!ctx.gate)
        return false;
    g_gate            = ctx.gate;
    g_gameState       = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_loaderOffset    = size_t(g.Offset(GameField::CGameState_Loader));
    g_provincesOffset = size_t(g.Offset(GameField::CCountry_NumOwnedProvinces));
    g_tagTypeOffset   = size_t(g.Offset(GameField::CCountry_TagType));
    g_monthlyReturn   = static_cast<const uint8_t*>(g.Get(GameFn::CGameState_MonthlyUpdate)) +
                        g.Offset(GameField::CGameState_MonthlyUpdate_CountryReturn);
    // The 5 bytes before the return address must be "call CCountry::MonthlyUpdateSerial" (e8 rel32).
    const auto* ret = static_cast<const uint8_t*>(g_monthlyReturn);
    int32_t rel     = 0;
    std::memcpy(&rel, ret - 4, 4);
    if (ret[-5] != 0xe8 || ret + rel != g.Get(GameFn::CCountry_MonthlyUpdateSerial)) {
        log::Error("monthly_skip_dead_tags: no call of CCountry::MonthlyUpdateSerial before the expected return address");
        return false;
    }
    ctx.hooks.Add(g.Get(GameFn::CCountry_MonthlyUpdateSerial), &UpdateDetour, &g_update, "CCountry::MonthlyUpdateSerial");
    return ctx.hooks.Ok();
}

void Report() {
    if (g_ran.load() + g_skipped.load())
        Report(g_ran.load(), g_skipped.load());
}

} // namespace eu4cp::monthly_skip_dead_tags
