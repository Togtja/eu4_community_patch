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
// Console commands (ConsoleCommands.inc): most change only the current game, which the reset throws away; each command
// on the cleared list passed the round-trip test below or touches nothing outside the game state. A command not on it
// (file reloads; canals and great_project, which change the great-project database; the ones not checked yet) keeps
// the lock until a restart, and the log says which. Commands the game refuses ("only for developers", "not found")
// count for nothing. The switches only the console or the tutorial set are put back at every reset (ResetSwitches),
// the console's debug and display switches to their values before the first command (the console's own snapshot),
// and the AI's strength caches are emptied.
//
// tools/test/menu_roundtrip.sh checks the result: with the game's fixed random seed (-seed=N), a save continued after an
// in-process return to the menu and run for N days must be the same as the save run for N days in a fresh process
// (it is, apart from the save's id and campaign_length, the real time played). Six exits in one process add about
// 9 MB of memory each.

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::menu_no_restart {
namespace {

using UpdateTIFn        = void (*)(void* idler);
UpdateTIFn g_updateTI   = nullptr;
const void* g_staleSite = nullptr; // return address of Idle's UpdateTI call after the reset
void** g_gameState      = nullptr; // CCurrentGameState::_pInstance
size_t g_ownerOffset    = 0;
long g_fixed            = 0;

using ResetGameFn        = void (*)(void* app, bool arg);
ResetGameFn g_resetGame  = nullptr;
bool* g_blockMultiplayer = nullptr;
size_t g_lockOffset      = 0;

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

#include "patches/menu_no_restart/ConsoleCommands.inc"

// The first console command in the process that is not on the cleared list, and why (empty: none).
std::string g_consoleBlockedBy;
std::string g_consoleCommand; // its name

// Debug and display switches console commands set (debug_nogui, spritelevel, guibounds, ...): saved right before the
// first command runs, put back at every reset, as a restart would.
struct DebugSwitch {
    char* address = nullptr;
    size_t size   = 0;
    unsigned char saved[8]{};
    const char* name = "";
};
DebugSwitch g_debugSwitches[14]{};
bool g_debugSaved = false;

void SaveDebugSwitches() {
    for (auto& s : g_debugSwitches)
        if (s.address)
            std::memcpy(s.saved, s.address, s.size);
    g_debugSaved = true;
}

void RestoreDebugSwitches() {
    if (!g_debugSaved)
        return;
    for (auto& s : g_debugSwitches) {
        if (!s.address || !std::memcmp(s.saved, s.address, s.size))
            continue;
        log::Info("menu_no_restart: {} put back as before the console", s.name);
        std::memcpy(s.address, s.saved, s.size);
    }
}

std::string_view Blocking(std::string_view name) {
    for (std::string_view c : kConsoleCleared)
        if (c == name)
            return {};
    for (const auto& b : kConsoleBlocking)
        if (b.name == name)
            return b.reason;
    return "not on the list of checked commands";
}

// CConsoleCmdManager::Execute returns its result object by value: the caller passes the result's address first
// (rdi), then the manager (rsi) and the command's words (rdx), and gets the result's address back (rax).
using ConsoleExecuteFn            = void* (*)(void* result, void* manager, const void* args);
ConsoleExecuteFn g_consoleExecute = nullptr;

// Every console command goes through here (console window, run files, variables, run_year). The words are a
// std::vector of CString (a std::string); the result holds the reply text at +8.
void* ConsoleExecuteDetour(void* result, void* manager, const void* args) {
    if (!g_debugSaved)
        SaveDebugSwitches();
    void* r           = g_consoleExecute(result, manager, args);
    const auto& words = *static_cast<const std::vector<std::string>*>(args);
    if (words.empty() || !g_consoleBlockedBy.empty())
        return r;
    const std::string& reply = *reinterpret_cast<const std::string*>(static_cast<char*>(result) + 8);
    if (reply.find("only for developers") != std::string::npos || reply.starts_with("Command not found"))
        return r;
    std::string name = words.front();
    for (char& c : name)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    const std::string_view why = Blocking(name);
    if (why.empty())
        return r;
    g_consoleBlockedBy = name + ": " + std::string(why);
    g_consoleCommand   = name;
    log::Info("menu_no_restart: console command {}; multiplayer will need a restart", g_consoleBlockedBy);
    return r;
}

// The main menu's tooltip on the greyed-out Multiplayer button (CFrontEnd::GetCurrentTooltip) is the game's
// MUST_RESTART_TO_PLAY_MP ("... because you entered the singleplayer screen ..."). When the console is why, the tooltip
// says so instead: EU4CP_MP_LOCKED_CONSOLE with {CMD} (the command) and {WHY} (one of the EU4CP_MP_WHY_* texts). Our
// texts come from the settings menu's localisation folder; without it the game's own text stays.
using LocalizeFn      = void* (*)(void* result, const char* key, const void* pairs, int count);
LocalizeFn g_localize = nullptr;

void ReplaceAll(std::string& s, std::string_view from, std::string_view to) {
    for (size_t i = s.find(from); i != std::string::npos; i = s.find(from, i + to.size()))
        s.replace(i, from.size(), to);
}

void* LocalizeDetour(void* result, const char* key, const void* pairs, int count) {
    if (g_consoleBlockedBy.empty() || !key || key[0] != 'M' || std::strcmp(key, "MUST_RESTART_TO_PLAY_MP") != 0)
        return g_localize(result, key, pairs, count);
    auto* text = static_cast<std::string*>(g_localize(result, "EU4CP_MP_LOCKED_CONSOLE", nullptr, 0));
    if (*text == "EU4CP_MP_LOCKED_CONSOLE") { // not loaded: keep the game's text
        std::destroy_at(text);
        return g_localize(result, key, pairs, count);
    }
    const std::string_view why = Blocking(g_consoleCommand);
    const char* whyKey         = why.starts_with("reloads")                     ? "EU4CP_MP_WHY_RELOAD" :
                                 why.find("database") != std::string_view::npos ? "EU4CP_MP_WHY_DATABASE" :
                                                                                  "EU4CP_MP_WHY_UNCHECKED";
    alignas(std::string) unsigned char buffer[sizeof(std::string)];
    auto* whyText = static_cast<std::string*>(g_localize(buffer, whyKey, nullptr, 0));
    ReplaceAll(*text, "{CMD}", g_consoleCommand);
    ReplaceAll(*text, "{WHY}", *whyText);
    std::destroy_at(whyText);
    return result;
}

// A restart in one click: when only the console locks multiplayer, the Multiplayer button stays enabled (only for
// UpdateMultiplayerButton's check; the tooltip still explains the lock) and its click asks "Restart now?" in the game's
// confirm dialog, whose yes calls the game's own restart (CApplication::Restart with -skiplauncher, as vanilla's exit
// to menu does).
using AvailabilityFn          = int (*)(const void* view);
AvailabilityFn g_availability = nullptr;
const void* g_buttonSite      = nullptr; // return address of UpdateMultiplayerButton's availability call
using MultiPlayerFn           = void (*)(void* state);
MultiPlayerFn g_multiPlayer   = nullptr;
using ShowConfirmFn           = void* (*)(const std::string& title,
                                          const std::string& text,
                                          bool,
                                          const std::function<void()>& yes,
                                          const std::function<void()>& no);
ShowConfirmFn g_showConfirm   = nullptr;
using RestartFn               = void (*)(void* app, const std::vector<std::string>& arguments);
RestartFn g_restart           = nullptr;
using AppRefFn                = void* (*)();
AppRefFn g_appInstance        = nullptr;

bool OnlyConsoleLocks() {
    if (g_consoleBlockedBy.empty() || *g_blockMultiplayer)
        return false;
    auto* gs = static_cast<char*>(*g_gameState);
    return gs && *reinterpret_cast<int32_t*>(gs + g_lockOffset) == 1;
}

int AvailabilityDetour(const void* view) {
    const int r = g_availability(view);
    if (r != 0 && __builtin_return_address(0) == g_buttonSite && OnlyConsoleLocks())
        return 0;
    return r;
}

std::string Text(const char* key) {
    alignas(std::string) unsigned char buffer[sizeof(std::string)];
    auto* s         = static_cast<std::string*>(g_localize(buffer, key, nullptr, 0));
    std::string out = std::move(*s);
    std::destroy_at(s);
    return out;
}

void MultiPlayerDetour(void* state) {
    if (!OnlyConsoleLocks())
        return g_multiPlayer(state);
    std::string text = Text("EU4CP_MP_RESTART_TEXT");
    if (text == "EU4CP_MP_RESTART_TEXT")
        return; // our texts are not loaded: the button does nothing, as when greyed out
    ReplaceAll(text, "{CMD}", g_consoleCommand);
    log::Info("menu_no_restart: Multiplayer clicked; asking to restart (console command {})", g_consoleCommand);
    g_showConfirm(
        Text("EU4CP_MP_RESTART_TITLE"),
        text,
        true,
        [] {
            log::Info("menu_no_restart: restarting the game for multiplayer");
            g_restart(g_appInstance(), {std::string("-skiplauncher")});
        },
        [] {});
}

void ResetSwitches() {
    for (const auto& s : g_switches) {
        if (!s.address)
            continue;
        int32_t current = 0;
        if (s.size == 1) {
            int8_t b = 0;
            std::memcpy(&b, s.address, 1);
            current = static_cast<int32_t>(b); // NOLINT(bugprone-signed-char-misuse): a signed byte switch
        }
        else {
            std::memcpy(&current, s.address, 4);
        }
        if (current == s.startValue)
            continue;
        log::Info("menu_no_restart: {} reset ({} -> {})", s.name, current, s.startValue);
        if (s.size == 1) {
            const auto v = int8_t(s.startValue);
            std::memcpy(s.address, &v, 1);
        }
        else {
            std::memcpy(s.address, &s.startValue, 4);
        }
    }
}

// The AI's strength caches (one per thread, keyed by unit, province and rebel faction addresses) are emptied only at the
// end of each AI day (CGameState::DailyUpdateAI), so what was added after the old game's last AI day would be read by
// the next game at addresses its world may reuse. A fresh process starts with them empty.
using ClearCachesFn                 = void (*)();
ClearCachesFn g_clearStrengthCaches = nullptr;

void ResetGameDetour(void* app, bool arg) {
    ResetSwitches();
    RestoreDebugSwitches();
    auto* before               = static_cast<char*>(*g_gameState);
    const int32_t reasonBefore = before ? *reinterpret_cast<int32_t*>(before + g_lockOffset) : 0;
    g_resetGame(app, arg);
    g_clearStrengthCaches();
    auto* gs = static_cast<char*>(*g_gameState);
    if (!gs)
        return;
    auto& lock = *reinterpret_cast<int32_t*>(gs + g_lockOffset);
    if (reasonBefore == kLockNudge) {
        lock = kLockNudge;
        log::Info("menu_no_restart: multiplayer stays blocked (-nudge)");
        return;
    }
    if (!g_consoleBlockedBy.empty()) {
        if (lock)
            log::Info("menu_no_restart: multiplayer stays blocked (console command {})", g_consoleBlockedBy);
        return;
    }
    if (*g_blockMultiplayer) {
        if (lock)
            log::Info("menu_no_restart: multiplayer stays blocked (Random New World or custom nations were used)");
        return;
    }
    if (lock)
        log::Info("menu_no_restart: multiplayer available again without a restart");
    lock = 0;
}

using AppFn = void* (*)();
AppFn g_app = nullptr;
struct Offsets {
    int32_t session, server, pending, vUpdate, vCollect, vAsync;
} o{};

template<class T>
T& Field(void* object, int32_t offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
}
template<class Fn>
Fn Virtual(void* object, int32_t offset) {
    return *reinterpret_cast<Fn*>(*static_cast<char**>(object) + offset);
}

struct ListNode { // CList<CCommand*> node
    void* command;
    void* unused;
    ListNode* next;
};
struct List {
    ListNode* head;
    ListNode* tail;
    int32_t count;
};
struct CommandVector { // std::vector<CCommand*>
    void** begin;
    void** end;
    void** capacity;
};

void DeleteCommand(void* command) {
    Virtual<void (*)(void*)>(command, 8)(command);
} // deleting destructor

// Takes the commands out of a CList the server returned, as ProcessCommands does; returns how many.
int Drain(List* list, std::vector<void*>& out) {
    if (!list)
        return 0;
    int n = 0;
    for (ListNode* node = list->head; node;) {
        ListNode* next = node->next;
        out.push_back(node->command);
        std::free(node); // the game's operator delete
        node = next;
        ++n;
    }
    *list = {};
    return n;
}

// Puts the session where a fresh process has it before a save is loaded (see the top of the file).
void ForgetOldGame() {
    void* app     = g_app();
    void* session = app ? Field<void*>(app, o.session) : nullptr;
    if (!session)
        return;
    void* server = Field<void*>(session, o.server);
    std::vector<void*> received;
    if (server) {
        for (int round = 0; round < 8; ++round) {
            Virtual<void (*)(void*, bool)>(server, o.vUpdate)(server, false);
            int got = Drain(Virtual<List* (*)(void*)>(server, o.vCollect)(server), received);
            got += Drain(Virtual<List* (*)(void*)>(server, o.vAsync)(server), received);
            if (got == 0 && round >= 2)
                break;
        }
    }
    auto& pending = Field<CommandVector>(session, o.pending);
    int waiting   = 0;
    for (void** it = pending.begin; it != pending.end; ++it, ++waiting)
        DeleteCommand(*it);
    pending.end = pending.begin;
    for (void* command : received)
        DeleteCommand(command);
    log::Info("menu_no_restart: the old game's commands deleted: {} waiting, {} still arriving", waiting, received.size());
}

// What a fresh process has at the main menu besides the world (after Hamweard, hamweard#150, from EU4 Harmony):
// - the achievements manager is a singleton, so the last campaign's unlocked achievements and the list its loaded save
//   carried stay; a new campaign's start empties only its lists of possible ones, so its saves would carry them;
// - the cloud flag of the game state: an ironman start from the ironman screen and a cloud load set it, only a new
//   process clears it, and the ironman exit save reads it; a local ironman save started from the save list after a
//   cloud campaign would write its exit save to the cloud.
// - the Continue game save: CEU4Application::InitGame works it out once, at start-up (the save -continuelastsave named
//   in g_ContinueSave, else the newest save, by FindContinueSave), with the player tag that save must have; nothing
//   later changes it, so after a return Continue offered the save the process started with. The return does what
//   InitGame does: the tag back to "---", the info cleared, then the same choice of save.
using AccessFn              = void* (*)();
using AppFn2                = void (*)(void* app);
using SetContinueFn         = void (*)(void* app, const std::string& save);
AccessFn g_achievements     = nullptr;
AppFn2 g_findContinue       = nullptr;
SetContinueFn g_setContinue = nullptr;
AppFn2 g_clearBasicInfo = nullptr, g_clearHeaderInfo = nullptr;
const std::string* g_continueSave = nullptr;
int32_t g_achCompleted = 0, g_achLoaded = 0, g_cloudSave = 0, g_achTag = 0, g_continueInfo = 0;

// Returns the tag the Continue save's player has now.
std::string FindContinueSaveAgain(char* manager) {
    static const char kNoTag[8] = {'-', '-', '-', 0, 0, 0, 0, 0};
    std::memcpy(manager + g_achTag, kNoTag, sizeof kNoTag);
    if (void* app = g_app()) {
        if (auto* info = *reinterpret_cast<char**>(static_cast<char*>(app) + g_continueInfo)) {
            g_clearBasicInfo(info);
            g_clearHeaderInfo(info + 0x88);
        }
        if (!g_continueSave->empty())
            g_setContinue(app, *g_continueSave);
        else
            g_findContinue(app);
    }
    return {manager + g_achTag, strnlen(manager + g_achTag, 8)};
}

void ForgetCampaignState() {
    auto* manager = static_cast<char*>(g_achievements());
    auto clear    = [manager](int32_t offset) {
        auto* v      = reinterpret_cast<short**>(manager + offset); // std::vector<short>: begin, end, capacity
        const auto n = v[1] - v[0];
        v[1]         = v[0];
        return n;
    };
    const auto completed = clear(g_achCompleted);
    const auto loaded    = clear(g_achLoaded);
    bool cloud           = false;
    if (auto* gs = static_cast<char*>(*g_gameState)) {
        cloud           = gs[g_cloudSave] != 0;
        gs[g_cloudSave] = 0;
    }
    const std::string tag = FindContinueSaveAgain(manager);
    log::Info("menu_no_restart: forgot {} unlocked and {} loaded achievements{}; Continue: a save of \"{}\"",
              completed,
              loaded,
              cloud ? " and the cloud save flag" : "",
              tag);
}

void UpdateTIDetour(void* idler) {
    if (__builtin_return_address(0) == g_staleSite) {
        auto* gs = static_cast<char*>(*g_gameState);
        idler    = gs ? *reinterpret_cast<void**>(gs + g_ownerOffset) : nullptr;
        ++g_fixed;
        ForgetOldGame();
        ForgetCampaignState();
        log::Info("menu_no_restart: back in the main menu without a restart ({} so far)", g_fixed);
        if (!idler)
            return;
    }
    g_updateTI(idler);
}

} // namespace

bool Install(PatchContext& ctx) {
    auto* code                             = static_cast<unsigned char*>(ctx.game.Get(GameFn::CApplication_CanRestart));
    static const unsigned char kExpected[] = {0xb0, 0x01, 0xc3}; // mov $1,%al; ret
    if (std::memcmp(code, kExpected, sizeof(kExpected)) != 0) {
        log::Error("menu_no_restart: CApplication::CanRestart is not the expected `mov $1,%al; ret`; not patched");
        return false;
    }
    g_staleSite       = static_cast<const char*>(ctx.game.Get(GameFn::CInGameIdler_Idle)) +
                        ctx.game.Offset(GameField::CInGameIdler_Idle_UpdateTIReturn);
    g_gameState       = ctx.game.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_ownerOffset     = size_t(ctx.game.Offset(GameField::CGameState_GraphicsOwner));
    g_app             = reinterpret_cast<AppFn>(ctx.game.Get(GameFn::CApplication_AccessInstance));
    const auto& g     = ctx.game;
    o                 = {g.Offset(GameField::CEU4Application_Session),
                         g.Offset(GameField::CSession_Server),
                         g.Offset(GameField::CSession_Pending),
                         g.Offset(GameField::CServer_vUpdate),
                         g.Offset(GameField::CServer_vCollect),
                         g.Offset(GameField::CServer_vAsyncCommands)};
    g_achievements    = reinterpret_cast<AccessFn>(g.Get(GameFn::CAchievementsManager_AccessInstance));
    g_achCompleted    = g.Offset(GameField::CAchievementsManager_Completed);
    g_achLoaded       = g.Offset(GameField::CAchievementsManager_LastLoaded);
    g_cloudSave       = g.Offset(GameField::CCurrentGameState_CloudSave);
    g_achTag          = g.Offset(GameField::CAchievementsManager_ExpectedTag);
    g_continueInfo    = g.Offset(GameField::CEU4Application_ContinueInfo);
    g_findContinue    = reinterpret_cast<AppFn2>(g.Get(GameFn::CEU4Application_FindContinueSave));
    g_setContinue     = reinterpret_cast<SetContinueFn>(g.Get(GameFn::CEU4Application_SetNewContinueSave));
    g_clearBasicInfo  = reinterpret_cast<AppFn2>(g.Get(GameFn::CBasicSaveInfo_Clear));
    g_clearHeaderInfo = reinterpret_cast<AppFn2>(g.Get(GameFn::CSaveHeaderInfo_Clear));
    g_continueSave    = g.As<std::string>(GameVar::g_ContinueSave);
    ctx.hooks.Add(ctx.game.Get(GameFn::CEU3Idler_UpdateTI), &UpdateTIDetour, &g_updateTI, "CEU3Idler::UpdateTI");
    g_blockMultiplayer = g.As<bool>(GameVar::g_bBlockMultiplayer);
    g_lockOffset       = size_t(g.Offset(GameField::CGameState_MultiplayerLock));
    ctx.hooks.Add(g.Get(GameFn::CEU4Application_ResetGame), &ResetGameDetour, &g_resetGame, "CEU4Application::ResetGame");
    ctx.hooks.Add(g.Get(GameFn::PdxLocalizeAndReplace), &LocalizeDetour, &g_localize, "PdxLocalizeAndReplace");
    g_buttonSite = static_cast<const char*>(g.Get(GameFn::CFrontEndState_UpdateMultiplayerButton)) +
                   g.Offset(GameField::UpdateMultiplayerButton_AvailabilityReturn);
    {
        const auto* r = static_cast<const uint8_t*>(g_buttonSite);
        int32_t rel   = 0;
        std::memcpy(&rel, r - 4, 4);
        if (r[-5] != 0xe8 || r + rel != g.Get(GameFn::CFrontEndView_GetMultiplayerAvailability)) {
            log::Error(
                "menu_no_restart: UpdateMultiplayerButton does not call GetMultiplayerAvailability where expected; not patched");
            return false;
        }
    }
    g_showConfirm = reinterpret_cast<ShowConfirmFn>(g.Get(GameFn::NDialog_ShowConfirm));
    g_restart     = reinterpret_cast<RestartFn>(g.Get(GameFn::CApplication_Restart));
    g_appInstance = reinterpret_cast<AppRefFn>(g.Get(GameFn::CApplication_AccessInstance));
    ctx.hooks.Add(g.Get(GameFn::CFrontEndView_GetMultiplayerAvailability),
                  &AvailabilityDetour,
                  &g_availability,
                  "CFrontEndView::GetMultiplayerAvailability");
    ctx.hooks.Add(g.Get(GameFn::CFrontEndState_MultiPlayer), &MultiPlayerDetour, &g_multiPlayer, "CFrontEndState::MultiPlayer");
    ctx.hooks.Add(g.Get(GameFn::CConsoleCmdManager_Execute),
                  &ConsoleExecuteDetour,
                  &g_consoleExecute,
                  "CConsoleCmdManager::Execute");
    g_clearStrengthCaches = reinterpret_cast<ClearCachesFn>(g.Get(GameFn::CStrengthFactorCacheManager_ClearCaches));
    g_switches[0]         = {g.As<char>(GameVar::g_bInfiniteCombat), 1, 0, "infinite_combat"};
    g_switches[1]         = {g.As<char>(GameVar::g_bInstantBuild), 1, 0, "the tutorial's instant buildings"};
    g_switches[2]         = {g.As<char>(GameVar::g_bInstantColonyBuild), 1, 0, "the tutorial's instant colonies"};
    g_switches[3]         = {g.As<char>(GameVar::g_nRunYear), 4, 0, "run_year"};
    g_switches[4]         = {g.As<char>(GameVar::nFixedDice), 4, -1, "fixed_dice"};
    g_switches[5]         = {g.As<char>(GameVar::s_bDisableDLC), 1, 0, "disable_dlc"};
    size_t k              = 0;
    if (g.Has(GameVar::g_bEnableFrameSmoothLogging))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bEnableFrameSmoothLogging), 1, {}, "smoothframelog"};
    if (g.Has(GameVar::g_bShowDebugModifierView))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bShowDebugModifierView), 1, {}, "modifiers_debug"};
    if (g.Has(GameVar::g_nForceSpriteLevel))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_nForceSpriteLevel), 4, {}, "spritelevel"};
    if (g.Has(GameVar::g_bEnableDebugDraw))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bEnableDebugDraw), 1, {}, "collision"};
    if (g.Has(GameVar::g_bAssertsEnabled))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bAssertsEnabled), 1, {}, "debug_assert"};
    if (g.Has(GameVar::g_bFrameSmoothing))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bFrameSmoothing), 1, {}, "debug_smooth"};
    if (g.Has(GameVar::g_bNoGUI))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bNoGUI), 1, {}, "debug_nogui"};
    if (g.Has(GameVar::g_pShowDebugBudgetAI))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_pShowDebugBudgetAI), 8, {}, "debug_ai_budget"};
    if (g.Has(GameVar::g_bDebugGuiBounds))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bDebugGuiBounds), 1, {}, "guibounds"};
    if (g.Has(GameVar::g_bEnableGameController))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bEnableGameController), 1, {}, "enable_game_controller"};
    if (g.Has(GameVar::g_bCrownLandLogTag))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bCrownLandLogTag), 8, {}, "debug_crownland"};
    if (g.Has(GameVar::g_BudgetingLogTag))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_BudgetingLogTag), 8, {}, "debug_budgettag"};
    if (g.Has(GameVar::g_bLogAllBudgets))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bLogAllBudgets), 1, {}, "debug_budgetall"};
    if (g.Has(GameVar::g_bAddToHistory))
        g_debugSwitches[k++] = {g.As<char>(GameVar::g_bAddToHistory), 1, {}, "run_commands"};
    // Last, once the fixes are ready: without them the in-process path crashes.
    if (!ctx.hooks.Ok())
        return false;
    const unsigned char falseByte = 0x00;
    if (!platform::PatchCode(code + 1, &falseByte, 1)) {
        log::Error("menu_no_restart: cannot write CApplication::CanRestart");
        return false;
    }
    log::Info("menu_no_restart: exit to menu stays in this process (CApplication::CanRestart returns false)");
    return true;
}

} // namespace eu4cp::menu_no_restart
