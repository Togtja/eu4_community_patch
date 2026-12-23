// fix_reset_leaks: frees what the game's world reset (exit to menu, a save's load) loses of the old campaign.
//
// Vanilla 1.37.5 restarts the process at an exit to the menu, so there these never add up; with menu_no_restart, or
// when a save is loaded from inside a campaign, each reset loses them. Measured with heaptrack on a 1720 save
// (one exit to the menu against four): about 10.8 MB per exit. Hamweard found and fixed the same leaks on Windows;
// this is the Linux port, fixed one at a time, each checked with heaptrack and tools/test/menu_roundtrip.sh.
//
// Idea group tables. CCountry::BuildIdeaGroupCache gives each country a bool[] (operator new[], one per idea group)
// at +0x1080; every other use reads or writes it in place and the country's destructor never frees it (0.73 MB per
// exit). The patch frees it at the start of ~CCountry (D1 and D2 are one function), with delete[] as it was made.
//
// Estates' running influence and loyalty changes. Each estate (CCountry +0x2198: std::vector<CEstate>, 0xc8 each)
// keeps them as CEstateValue objects in two std::vector<CEstateValue*> (+0x58 and +0x70) and deletes one when it runs
// out (UpdateInfluenceAndLoyaltyLevels), but ~CEstate frees only the vectors (0.20 MB per exit). CEstate's copy
// constructor copies the pointers (std::vector<CEstate> growth, the estates view's pie chart), so ~CEstate cannot
// delete them; the country's own estates are the owners, and a country is never copied and destroyed only by
// ~CCountryDataBase; CCountry::Clear (each country at the reset and at a save's load, and a country that dies)
// empties the estates first. So the patch deletes them (CEstateValue's deleting destructor) at the start of
// CCountry::Clear and of ~CCountry, and empties the lists.
//
// Battles of a war's history. Each battle in a war's history (a save's wars and previous wars, history/wars) is a
// CBattleResultChange entry holding a CBattleResult (operator new(0x138)) at +0x38. The entry's deleting destructor
// (~CHistoryEntry, then delete) never deletes it, and the war's own list of battles frees only the list: 1.78 MB per
// exit from the 1720 save. The patch deletes the battle with its entry (its own deleting destructor), but only while
// the reset destroys the old world: CCurrentGameState::RecreateInstance (the game state, its wars and previous wars)
// and CHistoryDataBase::DestroyDatabase (the history read from the files). Elsewhere a living war could still read
// the battle through its list, so there the stock destructor runs alone. A battle freed once in a window is never
// freed again (in case two entries ever share one).
//
// Rulers, heirs and consorts of a save's country history. A monarch/heir/queen entry (CMonarchChange, CHeirChange,
// CQueenChange) holds the character it read (new CMonarch, CHeir, CForeignHeir or CQueen) at +0x38; the entry's
// deleting destructor does not delete it, and the countries delete none of theirs. The reset's own character list
// holds only characters from history/ and from play, so every exit lost the save's ones (2.96 MB per exit from the
// 1720 save). The patch notes each such character as its entry goes in the reset's windows, drops any that is
// destroyed by anyone (all four types end in ~CMonarch), and right after CHistoryDataBase::DestroyDatabase - the
// countries are gone (RecreateInstance ran before it) and DeleteReferenceObjects has not yet replaced the tables of
// object IDs - deletes those left through their own deleting destructor. Only the four plain types, by vtable.
//
// Leaders, mostly mercenary captains (0.71 MB per exit from the 1720 save). Nothing deletes a leader at the reset: a
// country frees only its list, a unit lets go of its leader, a mercenary company keeps its own (+0x40) and its
// destructor frees nothing, and CEU4Application::DeleteReferenceObjects then takes every leader (object type 0x31) out
// of the ID tables with CReferenceObject::Destroy, without deleting it. A history entry's leader change deletes its
// leader, by ID, as the history goes. So right after CHistoryDataBase::DestroyDatabase (with the characters), with the
// world gone and the old tables still in place, the patch lists type 0x31 with the game's CReferenceObject::GetAllOfType
// and deletes each plain CLeader (exact vtable; the null leader and anything else are left) through its own deleting
// destructor, after clearing the two links that destructor would follow into the gone world: its unit (+0x50) and the
// valid flag of its country tag (+0x6f), so it only frees its strings and its ID. Same idea as Hamweard's.
//
// Rebel factions (CRebelFaction, type 0x32; 0.52 MB per exit, about 1,300). The old game state's clear destroys
// their IDs (type set to 0xFFFE, the registered byte +0x14 left set) and deletes none. Their destructor reaches into
// the world: it deletes the units of its unit list, takes each leader of its leader list from its country and deletes
// it, gives its occupied provinces back, recalculates revolts, and (unless its being-deleted flag is set) leaves its
// home country and supporter. So the patch notes type 0x32 (exact vtable) as RecreateInstance starts, drops any one
// destroyed by anyone, and after DestroyDatabase, for each whose ID the game destroyed: frees the nodes of its three
// lists (units +0xe0, leaders +0x148, revolt provinces +0x160; the leaders themselves go with the leaders above),
// empties its occupied provinces (+0x110: end = begin), sets being-deleted (+0x180), clears the registered byte so
// ~CReferenceObject does not index the ID tables with 0xFFFE, and deletes it. Same idea as Hamweard's.
//
// The AI's army agents (CAIArmy, 0xbe0 bytes; 1.21 MB per exit, about 400). A king (CAIKing) holds them only in its
// army agent list (+0xc48) and, once cancelled, its kill list (+0xac0); ~CAIKing frees both lists' nodes and never
// the agents. Kings die in the old game state's teardown (inside RecreateInstance), after the units are deleted (a
// unit's deletion detaches it from its agent). So there, as a king is deleted, the patch copies those agents, lets the
// king die, and deletes each one through its own destructor - only an agent whose vtable is exactly CAIArmy's, whose
// owner (+0x28) is that king, and that is not one of the king's child agents (+0x30), which the agent base destructor
// deletes itself. Same idea as Hamweard's.
//
// Texture transparency masks (0.97 MB per exit, from the in-game views that load their sprites again). For some
// textures CTextureHandler::LoadTexture fills a per-slot click mask, a std::vector<bool> in a CPdxArray (handler +0x68:
// data +0x70, size +0x7c, 40 bytes each), but CTextureHandler::UnloadTexture only frees the texture and puts the slot
// on its free list; the mask stays until a later load into that slot resizes it. So after UnloadTexture the patch
// frees that slot's mask and leaves it empty; GetTransparentAt bounds-checks it (an empty mask reads as not
// transparent, for a slot that holds no texture). This also happens in normal play, whenever a texture is unloaded.
//
// Trade node definitions (common/tradenodes, about 0.09 MB per exit). CEU4Application::LoadDatabasesAfterReset runs
// CTradeNodeDatabase::InitializeInstance, which gives a new, empty database to the global unique_ptr; that frees the
// old database's arrays but none of its definitions (the game's Clear then runs over the new one). So the patch notes
// the old database's definitions there, and deletes them as CTradeNodeDatabase::Clear would (each whose IsValid, vtable
// +0x48, says so) once CEU3GraphicalMap::ReSetupPorts has run, after ResetGame cleared the map's trade routes and set
// up the new world - or at the next such initialisation, if that did not run. Same idea as Hamweard's.
//
// Centre-of-trade modifiers (0.06 MB per exit). UpdateCenterOfTradeGlobalModifier makes a new CGraphicalModifier for
// each centre of trade and adds it with CCountry::AddTemporaryModifier; CCountry::DeleteTemporaryModifier later deletes
// the CTimedModifier holding it but never the modifier, at each recalculation and with the world. A view or tooltip
// may still point at one between frames, so they are not deleted as their entry goes: the patch notes each one that
// call site adds (by return address), with the number of the world it was made in (raised after each
// RecreateInstance), and after DestroyDatabase deletes those of the worlds before. Same idea as Hamweard's.
//
// Text box pan gestures (about 0.7 MB per exit, and in normal play whenever a text box goes). Each CInstantTextBox makes
// a CPanGestureRecognizer (+0x200) and observes it; it is on the box's gesture list (CGuiObject +0x90), which
// ~CGuiObject deletes, only while the box's scrollbar is shown (UpdatePanGestureEnabled), and ~CInstantTextBox never
// deletes it. So before the box's destructor, a gesture off that list, tracking no finger and with the box as its only
// observer is deleted the way ~CGuiObject deletes listed ones (its deleting destructor). Anything else is left as the
// game leaves it. Same idea as Hamweard's.
//
// Windows (MSVC): deleting destructors are slot 0 with a flags argument (1: free), and the linker merges identical
// ones, so the war history entries' (24 classes) and the country history entries' (14, the heir's and the consort's
// among them) are shared: there the detours first check the entry's own vtable. Objects point at the vftable itself.
// CCurrentGameState::RecreateInstance and CEU3GraphicalMap::ReSetupPorts are inlined into CEU4Application::ResetGame:
// the reset's window is the old game state's deletion there (its return address), and the old trade node definitions
// are deleted at the next initialisation instead (they live one reset longer). What the game allocated is freed on its
// heap (game::Deallocate; MSVC's vectors with their large-block alignment).
//
// Memory only: the game computes exactly what it did.

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <new>
#include <unordered_set>
#include <vector>

#include "core/Log.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"

namespace eu4cp::fix_reset_leaks {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

// A deleting destructor, as each ABI calls it: Itanium slot 1 (this); MSVC slot 0, the scalar deleting destructor
// (this, flags 1).
#ifdef _WIN32
using DeletingFn                 = void* (*)(void* object, unsigned flags);
constexpr size_t kVtablePoint    = 0;    // objects point at the vftable
constexpr size_t kIsValidSlot    = 0x40; // CTradeNodeDefinition::IsValid
constexpr size_t kMaskBytes      = 32;   // std::vector<bool>: a std::vector<unsigned> (first, last, end), its size
constexpr size_t kMaskStorageEnd = 0x10;
void CallDelete(DeletingFn fn, void* object) {
    fn(object, 1);
}
void DeleteObject(void* object) {
    (*static_cast<DeletingFn* const*>(object))[0](object, 1);
}
#else
using DeletingFn                 = void (*)(void* object);
constexpr size_t kVtablePoint    = 0x10; // past the offset to top and the type info
constexpr size_t kIsValidSlot    = 0x48;
constexpr size_t kMaskBytes      = 40; // std::vector<bool>: start {word*, offset}, finish {word*, offset}, end of storage
constexpr size_t kMaskStorageEnd = 0x20;
void CallDelete(DeletingFn fn, void* object) {
    fn(object);
}
void DeleteObject(void* object) {
    (*static_cast<DeletingFn* const*>(object))[1](object);
}
#endif

// Frees a vector's storage the game allocated: [first, end of storage).
void FreeStorage(void* first, void* endOfStorage) {
    if (!first)
        return;
#ifdef _WIN32
    size_t bytes = size_t(static_cast<char*>(endOfStorage) - static_cast<char*>(first));
    void* block  = first;
    if (bytes >= 0x1000) { // MSVC's _Allocate_manually_vector_aligned: the block's start just before the data
        block = static_cast<void**>(first)[-1];
        bytes += 0x27;
    }
    game::Deallocate(block, bytes);
#else
    (void)endOfStorage;
    game::Deallocate(first, 0);
#endif
}

const void* VtablePoint(const void* symbol) {
    return symbol ? static_cast<const char*>(symbol) + kVtablePoint : nullptr;
}

using DestructorFn               = void (*)(void* object);
DestructorFn g_countryDestructor = nullptr;
int32_t g_ideaTableOffset        = 0;
std::atomic<uint64_t> g_ideaTables{0};
int32_t g_estatesOffset = 0, g_estateSize = 0, g_estateValueLists[2] = {};
DeletingFn g_estateValueDelete = nullptr;
std::atomic<uint64_t> g_estateValues{0};

void DeleteEstateValues(const char* country) {
    char* begin = *reinterpret_cast<char* const*>(country + g_estatesOffset);
    char* end   = *reinterpret_cast<char* const*>(country + g_estatesOffset + 8);
    uint64_t n  = 0;
    for (char* estate = begin; estate && estate < end; estate += g_estateSize) {
        for (int32_t list : g_estateValueLists) {
            void**& first = *reinterpret_cast<void***>(estate + list);
            void**& last  = *reinterpret_cast<void***>(estate + list + 8);
            for (void** p = first; p && p != last; ++p)
                if (*p) {
                    CallDelete(g_estateValueDelete, *p);
                    ++n;
                }
            last = first;
        }
    }
    if (n)
        g_estateValues.fetch_add(n, std::memory_order_relaxed);
}

// The reset's windows (main thread only).
int g_resetDepth     = 0;
bool g_gameStateGone = false; // RecreateInstance ran in this reset
std::unordered_set<void*> g_freedInWindow;

using VoidFn                       = void (*)();
VoidFn g_recreateGameState         = nullptr;
using DestroyDatabaseFn            = void (*)(void* database);
DestroyDatabaseFn g_destroyHistory = nullptr;

struct ResetWindow {
    ResetWindow() { ++g_resetDepth; }
    ~ResetWindow() {
        if (--g_resetDepth == 0)
            g_freedInWindow.clear();
    }
};

// AI army agents.
DeletingFn g_kingDelete    = nullptr;
const void* g_aiArmyVtable = nullptr;
int32_t g_kingArmyAgents = 0, g_kingKillList = 0, g_agentOwner = 0, g_agentChildren = 0;
bool g_inRecreate      = false;
uint64_t g_agentsFreed = 0, g_agentsKept = 0;

template<class F>
void ForEachInList(const char* list, F&& f) { // CList: head at +0; a node's element at +0, next at +0x10
    for (char* node = *reinterpret_cast<char* const*>(list); node; node = *reinterpret_cast<char**>(node + 0x10))
        f(*reinterpret_cast<void**>(node));
}

void DeleteKing(void* kingObject);
#ifdef _WIN32
void* KingDeleteDetour(void* kingObject, unsigned flags) {
    if (!g_inRecreate || !(flags & 1))
        return g_kingDelete(kingObject, flags);
    DeleteKing(kingObject);
    return kingObject;
}
#else
void KingDeleteDetour(void* kingObject) {
    if (!g_inRecreate)
        return g_kingDelete(kingObject);
    DeleteKing(kingObject);
}
#endif

void DeleteKing(void* kingObject) {
    auto* king = static_cast<char*>(kingObject);
    std::unordered_set<void*> children, seen;
    ForEachInList(king + g_agentChildren, [&](void* a) { children.insert(a); });
    std::vector<void*> agents;
    auto take = [&](void* agent) {
        if (!agent || !seen.insert(agent).second)
            return;
        if (children.contains(agent) || *static_cast<const void* const*>(agent) != g_aiArmyVtable ||
            *reinterpret_cast<void**>(static_cast<char*>(agent) + g_agentOwner) != kingObject) {
            ++g_agentsKept;
            return;
        }
        agents.push_back(agent);
    };
    ForEachInList(king + g_kingArmyAgents, take);
    ForEachInList(king + g_kingKillList, take);
    CallDelete(g_kingDelete, kingObject);
    for (void* agent : agents)
        DeleteObject(agent);
    g_agentsFreed += agents.size();
}

// Texture masks.
using UnloadTextureFn           = void (*)(void* handler, int slot, void* iterator);
UnloadTextureFn g_unloadTexture = nullptr;
int32_t g_maskData = 0, g_maskSize = 0;
std::atomic<uint64_t> g_masksFreed{0};

void UnloadTextureDetour(void* handler, int slot, void* iterator) {
    g_unloadTexture(handler, slot, iterator);
    if (!On())
        return;
    auto* h = static_cast<char*>(handler);
    if (slot < 0 || slot >= *reinterpret_cast<int32_t*>(h + g_maskSize))
        return;
    char* mask   = *reinterpret_cast<char**>(h + g_maskData) + static_cast<size_t>(slot) * kMaskBytes;
    void*& words = *reinterpret_cast<void**>(mask);
    if (!words)
        return;
    FreeStorage(words, *reinterpret_cast<void**>(mask + kMaskStorageEnd));
    std::memset(mask, 0, kMaskBytes);
    g_masksFreed.fetch_add(1, std::memory_order_relaxed);
}

// Trade node definitions.
using SelfFn            = void (*)(void* self);
using NoArgFn           = void (*)();
using AccessFn          = void* (*)();
SelfFn g_loadAfterReset = nullptr, g_reSetupPorts = nullptr;
NoArgFn g_initTradeNodes     = nullptr;
AccessFn g_tradeNodeDatabase = nullptr;
bool g_inLoadAfterReset      = false;
std::vector<void*> g_oldTradeNodes;
uint64_t g_tradeNodesFreed = 0;

void DeleteOldTradeNodes() {
    using IsValidFn = bool (*)(void*);
    for (void* definition : g_oldTradeNodes) {
        if (!definition)
            continue;
        auto* vtable = *static_cast<void* const* const*>(definition);
        if (!reinterpret_cast<IsValidFn>(vtable[kIsValidSlot / 8])(definition))
            continue;
        DeleteObject(definition);
        ++g_tradeNodesFreed;
    }
    g_oldTradeNodes.clear();
}

void InitTradeNodesDetour() {
    if (g_inLoadAfterReset && On()) {
        DeleteOldTradeNodes(); // from an earlier reset whose ReSetupPorts did not run
        if (auto* old = static_cast<void***>(g_tradeNodeDatabase()))
            g_oldTradeNodes.assign(old[0], old[1]);
    }
    g_initTradeNodes();
}

void LoadAfterResetDetour(void* application) {
    g_inLoadAfterReset = true;
    g_loadAfterReset(application);
    g_inLoadAfterReset = false;
}

void ReSetupPortsDetour(void* map) {
    g_reSetupPorts(map);
    DeleteOldTradeNodes();
}

// Centre-of-trade modifiers.
using AddTemporaryModifierFn =
    void* (*)(void* country, const void* modifier, int days, bool b1, bool b2, const void* disaster, bool b3, bool b4);
AddTemporaryModifierFn g_addTemporaryModifier = nullptr;
DeletingFn g_graphicalModifierDelete          = nullptr;
uintptr_t g_cotBegin = 0, g_cotEnd = 0; // UpdateCenterOfTradeGlobalModifier
std::mutex g_cotMutex;
std::vector<std::pair<void*, uint32_t>> g_cotModifiers; // modifier, world
uint32_t g_world    = 0;
uint64_t g_cotFreed = 0;

void* AddTemporaryModifierDetour(void* country,
                                 const void* modifier,
                                 int days,
                                 bool b1,
                                 bool b2,
                                 const void* disaster,
                                 bool b3,
                                 bool b4) {
    const auto caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    if (modifier && On() && caller >= g_cotBegin && caller < g_cotEnd) {
        std::scoped_lock lock(g_cotMutex);
        g_cotModifiers.emplace_back(const_cast<void*>(modifier), g_world);
    }
    return g_addTemporaryModifier(country, modifier, days, b1, b2, disaster, b3, b4);
}

void DeleteOldCotModifiers() {
    std::scoped_lock lock(g_cotMutex);
    std::vector<std::pair<void*, uint32_t>> keep;
    for (auto [modifier, world] : g_cotModifiers) {
        if (world == g_world) {
            keep.emplace_back(modifier, world);
            continue;
        }
        CallDelete(g_graphicalModifierDelete, modifier);
        ++g_cotFreed;
    }
    g_cotModifiers.swap(keep);
}

// Text box pan gestures.
DestructorFn g_textBoxDestructor = nullptr;
size_t g_boxGesture = 0, g_boxObserver = 0, g_objectGestures = 0, g_gestureFingers = 0, g_gestureObservers = 0;
std::atomic<uint64_t> g_gesturesFreed{0}, g_gesturesKept{0};

template<typename T>
T& At(void* object, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
}

void TextBoxDestructorDetour(void* box) {
    void* gesture = At<void*>(box, g_boxGesture);
    if (gesture && On()) {
        bool listed = false;
        struct Proxy {
            void* recognizer;
            uint64_t flags;
        };
        for (auto* p = At<Proxy*>(box, g_objectGestures); p < At<Proxy*>(box, g_objectGestures + 8); ++p)
            listed |= p->recognizer == gesture;
        const bool tracking = At<void*>(gesture, g_gestureFingers) != At<void*>(gesture, g_gestureFingers + 8);
        void** observers    = At<void**>(gesture, g_gestureObservers);
        void** observersEnd = At<void**>(gesture, g_gestureObservers + 8);
        const bool onlyBox  = observersEnd - observers == 1 && observers[0] == static_cast<char*>(box) + g_boxObserver;
        if (!listed && !tracking && onlyBox) {
            At<void*>(box, g_boxGesture) = nullptr;
            DeleteObject(gesture);
            g_gesturesFreed.fetch_add(1, std::memory_order_relaxed);
        }
        else if (!listed) {
            g_gesturesKept.fetch_add(1, std::memory_order_relaxed);
        }
    }
    g_textBoxDestructor(box);
}

void DeleteNotedCharacters();
void DeleteOldLeaders();
void DeleteOldFactions();

void NoteOldFactions();

template<class F>
void InRecreateWindow(F&& recreate) {
    const bool on = On();
    if (on) {
        NoteOldFactions();
        ResetWindow window;
        g_inRecreate = true;
        recreate();
        g_inRecreate = false;
    }
    else {
        recreate();
    }
    {
        std::scoped_lock lock(g_cotMutex);
        ++g_world;
    }
    g_gameStateGone = on;
}

void RecreateGameStateDetour() {
    InRecreateWindow([] { g_recreateGameState(); });
}

#ifdef _WIN32
// ResetGame's inlined RecreateInstance: delete the old game state (here), then CreateInstance.
DeletingFn g_gameStateDelete      = nullptr;
const void* g_gameStateDeleteSite = nullptr;
void* GameStateDeleteDetour(void* gameState, unsigned flags) {
    if (__builtin_return_address(0) != g_gameStateDeleteSite)
        return g_gameStateDelete(gameState, flags);
    void* result = nullptr;
    InRecreateWindow([&] { result = g_gameStateDelete(gameState, flags); });
    return result;
}
#endif

void DestroyHistoryDetour(void* database) {
    if (!On())
        return g_destroyHistory(database);
    {
        ResetWindow window;
        g_destroyHistory(database);
    }
    if (g_gameStateGone) {
        DeleteNotedCharacters();
        DeleteOldFactions();
        DeleteOldLeaders();
        DeleteOldCotModifiers();
    }
    g_gameStateGone = false;
}

// Characters of ruler, heir and consort entries.
DeletingFn g_monarchChangeDelete = nullptr, g_heirChangeDelete = nullptr, g_queenChangeDelete = nullptr;
// Windows: the entries' own vtables (their deleting destructors are shared with other history entries).
const void* g_entryVtables[3]     = {};      // monarch, heir, queen change
DestructorFn g_monarchDestructor  = nullptr; // CMonarch::~CMonarch (base object): every character type ends here
int32_t g_characterOffset         = 0;
const void* g_characterVtables[4] = {};
std::unordered_set<void*> g_characters; // noted, not yet destroyed
uint64_t g_charactersFreed = 0;

void NoteCharacter(void* entry) {
    if (g_resetDepth == 0)
        return;
    if (g_entryVtables[0]) { // only ruler, heir and consort entries hold a character there
        const void* vtable = *static_cast<const void* const*>(entry);
        if (vtable != g_entryVtables[0] && vtable != g_entryVtables[1] && vtable != g_entryVtables[2])
            return;
    }
    void* character = *reinterpret_cast<void**>(static_cast<char*>(entry) + g_characterOffset);
    if (!character)
        return;
    const void* vtable = *static_cast<const void* const*>(character);
    for (const void* v : g_characterVtables)
        if (v == vtable) {
            g_characters.insert(character);
            return;
        }
}

#ifdef _WIN32
void* MonarchChangeDeleteDetour(void* entry, unsigned flags) {
    NoteCharacter(entry);
    return g_monarchChangeDelete(entry, flags);
}
void* HeirChangeDeleteDetour(void* entry, unsigned flags) { // also the consort's (one function here)
    NoteCharacter(entry);
    return g_heirChangeDelete(entry, flags);
}
void* QueenChangeDeleteDetour(void* entry, unsigned flags) {
    NoteCharacter(entry);
    return g_queenChangeDelete(entry, flags);
}
#else
void MonarchChangeDeleteDetour(void* entry) {
    NoteCharacter(entry);
    g_monarchChangeDelete(entry);
}
void HeirChangeDeleteDetour(void* entry) {
    NoteCharacter(entry);
    g_heirChangeDelete(entry);
}
void QueenChangeDeleteDetour(void* entry) {
    NoteCharacter(entry);
    g_queenChangeDelete(entry);
}
#endif

void MonarchDestructorDetour(void* character) {
    if (!g_characters.empty())
        g_characters.erase(character);
    g_monarchDestructor(character);
}

const void* g_leaderVtable = nullptr;
int32_t g_leaderUnit = 0, g_leaderTagValid = 0;
using GetAllOfTypeFn          = void (*)(unsigned type, void* array);
GetAllOfTypeFn g_getAllOfType = nullptr;
uint64_t g_leadersFreed = 0, g_leadersOther = 0;

std::vector<void*> AllOfType(unsigned type) {
    struct Array { // CArray<CReferenceObject*>: begin, end, capacity
        void** begin    = nullptr;
        void** end      = nullptr;
        void** capacity = nullptr;
    } array;
    g_getAllOfType(type, &array);
    std::vector<void*> objects(array.begin, array.end);
    FreeStorage(array.begin, array.capacity);
    return objects;
}

// Rebel factions.
const void* g_factionVtable = nullptr;
int32_t g_factionLists[3] = {}, g_factionOccupied = 0, g_factionInDelete = 0, g_idType = 0, g_idRegistered = 0;
DestructorFn g_factionDestructor = nullptr;
std::unordered_set<void*> g_factions; // noted as RecreateInstance starts, not yet destroyed
uint64_t g_factionsFreed = 0, g_factionsKept = 0;

void FactionDestructorDetour(void* faction) {
    if (!g_factions.empty())
        g_factions.erase(faction);
    g_factionDestructor(faction);
}

void NoteOldFactions() {
    g_factions.clear();
    for (void* faction : AllOfType(0x32))
        if (*static_cast<const void* const*>(faction) == g_factionVtable)
            g_factions.insert(faction);
}

void DeleteOldFactions() {
    std::vector<void*> noted(g_factions.begin(), g_factions.end());
    for (void* object : noted) {
        if (!g_factions.contains(object))
            continue;
        auto* faction = static_cast<char*>(object);
        if (*reinterpret_cast<uint32_t*>(faction + g_idType) != 0xfffe) { // the game did not destroy its ID: keep it
            ++g_factionsKept;
            continue;
        }
        for (int32_t list : g_factionLists) { // CList: head, tail, count; a node's next at +0x10
            char* node = *reinterpret_cast<char**>(faction + list);
            while (node) {
                char* next = *reinterpret_cast<char**>(node + 0x10);
                game::Deallocate(node, 0x18); // a CList node: element, previous, next
                node = next;
            }
            std::memset(faction + list, 0, 0x14);
        }
        std::memcpy(faction + g_factionOccupied + 8, faction + g_factionOccupied, 8);
        faction[g_factionInDelete] = 1;
        faction[g_idRegistered]    = 0;
        DeleteObject(faction);
        ++g_factionsFreed;
    }
    g_factions.clear();
}

void DeleteOldLeaders() {
    for (void* leader : AllOfType(0x31)) {
        if (*static_cast<const void* const*>(leader) != g_leaderVtable) {
            ++g_leadersOther;
            continue;
        }
        *reinterpret_cast<void**>(static_cast<char*>(leader) + g_leaderUnit)       = nullptr;
        *reinterpret_cast<uint8_t*>(static_cast<char*>(leader) + g_leaderTagValid) = 0;
        DeleteObject(leader);
        ++g_leadersFreed;
    }
}

void DeleteNotedCharacters() {
    std::vector<void*> left(g_characters.begin(), g_characters.end());
    for (void* character : left) {
        if (!g_characters.contains(character))
            continue; // a destructor of an earlier one took it
        DeleteObject(character);
        ++g_charactersFreed;
    }
    g_characters.clear();
}

DeletingFn g_battleChangeDelete  = nullptr; // CBattleResultChange's deleting destructor
DeletingFn g_battleDelete        = nullptr; // CBattleResult's deleting destructor
const void* g_battleChangeVtable = nullptr; // Windows: the entry's own (its deleting destructor is shared)
int32_t g_battleOffset           = 0;
uint64_t g_battles               = 0;

void DeleteBattleOf(void* entry) {
    if (g_resetDepth == 0)
        return;
    if (g_battleChangeVtable && *static_cast<const void* const*>(entry) != g_battleChangeVtable)
        return;
    auto*& battle = *reinterpret_cast<void**>(static_cast<char*>(entry) + g_battleOffset);
    if (battle && g_freedInWindow.insert(battle).second) {
        CallDelete(g_battleDelete, battle);
        ++g_battles;
    }
    battle = nullptr;
}

#ifdef _WIN32
void* BattleChangeDeleteDetour(void* entry, unsigned flags) {
    DeleteBattleOf(entry);
    return g_battleChangeDelete(entry, flags);
}
#else
void BattleChangeDeleteDetour(void* entry) {
    DeleteBattleOf(entry);
    g_battleChangeDelete(entry);
}
#endif

using CountryFn          = void (*)(void* country);
CountryFn g_countryClear = nullptr;

void CountryClearDetour(void* country) {
    if (On())
        DeleteEstateValues(static_cast<char*>(country));
    g_countryClear(country);
}

void CountryDestructorDetour(void* country) {
    if (!On())
        return g_countryDestructor(country);
    DeleteEstateValues(static_cast<char*>(country));
    auto*& table = *reinterpret_cast<bool**>(static_cast<char*>(country) + g_ideaTableOffset);
    if (table) {
        game::Deallocate(table, 0); // new bool[] (no cookie): the game's operator delete[]
        table = nullptr;
        g_ideaTables.fetch_add(1, std::memory_order_relaxed);
    }
    g_countryDestructor(country);
}

} // namespace

bool Install(PatchContext& ctx) {
    g_on          = ctx.on;
    const auto& g = ctx.game;
    if (!game::BindHeap(g))
        return false;
    g_ideaTableOffset     = g.Offset(GameField::CCountry_IdeaGroupTable);
    g_estatesOffset       = g.Offset(GameField::CCountry_Estates);
    g_estateSize          = g.Offset(GameField::CEstate_Size);
    g_estateValueLists[0] = g.Offset(GameField::CEstate_TemporaryValues1);
    g_estateValueLists[1] = g.Offset(GameField::CEstate_TemporaryValues2);
    g_estateValueDelete   = reinterpret_cast<DeletingFn>(g.Get(GameFn::CEstateValue_DeletingDestructor));
    ctx.hooks.Add(g.Get(GameFn::CCountry_Clear), &CountryClearDetour, &g_countryClear, "CCountry::Clear");
    ctx.hooks.Add(g.Get(GameFn::CCountry_Destructor), &CountryDestructorDetour, &g_countryDestructor, "CCountry::~CCountry");
    g_battleOffset = g.Offset(GameField::CBattleResultChange_Battle);
    g_battleDelete = reinterpret_cast<DeletingFn>(g.Get(GameFn::CBattleResult_DeletingDestructor));
#ifdef _WIN32
    g_battleChangeVtable  = VtablePoint(g.Get(GameVar::CBattleResultChange_vtable));
    g_entryVtables[0]     = VtablePoint(g.Get(GameVar::CMonarchChange_vtable));
    g_entryVtables[1]     = VtablePoint(g.Get(GameVar::CHeirChange_vtable));
    g_entryVtables[2]     = VtablePoint(g.Get(GameVar::CQueenChange_vtable));
    g_gameStateDeleteSite = static_cast<const char*>(g.Get(GameFn::CEU4Application_ResetGame)) +
                            g.Offset(GameField::CEU4Application_ResetGame_GameStateDeleteReturn);
    ctx.hooks.Add(g.Get(GameFn::CCurrentGameState_DeletingDestructor),
                  &GameStateDeleteDetour,
                  &g_gameStateDelete,
                  "CCurrentGameState::`scalar deleting dtor'");
#else
    ctx.hooks.Add(g.Get(GameFn::CCurrentGameState_RecreateInstance),
                  &RecreateGameStateDetour,
                  &g_recreateGameState,
                  "CCurrentGameState::RecreateInstance");
#endif
    ctx.hooks.Add(g.Get(GameFn::CHistoryDataBase_DestroyDatabase),
                  &DestroyHistoryDetour,
                  &g_destroyHistory,
                  "CHistoryDataBase::DestroyDatabase");
    g_characterOffset = g.Offset(GameField::CMonarchChange_Character);
    g_leaderVtable    = VtablePoint(g.Get(GameVar::CLeader_vtable));
    g_leaderUnit      = g.Offset(GameField::CLeader_Unit);
    g_leaderTagValid  = g.Offset(GameField::CLeader_TagValid);
    g_getAllOfType    = reinterpret_cast<GetAllOfTypeFn>(g.Get(GameFn::CReferenceObject_GetAllOfType));
    g_factionVtable   = VtablePoint(g.Get(GameVar::CRebelFaction_vtable));
    g_factionLists[0] = g.Offset(GameField::CRebelFaction_Units);
    g_factionLists[1] = g.Offset(GameField::CRebelFaction_Leaders);
    g_factionLists[2] = g.Offset(GameField::CRebelFaction_RevoltProvinces);
    g_factionOccupied = g.Offset(GameField::CRebelFaction_Occupied);
    g_factionInDelete = g.Offset(GameField::CRebelFaction_InDelete);
    g_idType          = g.Offset(GameField::CReferenceObject_IdType);
    g_idRegistered    = g.Offset(GameField::CReferenceObject_Registered);
    g_aiArmyVtable    = VtablePoint(g.Get(GameVar::CAIArmy_vtable));
    g_kingArmyAgents  = g.Offset(GameField::CAIKing_ArmyAgents);
    g_kingKillList    = g.Offset(GameField::CAIKing_KillList);
    g_agentOwner      = g.Offset(GameField::CAIAgent_Owner);
    g_agentChildren   = g.Offset(GameField::CAIAgent_Children);
    g_maskData        = g.Offset(GameField::CTextureHandler_MaskData);
    g_maskSize        = g.Offset(GameField::CTextureHandler_MaskCount);
    ctx.hooks.Add(g.Get(GameFn::CTextureHandler_UnloadTexture),
                  &UnloadTextureDetour,
                  &g_unloadTexture,
                  "CTextureHandler::UnloadTexture");
    g_tradeNodeDatabase = reinterpret_cast<AccessFn>(g.Get(GameFn::CTradeNodeDatabase_AccessInstance));
    ctx.hooks.Add(g.Get(GameFn::CTradeNodeDatabase_InitializeInstance),
                  &InitTradeNodesDetour,
                  &g_initTradeNodes,
                  "CTradeNodeDatabase::InitializeInstance");
    ctx.hooks.Add(g.Get(GameFn::CEU4Application_LoadDatabasesAfterReset),
                  &LoadAfterResetDetour,
                  &g_loadAfterReset,
                  "CEU4Application::LoadDatabasesAfterReset");
    if (g.Has(GameFn::CEU3GraphicalMap_ReSetupPorts)) // inlined on Windows: there the next initialisation deletes them
        ctx.hooks.Add(g.Get(GameFn::CEU3GraphicalMap_ReSetupPorts),
                      &ReSetupPortsDetour,
                      &g_reSetupPorts,
                      "CEU3GraphicalMap::ReSetupPorts");
    g_cotBegin                = reinterpret_cast<uintptr_t>(g.Get(GameFn::UpdateCenterOfTradeGlobalModifier));
    g_cotEnd                  = g_cotBegin + static_cast<uintptr_t>(g.Offset(GameField::UpdateCenterOfTradeGlobalModifier_Size));
    g_graphicalModifierDelete = reinterpret_cast<DeletingFn>(g.Get(GameFn::CGraphicalModifier_DeletingDestructor));
    ctx.hooks.Add(g.Get(GameFn::CCountry_AddTemporaryModifier),
                  &AddTemporaryModifierDetour,
                  &g_addTemporaryModifier,
                  "CCountry::AddTemporaryModifier");
    g_boxGesture       = static_cast<size_t>(g.Offset(GameField::CInstantTextBox_PanGesture));
    g_boxObserver      = static_cast<size_t>(g.Offset(GameField::CInstantTextBox_GestureObserver));
    g_objectGestures   = static_cast<size_t>(g.Offset(GameField::CGuiObject_Gestures));
    g_gestureFingers   = static_cast<size_t>(g.Offset(GameField::CGestureRecognizer_Fingers));
    g_gestureObservers = static_cast<size_t>(g.Offset(GameField::CGestureRecognizer_Observers));
    ctx.hooks.Add(g.Get(GameFn::CInstantTextBox_Destructor),
                  &TextBoxDestructorDetour,
                  &g_textBoxDestructor,
                  "CInstantTextBox::~CInstantTextBox");
    ctx.hooks.Add(g.Get(GameFn::CAIKing_DeletingDestructor), &KingDeleteDetour, &g_kingDelete, "CAIKing::~CAIKing");
    ctx.hooks.Add(g.Get(GameFn::CRebelFaction_Destructor),
                  &FactionDestructorDetour,
                  &g_factionDestructor,
                  "CRebelFaction::~CRebelFaction");
    g_characterVtables[0] = VtablePoint(g.Get(GameVar::CMonarch_vtable));
    g_characterVtables[1] = VtablePoint(g.Get(GameVar::CHeir_vtable));
    g_characterVtables[2] = VtablePoint(g.Get(GameVar::CForeignHeir_vtable));
    g_characterVtables[3] = VtablePoint(g.Get(GameVar::CQueen_vtable));
    ctx.hooks.Add(g.Get(GameFn::CMonarchChange_DeletingDestructor),
                  &MonarchChangeDeleteDetour,
                  &g_monarchChangeDelete,
                  "CMonarchChange::~CMonarchChange");
    ctx.hooks.Add(g.Get(GameFn::CHeirChange_DeletingDestructor),
                  &HeirChangeDeleteDetour,
                  &g_heirChangeDelete,
                  "CHeirChange::~CHeirChange");
    if (g.Get(GameFn::CQueenChange_DeletingDestructor) != g.Get(GameFn::CHeirChange_DeletingDestructor)) // one on Windows
        ctx.hooks.Add(g.Get(GameFn::CQueenChange_DeletingDestructor),
                      &QueenChangeDeleteDetour,
                      &g_queenChangeDelete,
                      "CQueenChange::~CQueenChange");
    ctx.hooks.Add(g.Get(GameFn::CMonarch_Destructor), &MonarchDestructorDetour, &g_monarchDestructor, "CMonarch::~CMonarch");
    ctx.hooks.Add(g.Get(GameFn::CBattleResultChange_DeletingDestructor),
                  &BattleChangeDeleteDetour,
                  &g_battleChangeDelete,
                  "CBattleResultChange::~CBattleResultChange");
    return ctx.hooks.Ok();
}

void Report() {
    log::Info("fix_reset_leaks: {} idea group tables, {} estate values, {} battles, {} history characters, {} rebel factions, "
              "{} leaders, {} AI army agents, {} texture masks, {} trade node definitions, {} centre-of-trade modifiers, {} text "
              "box gestures freed ({} factions with a live ID, {} other objects of the leader type, {} other agents, {} gestures "
              "in use kept)",
              g_ideaTables.load(),
              g_estateValues.load(),
              g_battles,
              g_charactersFreed,
              g_factionsFreed,
              g_leadersFreed,
              g_agentsFreed,
              g_masksFreed.load(),
              g_tradeNodesFreed,
              g_cotFreed,
              g_gesturesFreed.load(),
              g_factionsKept,
              g_leadersOther,
              g_agentsKept,
              g_gesturesKept.load());
}

} // namespace eu4cp::fix_reset_leaks
