// estates_monthly_validity (from EU4Perf): estates are added or removed on the country's own day of the month instead
// of every day.
//
// Every day CCountry::DailyUpdateSerial calls CCountry::UpdateEstates(monthlyDay, false) for every country. It asks
// CEstateType::IsValidForCountry (the estate's script condition) for every estate type, then adds the estate when it
// is valid and missing, and removes it when it is present and no longer valid; on the country's own day of the month
// (monthlyDay) it also does the monthly estate work. Checked on Linux (1.37.5): IsValidForCountry has no other caller,
// and its answer is used only by that add/remove step.
//
// Outside the country's own day the patch answers IsValidForCountry with "valid exactly when the country already has
// the estate", which makes add/remove do nothing; the rest of the daily call runs as in the game. Only the daily call
// (recognised by its return address, checked at install) is affected: reform changes, tag changes, new trading cities
// and estate kingdoms still re-check at once. Not while a save loads, and only while the patch's gate is open.

#include <atomic>
#include <cstdint>
#include <cstring>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::estates_monthly_validity {
namespace {

using UpdateFn            = void (*)(void* country, bool monthlyDay, bool b);
using ValidFn             = bool (*)(const void* type, uint64_t tag, void* error);
using HasFn               = bool (*)(const void* country, const void* type);
UpdateFn g_update         = nullptr;
ValidFn g_valid           = nullptr;
HasFn g_has               = nullptr;
const void* g_dailyReturn = nullptr;
void** g_gameState        = nullptr;
size_t g_loaderOffset = 0, g_tagOffset = 0;
const session::Gate* g_gate = nullptr;
std::atomic<uint64_t> g_answered{0};

thread_local void* t_country = nullptr; // set during a daily UpdateEstates that is not on the country's own day

uint16_t TagIndex(uint64_t tag) {
    return uint16_t(tag >> 32);
}

bool Active() {
    if (!g_gate->active.load(std::memory_order_relaxed))
        return false;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    return gs && *reinterpret_cast<void* const*>(gs + g_loaderOffset) == nullptr;
}

void UpdateDetour(void* country, bool monthlyDay, bool b) {
    if (monthlyDay || __builtin_return_address(0) != g_dailyReturn || !Active())
        return g_update(country, monthlyDay, b);
    t_country = country;
    g_update(country, monthlyDay, b);
    t_country = nullptr;
}

bool ValidDetour(const void* type, uint64_t tag, void* error) {
    void* c = t_country;
    if (!c)
        return g_valid(type, tag, error);
    uint64_t own = 0;
    std::memcpy(&own, static_cast<const uint8_t*>(c) + g_tagOffset, 8);
    if (TagIndex(tag) != TagIndex(own))
        return g_valid(type, tag, error);
    const uint64_t n = g_answered.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n == 1000000)
        log::Info("estates_monthly_validity: {} estate checks answered from the country's current estates", n);
    return g_has(c, type);
}

} // namespace

bool Install(PatchContext& ctx) {
    const GameBinding& g = ctx.game;
    if (!ctx.gate)
        return false;
    g_gate          = ctx.gate;
    g_has           = reinterpret_cast<HasFn>(g.Get(GameFn::CCountry_HasEstate));
    g_gameState     = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_loaderOffset  = size_t(g.Offset(GameField::CGameState_Loader));
    g_tagOffset     = size_t(g.Offset(GameField::CCountry_Tag));
    g_dailyReturn   = static_cast<const uint8_t*>(g.Get(GameFn::CCountry_DailyUpdateSerial)) +
                      g.Offset(GameField::CCountry_DailyUpdateSerial_EstatesReturn);
    const auto* ret = static_cast<const uint8_t*>(g_dailyReturn);
    int32_t rel     = 0;
    std::memcpy(&rel, ret - 4, 4);
    if (ret[-5] != 0xe8 || ret + rel != g.Get(GameFn::CCountry_UpdateEstates)) {
        log::Error("estates_monthly_validity: no call of CCountry::UpdateEstates before the expected return address");
        return false;
    }
    ctx.hooks.Add(g.Get(GameFn::CCountry_UpdateEstates), &UpdateDetour, &g_update, "CCountry::UpdateEstates");
    ctx.hooks.Add(g.Get(GameFn::CEstateType_IsValidForCountry), &ValidDetour, &g_valid, "CEstateType::IsValidForCountry");
    return ctx.hooks.Ok();
}

void Report() {
    if (g_answered.load())
        log::Info("estates_monthly_validity: {} estate checks answered from the country's current estates", g_answered.load());
}

} // namespace eu4cp::estates_monthly_validity
