// fix_reset_leaks: frees what the game's world reset (exit to menu, a save's load) loses of the old campaign.
//
// Vanilla 1.37.5 restarts the process at an exit to the menu, so there these never add up; with menu_no_restart, or
// when a save is loaded from inside a campaign, each reset loses them. Measured with heaptrack on a 1720 save
// (one exit to the menu against four): about 10.8 MB per exit. Hamweard found and fixed the same leaks on Windows;
// this is the Linux port, fixed one at a time, each checked with heaptrack and tools/menu_roundtrip.sh.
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
// (Rebel factions are not freed: a faction's destructor would delete its leaders, so those must go first if they are.)
//
// Memory only: the game computes exactly what it did.

#include <atomic>
#include <cstdint>
#include <new>
#include <unordered_set>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::fix_reset_leaks {
namespace {

using DestructorFn = void (*)(void* object);
DestructorFn g_countryDestructor = nullptr;
int32_t g_ideaTableOffset = 0;
std::atomic<uint64_t> g_ideaTables{0};
int32_t g_estatesOffset = 0, g_estateSize = 0, g_estateValueLists[2] = {};
DestructorFn g_estateValueDelete = nullptr;
std::atomic<uint64_t> g_estateValues{0};

void DeleteEstateValues(char* country) {
  char* begin = *reinterpret_cast<char**>(country + g_estatesOffset);
  char* end = *reinterpret_cast<char**>(country + g_estatesOffset + 8);
  uint64_t n = 0;
  for (char* estate = begin; estate && estate < end; estate += g_estateSize) {
    for (int32_t list : g_estateValueLists) {
      void**& first = *reinterpret_cast<void***>(estate + list);
      void**& last = *reinterpret_cast<void***>(estate + list + 8);
      for (void** p = first; p && p != last; ++p)
        if (*p) {
          g_estateValueDelete(*p);
          ++n;
        }
      last = first;
    }
  }
  if (n) g_estateValues.fetch_add(n, std::memory_order_relaxed);
}

// The reset's windows (main thread only).
int g_resetDepth = 0;
bool g_gameStateGone = false;  // RecreateInstance ran in this reset
std::unordered_set<void*> g_freedInWindow;

using VoidFn = void (*)();
VoidFn g_recreateGameState = nullptr;
using DestroyDatabaseFn = void (*)(void* database);
DestroyDatabaseFn g_destroyHistory = nullptr;

struct ResetWindow {
  ResetWindow() { ++g_resetDepth; }
  ~ResetWindow() {
    if (--g_resetDepth == 0) g_freedInWindow.clear();
  }
};

void DeleteNotedCharacters();
void DeleteOldLeaders();

void RecreateGameStateDetour() {
  {
    ResetWindow window;
    g_recreateGameState();
  }
  g_gameStateGone = true;
}

void DestroyHistoryDetour(void* database) {
  {
    ResetWindow window;
    g_destroyHistory(database);
  }
  if (g_gameStateGone) {
    DeleteNotedCharacters();
    DeleteOldLeaders();
  }
  g_gameStateGone = false;
}

// Characters of ruler, heir and consort entries.
DestructorFn g_monarchChangeDelete = nullptr, g_heirChangeDelete = nullptr, g_queenChangeDelete = nullptr;
DestructorFn g_monarchDestructor = nullptr;  // CMonarch::~CMonarch (base object): every character type ends here
int32_t g_characterOffset = 0;
const void* g_characterVtables[4] = {};
std::unordered_set<void*> g_characters;  // noted, not yet destroyed
uint64_t g_charactersFreed = 0;

void NoteCharacter(void* entry) {
  if (g_resetDepth == 0) return;
  void* character = *reinterpret_cast<void**>(static_cast<char*>(entry) + g_characterOffset);
  if (!character) return;
  const void* vtable = *static_cast<const void* const*>(character);
  for (const void* v : g_characterVtables)
    if (v == vtable) {
      g_characters.insert(character);
      return;
    }
}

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

void MonarchDestructorDetour(void* character) {
  if (!g_characters.empty()) g_characters.erase(character);
  g_monarchDestructor(character);
}

const void* g_leaderVtable = nullptr;
int32_t g_leaderUnit = 0, g_leaderTagValid = 0;
using GetAllOfTypeFn = void (*)(unsigned type, void* array);
GetAllOfTypeFn g_getAllOfType = nullptr;
uint64_t g_leadersFreed = 0, g_leadersOther = 0;

void DeleteOldLeaders() {
  struct Array {  // CArray<CReferenceObject*>: begin, end, capacity
    void** begin = nullptr;
    void** end = nullptr;
    void** capacity = nullptr;
  } array;
  g_getAllOfType(0x31, &array);
  std::vector<void*> leaders(array.begin, array.end);
  if (array.begin) ::operator delete(array.begin);
  for (void* leader : leaders) {
    if (*static_cast<const void* const*>(leader) != g_leaderVtable) {
      ++g_leadersOther;
      continue;
    }
    *reinterpret_cast<void**>(static_cast<char*>(leader) + g_leaderUnit) = nullptr;
    *reinterpret_cast<uint8_t*>(static_cast<char*>(leader) + g_leaderTagValid) = 0;
    using DeleteFn = void (*)(void*);
    (*static_cast<DeleteFn* const*>(leader))[1](leader);
    ++g_leadersFreed;
  }
}

void DeleteNotedCharacters() {
  std::vector<void*> left(g_characters.begin(), g_characters.end());
  for (void* character : left) {
    if (!g_characters.count(character)) continue;  // a destructor of an earlier one took it
    using DeleteFn = void (*)(void*);
    (*static_cast<DeleteFn* const*>(character))[1](character);  // deleting destructor
    ++g_charactersFreed;
  }
  g_characters.clear();
}

DestructorFn g_battleChangeDelete = nullptr;  // CBattleResultChange's deleting destructor
DestructorFn g_battleDelete = nullptr;        // CBattleResult's deleting destructor
int32_t g_battleOffset = 0;
uint64_t g_battles = 0;

void BattleChangeDeleteDetour(void* entry) {
  if (g_resetDepth > 0) {
    auto*& battle = *reinterpret_cast<void**>(static_cast<char*>(entry) + g_battleOffset);
    if (battle && g_freedInWindow.insert(battle).second) {
      g_battleDelete(battle);
      ++g_battles;
    }
    battle = nullptr;
  }
  g_battleChangeDelete(entry);
}

using CountryFn = void (*)(void* country);
CountryFn g_countryClear = nullptr;

void CountryClearDetour(void* country) {
  DeleteEstateValues(static_cast<char*>(country));
  g_countryClear(country);
}

void CountryDestructorDetour(void* country) {
  DeleteEstateValues(static_cast<char*>(country));
  auto*& table = *reinterpret_cast<bool**>(static_cast<char*>(country) + g_ideaTableOffset);
  if (table) {
    delete[] table;
    table = nullptr;
    g_ideaTables.fetch_add(1, std::memory_order_relaxed);
  }
  g_countryDestructor(country);
}

}  // namespace

bool Install(PatchContext& ctx) {
  const auto& g = ctx.game;
  g_ideaTableOffset = g.Offset(GameField::CCountry_IdeaGroupTable);
  g_estatesOffset = g.Offset(GameField::CCountry_Estates);
  g_estateSize = g.Offset(GameField::CEstate_Size);
  g_estateValueLists[0] = g.Offset(GameField::CEstate_TemporaryValues1);
  g_estateValueLists[1] = g.Offset(GameField::CEstate_TemporaryValues2);
  g_estateValueDelete = reinterpret_cast<DestructorFn>(g.Get(GameFn::CEstateValue_DeletingDestructor));
  ctx.hooks.Add(g.Get(GameFn::CCountry_Clear), &CountryClearDetour, &g_countryClear, "CCountry::Clear");
  ctx.hooks.Add(g.Get(GameFn::CCountry_Destructor), &CountryDestructorDetour, &g_countryDestructor,
                "CCountry::~CCountry");
  g_battleOffset = g.Offset(GameField::CBattleResultChange_Battle);
  g_battleDelete = reinterpret_cast<DestructorFn>(g.Get(GameFn::CBattleResult_DeletingDestructor));
  ctx.hooks.Add(g.Get(GameFn::CCurrentGameState_RecreateInstance), &RecreateGameStateDetour, &g_recreateGameState,
                "CCurrentGameState::RecreateInstance");
  ctx.hooks.Add(g.Get(GameFn::CHistoryDataBase_DestroyDatabase), &DestroyHistoryDetour, &g_destroyHistory,
                "CHistoryDataBase::DestroyDatabase");
  g_characterOffset = g.Offset(GameField::CMonarchChange_Character);
  g_leaderVtable = static_cast<const char*>(g.Get(GameVar::CLeader_vtable)) + 0x10;
  g_leaderUnit = g.Offset(GameField::CLeader_Unit);
  g_leaderTagValid = g.Offset(GameField::CLeader_TagValid);
  g_getAllOfType = reinterpret_cast<GetAllOfTypeFn>(g.Get(GameFn::CReferenceObject_GetAllOfType));
  g_characterVtables[0] = static_cast<const char*>(g.Get(GameVar::CMonarch_vtable)) + 0x10;
  g_characterVtables[1] = static_cast<const char*>(g.Get(GameVar::CHeir_vtable)) + 0x10;
  g_characterVtables[2] = static_cast<const char*>(g.Get(GameVar::CForeignHeir_vtable)) + 0x10;
  g_characterVtables[3] = static_cast<const char*>(g.Get(GameVar::CQueen_vtable)) + 0x10;
  ctx.hooks.Add(g.Get(GameFn::CMonarchChange_DeletingDestructor), &MonarchChangeDeleteDetour, &g_monarchChangeDelete,
                "CMonarchChange::~CMonarchChange");
  ctx.hooks.Add(g.Get(GameFn::CHeirChange_DeletingDestructor), &HeirChangeDeleteDetour, &g_heirChangeDelete,
                "CHeirChange::~CHeirChange");
  ctx.hooks.Add(g.Get(GameFn::CQueenChange_DeletingDestructor), &QueenChangeDeleteDetour, &g_queenChangeDelete,
                "CQueenChange::~CQueenChange");
  ctx.hooks.Add(g.Get(GameFn::CMonarch_Destructor), &MonarchDestructorDetour, &g_monarchDestructor,
                "CMonarch::~CMonarch");
  ctx.hooks.Add(g.Get(GameFn::CBattleResultChange_DeletingDestructor), &BattleChangeDeleteDetour,
                &g_battleChangeDelete, "CBattleResultChange::~CBattleResultChange");
  return ctx.hooks.Ok();
}

void Report() {
  log::Info(
      "fix_reset_leaks: {} idea group tables, {} estate values, {} battles, {} history characters, {} leaders freed "
      "({} other objects of the leader type kept)",
      g_ideaTables.load(), g_estateValues.load(), g_battles, g_charactersFreed, g_leadersFreed, g_leadersOther);
}

}  // namespace eu4cp::fix_reset_leaks
