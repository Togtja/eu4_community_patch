// Autotest scenario "support_annex" (test only): reproduces the support-independence use-after-free on purpose.
//
//   autotest.ini: scenario = SUBJECT OVERLORD ANNEXER SUPPORTER [SUPPORTER...]
//
// When the run starts, each SUPPORTER starts supporting SUBJECT's independence (the game's own
// CSupportIndependenceAction::ExecuteDerived), SUBJECT is refreshed so its supporters list is built, and ANNEXER
// annexes OVERLORD (CCountry::Annex, as a peace deal does). OVERLORD's subjects then move to ANNEXER
// (ClearRelations -> CDependency::Transfer -> CDependency::OnDisable(true, true)), which walks SUBJECT's supporters
// list - the loop fix_support_independence_crash is about. Run under glibc's perturb tunable so freed memory is
// overwritten, the unpatched loop then reads garbage at once instead of only now and then.

#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"
#include "patches/autotest/AutotestScenario.h"

namespace eu4cp::autotest {
namespace {

using GetTagFn     = uint64_t (*)(const void* db, const char* name, bool);
using ActionCtorFn = void (*)(void* action, uint64_t from, uint64_t to, int date);
using ExecuteFn    = void (*)(const void* action);
using RefreshFn    = void (*)(void* country, const char* fileline);
using AnnexFn      = void (*)(void* country, uint64_t target, bool, bool, bool, bool, bool, bool);

struct Scenario {
    std::vector<std::string> tags; // subject, overlord, annexer, supporters...
    GetTagFn getTag         = nullptr;
    ActionCtorFn actionCtor = nullptr;
    ExecuteFn execute       = nullptr;
    RefreshFn refresh       = nullptr;
    AnnexFn annex           = nullptr;
    void** db               = nullptr;
    void** gameState        = nullptr;
    size_t countries = 0, supporters = 0, provinces = 0, date = 0;
};
Scenario* g_s = nullptr;

void* Country(uint64_t tag) {
    const auto index  = int16_t(tag >> 32);
    auto* const* list = *reinterpret_cast<void** const*>(static_cast<uint8_t*>(*g_s->db) + g_s->countries);
    return list[index];
}
int Provinces(void* c) {
    return *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(c) + g_s->provinces);
}
int ListLength(void* c) {
    int n = 0;
    for (auto* node = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(c) + g_s->supporters); node && n < 1000;
         node       = *reinterpret_cast<uint8_t**>(node + 0x10))
        ++n;
    return n;
}

} // namespace

bool ScenarioRequested() {
    return g_s != nullptr;
}

void SetScenario(const std::string& text, const GameBinding& g) {
    std::istringstream in(text);
    auto* s = new Scenario();
    for (std::string t; in >> t;)
        s->tags.push_back(t);
    if (s->tags.size() < 4)
        return log::Error("autotest: scenario needs SUBJECT OVERLORD ANNEXER SUPPORTER...");
    for (GameFn fn : {GameFn::CCountryDataBase_GetTag,
                      GameFn::CSupportIndependenceAction_Ctor,
                      GameFn::CSupportIndependenceAction_ExecuteDerived,
                      GameFn::CCountry_RefreshKnowledge,
                      GameFn::CCountry_Annex})
        if (!g.Has(fn))
            return log::Error("autotest: scenario: {} not found", GameFnId(fn));
    s->getTag     = reinterpret_cast<GetTagFn>(g.Get(GameFn::CCountryDataBase_GetTag));
    s->actionCtor = reinterpret_cast<ActionCtorFn>(g.Get(GameFn::CSupportIndependenceAction_Ctor));
    s->execute    = reinterpret_cast<ExecuteFn>(g.Get(GameFn::CSupportIndependenceAction_ExecuteDerived));
    s->refresh    = reinterpret_cast<RefreshFn>(g.Get(GameFn::CCountry_RefreshKnowledge));
    s->annex      = reinterpret_cast<AnnexFn>(g.Get(GameFn::CCountry_Annex));
    s->db         = g.As<void*>(GameVar::CCountryDataBase_pInstance);
    s->gameState  = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    s->countries  = size_t(g.Offset(GameField::CCountryDataBase_Countries));
    s->supporters = size_t(g.Offset(GameField::CCountry_IndependenceSupporters));
    s->provinces  = size_t(g.Offset(GameField::CCountry_NumOwnedProvinces));
    s->date       = size_t(g.Offset(GameField::CGameState_Date));
    g_s           = s;
    log::Info("autotest: scenario requested: {}", text);
}

void RunScenario() {
    Scenario& s = *g_s;
    std::vector<uint64_t> tag;
    for (const std::string& name : s.tags) {
        const uint64_t t = s.getTag(*s.db, name.c_str(), false);
        if (!Country(t))
            return log::Error("autotest: scenario: no country {}", name);
        tag.push_back(t);
    }
    void* subject  = Country(tag[0]);
    const int date = *reinterpret_cast<int*>(static_cast<uint8_t*>(*s.gameState) + s.date);
    for (size_t i = 3; i < tag.size(); ++i) {
        alignas(16) uint8_t action[0x80] = {};
        s.actionCtor(action, tag[i], tag[0], date);
        // ExecuteDerived creates the relation only for an accepted action: response (+0x30) 2.
        const int32_t accepted = 2;
        std::memcpy(action + 0x30, &accepted, 4);
        s.execute(action); // the relation it creates is owned by the game; the action itself needs no clean-up
    }
    s.refresh(subject, "eu4cp autotest scenario");
    log::Info("autotest: scenario: {} has {} independence supporter(s) listed; {} ({} provinces) annexes {} ({} "
              "provinces)",
              s.tags[0],
              ListLength(subject),
              s.tags[2],
              Provinces(Country(tag[2])),
              s.tags[1],
              Provinces(Country(tag[1])));
    s.annex(Country(tag[2]), tag[1], false, false, false, false, true, false);
    log::Info("autotest: scenario: annexation done, no crash; {} now has {} provinces, {} has {}; {} lists {} "
              "supporter(s)",
              s.tags[1],
              Provinces(Country(tag[1])),
              s.tags[2],
              Provinces(Country(tag[2])),
              s.tags[0],
              ListLength(subject));
}

} // namespace eu4cp::autotest
