// fix_support_independence_crash: a use-after-free in the unpatched game, fixed.
//
// CDependency::OnDisable(bool, bool) runs when a subject relation ends or moves to another overlord (an overlord
// annexed in a peace deal, independence granted, a march designated). It walks the subject's list of countries
// supporting its independence (a cache that only CCountry::RefreshKnowledge builds) and, for each supporter, removes
// that support, refreshes the supporter and then refreshes the subject itself - but RefreshKnowledge(subject) frees
// the very list being walked and builds a new one, and the loop then reads its next node from freed memory. Whether
// that crashes depends on whether the memory was reused yet: the game crashes now and then on such a peace deal
// (seen in testing: SIGSEGV in CDependency::OnDisable from CPeaceOffer::Execute_Annex), and when it does not, the
// loop may skip or repeat supporters.
//
// Reproduced with tools/test/autotest.sh --scenario "SHL DAN SWE FRA ENG" on the 1452 benchmark save (France and England
// support Schleswig-Holstein's independence, Sweden annexes Denmark): the unpatched game crashed in 4 of 4 runs, with
// the fix 0 of 6 (with and without glibc overwriting freed memory), and Schleswig-Holstein ends with no supporters.
//
// The fix: inside that loop the subject's own refresh (recognised by its return address in OnDisable) is held back,
// so the list stays valid and every supporter it listed is handled once. When OnDisable returns, the subject is
// refreshed and then gets the two updates that followed its refresh in the loop (UpdateCasusBellis,
// CalcDiploRelations), so it ends as the loop meant it to. Nothing else changes.
//
// A bug fix: on by default in single player; in multiplayer only with multiplayer = 1 (every player then has it).

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::fix_support_independence_crash {
namespace {

using OnDisableFn                  = void (*)(void* dependency, bool a, bool b);
using RefreshFn                    = void (*)(void* country, const char* fileline);
using UpdateCbFn                   = void (*)(void* country, bool a, const char* fileline);
using CalcFn                       = void (*)(void* cached);
OnDisableFn g_onDisable            = nullptr;
RefreshFn g_refresh                = nullptr;
UpdateCbFn g_updateCb              = nullptr;
CalcFn g_calcDiplo                 = nullptr;
UpdateCbFn g_updateCbInner         = nullptr; // where CCountry::UpdateCasusBellis is inlined: what it forwards to
size_t g_casusBellis               = 0;
const void* g_subjectRefreshReturn = nullptr;
size_t g_cachedData                = 0;
const session::Gate* g_gate        = nullptr;
std::atomic<uint64_t> g_heldBack{0}, g_calls{0}, g_onDisables{0};
const char kFileline[] = "eu4cp: fix_support_independence_crash";

thread_local int t_depth      = 0;
thread_local void* t_deferred = nullptr; // the subject whose refresh was held back in the current OnDisable

void OnDisableDetour(void* dependency, bool a, bool b) {
    void* const outer = t_deferred;
    t_deferred        = nullptr;
    ++t_depth;
    g_onDisables.fetch_add(1, std::memory_order_relaxed);
    g_onDisable(dependency, a, b);
    --t_depth;
    void* const subject = t_deferred;
    t_deferred          = outer;
    if (!subject)
        return;
    g_refresh(subject, kFileline);
    if (g_updateCb)
        g_updateCb(subject, true, nullptr);
    else // as the inlined CCountry::UpdateCasusBellis
        g_updateCbInner(*reinterpret_cast<void**>(static_cast<uint8_t*>(subject) + g_casusBellis), true, nullptr);
    g_calcDiplo(static_cast<uint8_t*>(subject) + g_cachedData);
    g_calls.fetch_add(1, std::memory_order_relaxed);
}

void RefreshDetour(void* country, const char* fileline) {
    if (t_depth > 0 && __builtin_return_address(0) == g_subjectRefreshReturn && g_gate->active.load(std::memory_order_relaxed)) {
        t_deferred = country;
        if (g_heldBack.fetch_add(1, std::memory_order_relaxed) == 0)
            log::Info("fix_support_independence_crash: a subject's refresh held back while its independence supporters "
                      "are removed (the unpatched game frees the list it is walking here)");
        return;
    }
    g_refresh(country, fileline);
}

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
    g_gate       = ctx.gate;
    g_updateCb   = reinterpret_cast<UpdateCbFn>(g.Get(GameFn::CCountry_UpdateCasusBellis));
    g_calcDiplo  = reinterpret_cast<CalcFn>(g.Get(GameFn::CCountryCachedData_CalcDiploRelations));
    g_cachedData = size_t(g.Offset(GameField::CCountry_CachedData));
    if (!g_updateCb) {
        g_updateCbInner = reinterpret_cast<UpdateCbFn>(g.Get(GameFn::CCountryCasusBellis_UpdateCasusBellis));
        g_casusBellis   = size_t(std::max(g.Offset(GameField::CCountry_CasusBellis), 0));
        if (!g_updateCbInner || g_casusBellis == 0)
            return log::Error("fix_support_independence_crash: no casus belli update is bound"), false;
    }
    const auto* ret = static_cast<const uint8_t*>(g.Get(GameFn::CDependency_OnDisable)) +
                      g.Offset(GameField::CDependency_OnDisable_SubjectRefreshReturn);
    if (!CallsAt(ret, g.Get(GameFn::CCountry_RefreshKnowledge))) {
        log::Error("fix_support_independence_crash: no RefreshKnowledge call at the expected place in "
                   "CDependency::OnDisable");
        return false;
    }
    g_subjectRefreshReturn = ret;
    ctx.hooks.Add(g.Get(GameFn::CDependency_OnDisable), &OnDisableDetour, &g_onDisable, "CDependency::OnDisable");
    ctx.hooks.Add(g.Get(GameFn::CCountry_RefreshKnowledge), &RefreshDetour, &g_refresh, "CCountry::RefreshKnowledge");
    return ctx.hooks.Ok();
}

void Report() {
    if (g_onDisables.load())
        log::Info("fix_support_independence_crash: {} subject relations ended or moved, {} of them with independence "
                  "supporters ({} subject refreshes held back)",
                  g_onDisables.load(),
                  g_calls.load(),
                  g_heldBack.load());
}

} // namespace eu4cp::fix_support_independence_crash
