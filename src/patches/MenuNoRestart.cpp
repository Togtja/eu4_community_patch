// menu_no_restart: "Exit to menu" returns to the main menu in the same process instead of restarting the game.
//
// CInGameIdler::Idle handles an exit to the menu (CInGameIdler::EndGame sets the request) like this:
//
//   NiceMultiplayerExit(); EU4SaveGameHelper::HandleIronmanSave();
//   if (CApplication::CanRestart())  ->  CApplication::Restart({"-skiplauncher"}): the process ends and the game is
//                                        started again (on Linux: posix_spawn in CApplication::DoRestart)
//   else                             ->  in-process: HideViews, the alert manager deleted, music stopped, the GUI killed,
//                                        the load screen shown, SetGameStarted(false), the random world restored,
//                                        ResetGamestate, a new CFrontEnd as the idler
//
// CGameSetup::Back (leaving the game setup screen) makes the same choice. CanRestart() is `mov $1,%al; ret` on
// Linux, so the in-process path, which the game still contains, is never taken. The patch makes it return false:
// one byte of code, checked before it is written, so another build cannot be patched by mistake.
//
// The in-process path has two bugs in this build, the patch fixes both. First (a crash every time): CInGameIdler::Idle
// keeps the game state's address
// in a local from the start of the frame, ResetGamestate (CEU4Application::ResetGame) replaces the game state, and
// the path ends with CEU3Idler::UpdateTI() called on the old game state's graphics owner - read from freed memory.
// UpdateTI only marks the map's texts for an update. The patch hooks it: called from that one place (its return
// address), it is given the current game state's graphics owner instead. The old in-game idler itself stays valid
// until Idle has returned: CApplication::SetIdler only queues the new idler; UpdateOneFrame swaps them after Idle.
//
// Second, commands the old game posted (an AI's change of army maintenance, for one) are still waiting in the session
// or in flight through its loopback server. They then run in the main menu, where CChangeMaintenanceCommand treats
// the menu as the in-game idler (a crash in about half of the test runs), or in the next game. At the same point the
// patch pumps the server until nothing more arrives and deletes everything it received and everything that was
// waiting. All of it is the old game's: the main menu has not run yet. The session's "game loaded" flag (+0x7be) is
// left on: with it off, the command that loads the next save waits for ever.
//
// Multiplayer. Entering single player, continuing or hosting sets a lock in the game state (+0x235c) that greys out
// the main menu's Multiplayer button ("You must restart the game to play multiplayer"), and
// CEU4Application::ResetGame carries it into each new game state. Vanilla never shows it, as leaving a game always
// restarted. With the in-process path giving the same game as a fresh process (below), the patch clears the lock after
// every ResetGame (the in-game exit, and the game setup screen's Back and date/bookmark changes) - except when the game
// has set g_bBlockMultiplayer, its separate guard after a Random New World or custom nation game, or the lock's reason
// is -nudge (2, which ResetGame would turn into 1; from Hamweard's notes); both still ask for a restart.
//
// A process that ran a console command keeps the lock as well (see ConsoleExecuteDetour), and the switches only the
// console or the tutorial set are put back at every reset (ResetSwitches), and the AI's strength caches are emptied.
//
// tools/menu_roundtrip.sh checks the result: with the game's fixed random seed (-seed=N), a save continued after an
// in-process return to the menu and run for N days must be the same as the save run for N days in a fresh process
// (it is, apart from the save's id and campaign_length, the real time played). Six exits in one process add about
// 9 MB of memory each.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::menu_no_restart {
namespace {

using UpdateTIFn = void (*)(void* idler);
UpdateTIFn g_updateTI = nullptr;
const void* g_staleSite = nullptr;  // return address of Idle's UpdateTI call after the reset
void** g_gameState = nullptr;       // CCurrentGameState::_pInstance
size_t g_ownerOffset = 0;
long g_fixed = 0;

using ResetGameFn = void (*)(void* app, bool arg);
ResetGameFn g_resetGame = nullptr;
bool* g_blockMultiplayer = nullptr;
size_t g_lockOffset = 0;

// The lock's reasons: 1 = single player was entered, 2 = the game runs with -nudge (MUST_RESTART_TO_PLAY_MP_NUDGE:
// map edits a multiplayer partner would not have). ResetGame turns any reason into 1, so it is read before.
constexpr int32_t kLockNudge = 2;

// Switches only the console or the tutorial sets, which the game never resets: a restart ended them. Each one is
// written only by its console command (or CTutorialEffect::Execute), so the start value is put back at every reset
// (list from Hamweard's notes, found in the Linux build by name).
struct ProcessSwitch {
  void* address;
  int32_t size;
  int32_t startValue;
  const char* name;
};
ProcessSwitch g_switches[6]{};
bool g_consoleUsed = false;

// CConsoleCmdManager::Execute returns its result object by value: the caller passes the result's address first
// (rdi), then the manager (rsi) and the command's words (rdx), and gets the result's address back (rax).
using ConsoleExecuteFn = void* (*)(void* result, void* manager, const void* args);
ConsoleExecuteFn g_consoleExecute = nullptr;

// Every console command goes through here (console window, run files, variables, run_year). What a command changes
// cannot all be reset (the AI's army-strength cache that "mapmode armyeval" fills, for one), so after any command the
// process keeps the game's "restart to play multiplayer" lock.
void* ConsoleExecuteDetour(void* result, void* manager, const void* args) {
  if (!g_consoleUsed) log::Info("menu_no_restart: a console command ran; multiplayer will need a restart");
  g_consoleUsed = true;
  return g_consoleExecute(result, manager, args);
}

void ResetSwitches() {
  for (const auto& s : g_switches) {
    if (!s.address) continue;
    int32_t current = 0;
    if (s.size == 1) {
      int8_t b = 0;
      std::memcpy(&b, s.address, 1);
      current = b;
    } else {
      std::memcpy(&current, s.address, 4);
    }
    if (current == s.startValue) continue;
    log::Info("menu_no_restart: {} reset ({} -> {})", s.name, current, s.startValue);
    if (s.size == 1) {
      const auto v = int8_t(s.startValue);
      std::memcpy(s.address, &v, 1);
    } else {
      std::memcpy(s.address, &s.startValue, 4);
    }
  }
}

// The AI's strength caches (one per thread, keyed by unit, province and rebel faction addresses) are emptied only at the
// end of each AI day (CGameState::DailyUpdateAI), so what was added after the old game's last AI day would be read by
// the next game at addresses its world may reuse. A fresh process starts with them empty.
using ClearCachesFn = void (*)();
ClearCachesFn g_clearStrengthCaches = nullptr;

void ResetGameDetour(void* app, bool arg) {
  ResetSwitches();
  auto* before = static_cast<char*>(*g_gameState);
  const int32_t reasonBefore = before ? *reinterpret_cast<int32_t*>(before + g_lockOffset) : 0;
  g_resetGame(app, arg);
  g_clearStrengthCaches();
  auto* gs = static_cast<char*>(*g_gameState);
  if (!gs) return;
  auto& lock = *reinterpret_cast<int32_t*>(gs + g_lockOffset);
  if (reasonBefore == kLockNudge) {
    lock = kLockNudge;
    log::Info("menu_no_restart: multiplayer stays blocked (-nudge)");
    return;
  }
  if (g_consoleUsed) {
    if (lock) log::Info("menu_no_restart: multiplayer stays blocked (the console was used in this process)");
    return;
  }
  if (*g_blockMultiplayer) {
    if (lock) log::Info("menu_no_restart: multiplayer stays blocked (Random New World or custom nations were used)");
    return;
  }
  if (lock) log::Info("menu_no_restart: multiplayer available again without a restart");
  lock = 0;
}

using AppFn = void* (*)();
AppFn g_app = nullptr;
struct Offsets {
  int32_t session, server, pending, vUpdate, vCollect, vAsync;
} o{};

template <class T>
T& Field(void* object, int32_t offset) {
  return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
}
template <class Fn>
Fn Virtual(void* object, int32_t offset) {
  return *reinterpret_cast<Fn*>(*static_cast<char**>(object) + offset);
}

struct ListNode {  // CList<CCommand*> node
  void* command;
  void* unused;
  ListNode* next;
};
struct List {
  ListNode* head;
  ListNode* tail;
  int32_t count;
};
struct CommandVector {  // std::vector<CCommand*>
  void** begin;
  void** end;
  void** capacity;
};

void DeleteCommand(void* command) { Virtual<void (*)(void*)>(command, 8)(command); }  // deleting destructor

// Takes the commands out of a CList the server returned, as ProcessCommands does; returns how many.
int Drain(List* list, std::vector<void*>& out) {
  if (!list) return 0;
  int n = 0;
  for (ListNode* node = list->head; node;) {
    ListNode* next = node->next;
    out.push_back(node->command);
    std::free(node);  // the game's operator delete
    node = next;
    ++n;
  }
  *list = {};
  return n;
}

// Puts the session where a fresh process has it before a save is loaded (see the top of the file).
void ForgetOldGame() {
  void* app = g_app();
  void* session = app ? Field<void*>(app, o.session) : nullptr;
  if (!session) return;
  void* server = Field<void*>(session, o.server);
  std::vector<void*> received;
  if (server) {
    for (int round = 0; round < 8; ++round) {
      Virtual<void (*)(void*, bool)>(server, o.vUpdate)(server, false);
      int got = Drain(Virtual<List* (*)(void*)>(server, o.vCollect)(server), received);
      got += Drain(Virtual<List* (*)(void*)>(server, o.vAsync)(server), received);
      if (got == 0 && round >= 2) break;
    }
  }
  auto& pending = Field<CommandVector>(session, o.pending);
  int waiting = 0;
  for (void** it = pending.begin; it != pending.end; ++it, ++waiting) DeleteCommand(*it);
  pending.end = pending.begin;
  for (void* command : received) DeleteCommand(command);
  log::Info("menu_no_restart: the old game's commands deleted: {} waiting, {} still arriving", waiting,
            received.size());
}

void UpdateTIDetour(void* idler) {
  if (__builtin_return_address(0) == g_staleSite) {
    auto* gs = static_cast<char*>(*g_gameState);
    idler = gs ? *reinterpret_cast<void**>(gs + g_ownerOffset) : nullptr;
    ++g_fixed;
    ForgetOldGame();
    log::Info("menu_no_restart: back in the main menu without a restart ({} so far)", g_fixed);
    if (!idler) return;
  }
  g_updateTI(idler);
}

}  // namespace

bool Install(PatchContext& ctx) {
  auto* code = static_cast<unsigned char*>(ctx.game.Get(GameFn::CApplication_CanRestart));
  static const unsigned char kExpected[] = {0xb0, 0x01, 0xc3};  // mov $1,%al; ret
  if (std::memcmp(code, kExpected, sizeof(kExpected)) != 0) {
    log::Error("menu_no_restart: CApplication::CanRestart is not the expected `mov $1,%al; ret`; not patched");
    return false;
  }
  g_staleSite = static_cast<const char*>(ctx.game.Get(GameFn::CInGameIdler_Idle)) +
                ctx.game.Offset(GameField::CInGameIdler_Idle_UpdateTIReturn);
  g_gameState = ctx.game.As<void*>(GameVar::CCurrentGameState_pInstance);
  g_ownerOffset = size_t(ctx.game.Offset(GameField::CGameState_GraphicsOwner));
  g_app = reinterpret_cast<AppFn>(ctx.game.Get(GameFn::CApplication_AccessInstance));
  const auto& g = ctx.game;
  o = {g.Offset(GameField::CEU4Application_Session), g.Offset(GameField::CSession_Server),
       g.Offset(GameField::CSession_Pending),        g.Offset(GameField::CServer_vUpdate),
       g.Offset(GameField::CServer_vCollect),        g.Offset(GameField::CServer_vAsyncCommands)};
  ctx.hooks.Add(ctx.game.Get(GameFn::CEU3Idler_UpdateTI), &UpdateTIDetour, &g_updateTI, "CEU3Idler::UpdateTI");
  g_blockMultiplayer = g.As<bool>(GameVar::g_bBlockMultiplayer);
  g_lockOffset = size_t(g.Offset(GameField::CGameState_MultiplayerLock));
  ctx.hooks.Add(g.Get(GameFn::CEU4Application_ResetGame), &ResetGameDetour, &g_resetGame, "CEU4Application::ResetGame");
  ctx.hooks.Add(g.Get(GameFn::CConsoleCmdManager_Execute), &ConsoleExecuteDetour, &g_consoleExecute,
                "CConsoleCmdManager::Execute");
  g_clearStrengthCaches = reinterpret_cast<ClearCachesFn>(g.Get(GameFn::CStrengthFactorCacheManager_ClearCaches));
  g_switches[0] = {g.As<char>(GameVar::g_bInfiniteCombat), 1, 0, "infinite_combat"};
  g_switches[1] = {g.As<char>(GameVar::g_bInstantBuild), 1, 0, "the tutorial's instant buildings"};
  g_switches[2] = {g.As<char>(GameVar::g_bInstantColonyBuild), 1, 0, "the tutorial's instant colonies"};
  g_switches[3] = {g.As<char>(GameVar::g_nRunYear), 4, 0, "run_year"};
  g_switches[4] = {g.As<char>(GameVar::nFixedDice), 4, -1, "fixed_dice"};
  g_switches[5] = {g.As<char>(GameVar::s_bDisableDLC), 1, 0, "disable_dlc"};
  // Last, once the fixes are ready: without them the in-process path crashes.
  if (!ctx.hooks.Ok()) return false;
  const unsigned char falseByte = 0x00;
  if (!platform::PatchCode(code + 1, &falseByte, 1)) {
    log::Error("menu_no_restart: cannot write CApplication::CanRestart");
    return false;
  }
  log::Info("menu_no_restart: exit to menu stays in this process (CApplication::CanRestart returns false)");
  return true;
}

}  // namespace eu4cp::menu_no_restart
