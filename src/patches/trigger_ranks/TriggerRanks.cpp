// trigger_ranks - idea from EU4Perf's startup_triggers by neonbones52 (https://github.com/neonbones52/eu4patch,
// src/patches/StartupTriggers.cpp, GPL-3.0); the Linux analysis below found the game's lookup narrower than that
// patch assumes, so this is a different, smaller implementation. Self-tested against the game's own lookup.
//
// The game: CEU4Application::InitGame calls CTriggerDataBase::OptimizeTriggers once. Under the trigger database's
// mutex it first asks CTriggerOptimizer::GetProfileGuidedRank for every trigger of its two lists. Each call builds an
// STriggerNode copy of the trigger's whole subtree (an operator new per node, children in an unordered_set of
// unique_ptr<STriggerNode>), looks it up in the optimizer's _Profile (unordered_map<STriggerNode, uint64>, read from
// the trigger optimisation profile) and returns the rank found, or 0.
//
// What that lookup can find (Linux build, libstdc++): STriggerNode equality is "same token, and the children sets
// equal". The sets are compared by std::unordered_set's operator==, which looks each element of one up in the other
// (by the tree hash and comparator) and then compares the two *elements* with the element type's ==: unique_ptr ==,
// i.e. the same object (std::__detail::_Equality: `cmp 0x8(%rax),0(%rbp)`). A trigger's freshly built tree never
// shares a child object with a profile key, so two trees are equal only when both have no children. The game's rank
// is therefore: 0 for a trigger with children; for a trigger without, the rank of the profile key with the same token
// and no children, else 0. (So the profile only ever ranks leaf triggers - a quirk of the game, kept as it is: the
// ranks decide the order CTrigger::Optimize puts children in, and that must not change.)
//
// The patch returns exactly that without building trees: the childless profile keys are read once per profile into a
// token -> rank table (inside OptimizeTriggers only, on its thread; freed when it returns).
//
// Windows (MSVC) is different: there STriggerNode's == compares the children sets deeply (0x140b9b1b0: same token,
// as many children, each child of one found by the same == among the other's), so trees with children are found too.
// There the patch numbers each distinct tree, as EU4Perf does: the number of (token, its children's numbers, sorted
// and without repeats - the children set drops == duplicates). Two trees have the same number exactly when the game's
// == holds, and equal trees hash alike, so the game finds the entry with the trigger's number. The numbers of
// CTriggers are kept by address for one InitGame (OptimizeTriggers is inlined there): triggers are not changed or
// freed between its rank calls.
//
// Self-test (EU4CP_SELFTEST=triggers): before main(), builds random trigger trees (repeated tokens and subtrees,
// repeated and reordered children), fills a real CTriggerOptimizer's _Profile through the game's own insert
// with a third of them, and compares the game's GetProfileGuidedRank with this patch's for every tree.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::trigger_ranks {
namespace {

using RankFn     = uint64_t (*)(const void* optimizer, const void* trigger);
using OptimizeFn = void (*)(void* database);

RankFn g_rank         = nullptr; // the game's GetProfileGuidedRank (trampoline once hooked)
OptimizeFn g_optimize = nullptr;

struct Offsets {
    int32_t trChildren, trCount, trToken;
    int32_t ndToken, ndChildHead, setChild;
    int32_t optHead, optCount, pnKey, pnRank;
} O{};

template<class T>
T At(const void* p, int32_t off) {
    return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(p) + off);
}

// The game's STriggerNode == compares children deeply (MSVC) or only by object (libstdc++): see the header.
#ifdef _WIN32
constexpr bool kDeepEquality = true;
#else
constexpr bool kDeepEquality = false;
#endif

// Calls f on each node of a list whose head field is at p (see GameFields.inc: the two libraries' lists).
template<class F>
void ForEachListNode(const void* p, F f) {
    if constexpr (kDeepEquality) {
        const void* sentinel = At<const void*>(p, 0);
        for (const void* ln = At<const void*>(sentinel, 0); ln != sentinel; ln = At<const void*>(ln, 0))
            f(ln);
    }
    else {
        for (const void* ln = At<const void*>(p, 0); ln; ln = At<const void*>(ln, 0))
            f(ln);
    }
}

struct IdsHash {
    size_t operator()(const std::vector<int32_t>& v) const {
        uint64_t h = 0xcbf29ce484222325ull;
        for (const int32_t x : v)
            h = (h ^ uint32_t(x)) * 0x100000001b3ull;
        return size_t(h);
    }
};

// One OptimizeTriggers (or InitGame) call's tables.
struct Session {
    std::unordered_map<int32_t, uint64_t> leafRank;                     // libstdc++: token -> rank of the keys without children
    std::unordered_map<int32_t, uint64_t> rankByNumber;                 // MSVC: tree number -> rank
    std::unordered_map<std::vector<int32_t>, int32_t, IdsHash> numbers; // (token, children's numbers) -> number
    std::unordered_map<const void*, int32_t> triggerNumber;
    const void* profileOf = nullptr;
    uint64_t profileSize  = 0;

    int32_t Intern(int32_t token, std::vector<int32_t>& kids) { // kids sorted
        kids.insert(kids.begin(), token);
        return numbers.emplace(std::move(kids), int32_t(numbers.size())).first->second;
    }

    int32_t TriggerNumber(const void* trigger) {
        if (const auto it = triggerNumber.find(trigger); it != triggerNumber.end())
            return it->second;
        const int32_t n           = At<int32_t>(trigger, O.trCount);
        const void* const* childs = At<const void* const*>(trigger, O.trChildren);
        std::vector<int32_t> kids;
        kids.reserve(size_t(std::max(n, 0)));
        for (int32_t i = 0; i < n; ++i)
            kids.push_back(TriggerNumber(childs[i]));
        std::ranges::sort(kids);
        const auto repeats = std::ranges::unique(kids); // the set keeps one of == children
        kids.erase(repeats.begin(), repeats.end());
        const int32_t number = Intern(At<int32_t>(trigger, O.trToken), kids);
        triggerNumber.emplace(trigger, number);
        return number;
    }

    // -1: no trigger's tree can be == to it (a child repeated, which no children set holds).
    int32_t KeyNumber(const void* node) {
        std::vector<int32_t> kids;
        bool never = false;
        ForEachListNode(static_cast<const uint8_t*>(node) + O.ndChildHead, [&](const void* ln) {
            const int32_t k = KeyNumber(At<const void*>(ln, O.setChild));
            never |= k < 0;
            kids.push_back(k);
        });
        std::ranges::sort(kids);
        if (never || std::ranges::adjacent_find(kids) != kids.end())
            return -1;
        return Intern(At<int32_t>(node, O.ndToken), kids);
    }

    void LoadProfile(const void* optimizer) {
        leafRank.clear();
        rankByNumber.clear();
        ForEachListNode(static_cast<const uint8_t*>(optimizer) + O.optHead, [&](const void* ln) {
            const uint8_t* key  = static_cast<const uint8_t*>(ln) + O.pnKey;
            const uint64_t rank = At<uint64_t>(ln, O.pnRank);
            if constexpr (kDeepEquality) {
                if (const int32_t number = KeyNumber(key); number >= 0)
                    rankByNumber.emplace(number, rank);
            }
            else if (At<const void*>(key, O.ndChildHead) == nullptr) // a key with children can never be found
                leafRank.emplace(At<int32_t>(key, O.ndToken), rank);
        });
        profileOf   = optimizer;
        profileSize = At<uint64_t>(optimizer, O.optCount);
    }

    uint64_t Rank(const void* optimizer, const void* trigger) {
        if (!kDeepEquality && At<int32_t>(trigger, O.trCount) != 0)
            return 0; // its tree has children: never equal to a profile key
        if (optimizer != profileOf || At<uint64_t>(optimizer, O.optCount) != profileSize)
            LoadProfile(optimizer);
        if constexpr (kDeepEquality) {
            const auto it = rankByNumber.find(TriggerNumber(trigger));
            return it == rankByNumber.end() ? 0 : it->second;
        }
        const auto it = leafRank.find(At<int32_t>(trigger, O.trToken));
        return it == leafRank.end() ? 0 : it->second;
    }
};

// The session of the thread inside OptimizeTriggers (only that thread's rank calls use it).
#if defined(__GNUC__) && !defined(_WIN32)
thread_local Session* t_session __attribute__((tls_model("initial-exec"))) = nullptr;
#else
thread_local Session* t_session = nullptr;
#endif

uint64_t g_calls = 0, g_ranked = 0, g_profileEntries = 0;
bool g_verify           = false; // [trigger_ranks] verify = 1: the game's own lookup too, compared
uint64_t g_differ       = 0;
double g_optimizeMs     = 0;
const char* g_scopeName = "CTriggerDataBase::OptimizeTriggers"; // the call the session lives for

uint64_t RankDetour(const void* optimizer, const void* trigger) {
    Session* s = t_session;
    if (!s || !optimizer || !trigger)
        return g_rank(optimizer, trigger);
    ++g_calls;
    const uint64_t r = s->Rank(optimizer, trigger);
    if (r)
        ++g_ranked;
    if (g_verify) {
        const uint64_t game = g_rank(optimizer, trigger);
        if (game != r && g_differ++ < 5)
            log::Error("trigger_ranks: verify: trigger {}: game rank {}, ours {}", trigger, game, r);
        return game;
    }
    return r;
}

void OptimizeDetour(void* database) {
    struct Scope { // also when the game's function throws
        std::unique_ptr<Session> session         = std::make_unique<Session>();
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        Scope() { t_session = session.get(); }
        ~Scope() {
            t_session        = nullptr;
            g_profileEntries = session->profileSize;
            g_optimizeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
    } scope;
    g_optimize(database);
}

// ---------------------------------------------------------------------------------------------------------------
// Self-test: random trees, a real CTriggerOptimizer, the game's own lookup.

struct FakeTrigger {
    std::unique_ptr<uint8_t[]> mem;
    std::vector<const void*> kids;
};

bool RunSelfTest(const GameBinding& g) {
    using CtorFn                           = void (*)(void*);
    using NodeFn                           = void (*)(void* node, const void* trigger);
    using SetDtorFn                        = void (*)(void* set);
    using SubscriptFn                      = uint64_t* (*)(void* map, void* node);
    using TryEmplaceFn                     = void** (*)(void* map, void* out, const void* node); // out: pair<iterator, bool>
    using NewFn                            = void* (*)(size_t);
    const auto optCtor                     = reinterpret_cast<CtorFn>(g.Get(GameFn::CTriggerOptimizer_Construct));
    const auto nodeCtor                    = reinterpret_cast<NodeFn>(g.Get(GameFn::STriggerNode_FromTrigger));
    const auto setDtor                     = reinterpret_cast<SetDtorFn>(g.Get(GameFn::STriggerNode_ChildSetDestruct));
    const auto subscript                   = reinterpret_cast<SubscriptFn>(g.Get(GameFn::TriggerProfile_Subscript));
    [[maybe_unused]] const auto tryEmplace = reinterpret_cast<TryEmplaceFn>(g.Get(GameFn::TriggerProfile_TryEmplace));
    [[maybe_unused]] const auto gameNew    = reinterpret_cast<NewFn>(g.Get(GameFn::Game_OperatorNewArray));
    const int32_t optSize                  = g.Offset(GameField::TriggerOptimizer_Size),
                  optProfile               = g.Offset(GameField::TriggerOptimizer_Profile);
    const int32_t nodeSize = g.Offset(GameField::STriggerNode_Size), nodeSet = g.Offset(GameField::STriggerNode_ChildSet);
    const bool canFill = kDeepEquality ? tryEmplace && gameNew : optCtor && subscript;
    if (!canFill || !nodeCtor || !setDtor || optSize <= 0 || optProfile < 0 || nodeSize <= 0 || nodeSet < 0)
        return log::Error("trigger_ranks self-test: a game function or field is missing"), false;
    const int32_t triggerSize = std::max({O.trChildren + 8, O.trCount + 4, O.trToken + 4, 0x60});

    std::mt19937_64 rng(0x7219); // NOLINT(bugprone-random-generator-seed): a fixed seed keeps the self-test reproducible
    auto pick = [&](uint64_t n) {
        return rng() % n;
    };
    std::vector<FakeTrigger> pool;
    pool.reserve(6000);
    auto make = [&](int32_t token, std::vector<const void*> kids) -> const void* {
        FakeTrigger t;
        t.mem = std::make_unique<uint8_t[]>(size_t(triggerSize));
        std::memset(t.mem.get(), 0, size_t(triggerSize));
        t.kids           = std::move(kids);
        uint8_t* m       = t.mem.get();
        const void* data = t.kids.empty() ? nullptr : t.kids.data();
        const int32_t n  = int32_t(t.kids.size());
        std::memcpy(m + O.trChildren, &data, sizeof data);
        std::memcpy(m + O.trCount, &n, sizeof n);
        std::memcpy(m + O.trToken, &token, sizeof token);
        pool.push_back(std::move(t));
        return pool.back().mem.get();
    };
    // Few tokens, so equal subtrees are common; repeated children; reordered copies of earlier trees.
    std::vector<const void*> all;
    all.reserve(40 + 4000);
    for (int i = 0; i < 40; ++i)
        all.push_back(make(int32_t(pick(6)), {}));
    for (int i = 0; i < 4000; ++i) {
        const uint64_t kind = pick(10);
        if (kind < 2) { // a reordered copy of an earlier tree, one child possibly repeated
            const auto* src = &pool[pick(pool.size())];
            if (src->kids.empty())
                continue;
            std::vector<const void*> kids = src->kids;
            std::shuffle(kids.begin(), kids.end(), rng);
            if (pick(2))
                kids.push_back(kids[pick(kids.size())]);
            int32_t token;
            std::memcpy(&token, src->mem.get() + O.trToken, 4);
            all.push_back(make(token, std::move(kids)));
        }
        else {
            std::vector<const void*> kids(pick(5));
            for (auto& k : kids)
                k = all[pick(all.size())];
            if (!kids.empty() && pick(4) == 0)
                kids.push_back(kids[0]); // the same child twice
            all.push_back(make(int32_t(pick(6)), std::move(kids)));
        }
    }

    // A real optimizer; a third of the trees in its profile, through the game's own operator[].
    auto optMem      = std::make_unique<uint64_t[]>(size_t(optSize + 7) / 8); // leaked state inside is freed with it
    void* opt        = optMem.get();
    uint8_t* profile = static_cast<uint8_t*>(opt) + optProfile;
    if constexpr (kDeepEquality) {
        // The constructor is inlined in CTriggerOptimizer::GetInstance: an empty _Profile as it builds one, with the
        // game's operator new (the inserts grow it with that): max load 1.0, a self-linked sentinel node (0x60, a
        // profile node's size), 16 bucket slots pointing at it, mask 7, 8 buckets.
        const float maxLoad = 1.0f;
        std::memcpy(profile, &maxLoad, sizeof maxLoad);
        void** sentinel = static_cast<void**>(gameNew(0x60));
        sentinel[0] = sentinel[1] = sentinel;
        void** buckets            = static_cast<void**>(gameNew(16 * sizeof(void*)));
        std::fill(buckets, buckets + 16, static_cast<void*>(sentinel));
        void* const fields[] = {sentinel,
                                nullptr,
                                buckets,
                                buckets + 16,
                                buckets + 16,
                                reinterpret_cast<void*>(uintptr_t(7)),
                                reinterpret_cast<void*>(uintptr_t(8))};
        std::memcpy(profile + 8, fields, sizeof fields);
    }
    else
        optCtor(opt);
    auto node = std::make_unique<uint64_t[]>(size_t(nodeSize + 7) / 8);
    for (size_t i = 0; i < all.size(); i += 3) {
        nodeCtor(node.get(), all[i]);
        const uint64_t rank = 1 + rng() % 1000000000;
        if constexpr (kDeepEquality) {
            void* out[2] = {};
            tryEmplace(profile, out, node.get()); // copies the key
            std::memcpy(static_cast<uint8_t*>(out[0]) + O.pnRank, &rank, sizeof rank);
        }
        else
            *subscript(profile, node.get()) = rank;
        setDtor(reinterpret_cast<uint8_t*>(node.get()) + nodeSet); // the node's set, as ReadProfile does
    }

    using Clock = std::chrono::steady_clock;
    std::vector<uint64_t> game(all.size()), mine(all.size());
    auto t0 = Clock::now();
    for (size_t i = 0; i < all.size(); ++i)
        game[i] = g_rank(opt, all[i]);
    auto t1 = Clock::now();
    {
        Session s;
        for (size_t i = 0; i < all.size(); ++i)
            mine[i] = s.Rank(opt, all[i]);
    }
    auto t2       = Clock::now();
    size_t differ = 0, ranked = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (game[i])
            ++ranked;
        if (game[i] != mine[i] && differ++ < 5)
            log::Error("trigger_ranks self-test: tree {}: game rank {}, ours {}", i, game[i], mine[i]);
    }
    const uint64_t profileSize = At<uint64_t>(opt, O.optCount);
    if (differ || ranked == 0 || ranked == all.size()) {
        log::Error("trigger_ranks self-test: FAILED ({} of {} ranks differ, {} ranked); patch not installed",
                   differ,
                   all.size(),
                   ranked);
        return false;
    }
    log::Info("trigger_ranks self-test: {} trees, profile of {} entries: all ranks identical to the game's ({} found "
              "in the profile); game {:.1f} ms, patch {:.1f} ms",
              all.size(),
              profileSize,
              ranked,
              std::chrono::duration<double, std::milli>(t1 - t0).count(),
              std::chrono::duration<double, std::milli>(t2 - t1).count());
    return true; // the optimizer's profile nodes are not freed: no destructor is bound, and it is a few hundred KB
}

bool SelfTestRequested() {
    const char* env = std::getenv("EU4CP_SELFTEST");
    return env && std::string_view(env).find("triggers") != std::string_view::npos;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("trigger_ranks",
                   "verify",
                   "0",
                   "1 = also run the game's own lookup for every trigger and compare in eu4cp.log (slower; for testing)");
}

void Report() {
    log::Info("trigger_ranks: {} ranks looked up, {} found in the profile ({} entries); {} took {:.0f} ms",
              g_calls,
              g_ranked,
              g_profileEntries,
              g_scopeName,
              g_optimizeMs);
    if (g_verify)
        log::Info("trigger_ranks: verify: {} of {} ranks differ from the game's", g_differ, g_calls);
}

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    O             = {g.Offset(GameField::CTrigger_Children),
                     g.Offset(GameField::CTrigger_ChildCount),
                     g.Offset(GameField::CTrigger_Token),
                     g.Offset(GameField::STriggerNode_Token),
                     g.Offset(GameField::STriggerNode_ChildListHead),
                     g.Offset(GameField::TriggerSetNode_Child),
                     g.Offset(GameField::TriggerOptimizer_ProfileListHead),
                     g.Offset(GameField::TriggerOptimizer_ProfileCount),
                     g.Offset(GameField::TriggerProfileNode_Key),
                     g.Offset(GameField::TriggerProfileNode_Rank)};
    g_rank        = reinterpret_cast<RankFn>(g.Get(GameFn::CTriggerOptimizer_GetProfileGuidedRank));
    // The session lives for the call the rank calls are made in: OptimizeTriggers, or InitGame where it is inlined.
    g_optimize = reinterpret_cast<OptimizeFn>(g.Get(GameFn::CTriggerDataBase_OptimizeTriggers));
    if (!g_optimize) {
        g_scopeName = "CEU4Application::InitGame";
        g_optimize  = reinterpret_cast<OptimizeFn>(g.Get(GameFn::CEU4Application_InitGame));
    }
    if (!g_optimize)
        return log::Error("trigger_ranks: neither OptimizeTriggers nor InitGame is bound"), false;

    g_verify = ctx.config.GetBool("trigger_ranks", "verify");
    if (SelfTestRequested() && !RunSelfTest(g))
        return false; // before the hooks: g_rank is the game's own

    ctx.hooks.Add(reinterpret_cast<void*>(g_rank), &RankDetour, &g_rank, "CTriggerOptimizer::GetProfileGuidedRank");
    ctx.hooks.Add(reinterpret_cast<void*>(g_optimize), &OptimizeDetour, &g_optimize, g_scopeName);
    return ctx.hooks.Ok();
}

} // namespace eu4cp::trigger_ranks
