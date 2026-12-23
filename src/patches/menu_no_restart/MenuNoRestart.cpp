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
// the null ruler, heir and consort to what the first main menu had, and the AI's strength caches are emptied.
//
// tools/test/menu_roundtrip.sh checks the result: with the game's fixed random seed (-seed=N), a save continued after an
// in-process return to the menu and run for N days must be the same as the save run for N days in a fresh process
// (it is, apart from the save's id and campaign_length, the real time played). Six exits in one process add about
// 9 MB of memory each.

#include <atomic>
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
#include "core/Session.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::menu_no_restart {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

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

// CConsoleCmdManager::Execute returns its result object by value. Linux: the caller passes the result's address first
// (rdi), then the manager (rsi) and the command's words (rdx). Windows (an MSVC member function): the manager, then
// the result, then the words. Both give the result's address back.
#ifdef _WIN32
using ConsoleExecuteFn = void* (*)(void* manager, void* result, const void* args);
#else
using ConsoleExecuteFn = void* (*)(void* result, void* manager, const void* args);
#endif
ConsoleExecuteFn g_consoleExecute = nullptr;

// Every console command goes through here (console window, run files, variables, run_year). The words are an array
// of CString (begin, end); the result holds the reply text at +8.
void OnConsoleCommand(void* result, const void* args) {
    const auto* words = static_cast<const game::GameString* const*>(args);
    if (words[0] == words[1] || !g_consoleBlockedBy.empty())
        return;
    const std::string reply = reinterpret_cast<const game::GameString*>(static_cast<char*>(result) + 8)->Text();
    if (reply.find("only for developers") != std::string::npos || reply.starts_with("Command not found"))
        return;
    std::string name = words[0]->Text();
    for (char& c : name)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    const std::string_view why = Blocking(name);
    if (why.empty())
        return;
    g_consoleBlockedBy = name + ": " + std::string(why);
    g_consoleCommand   = name;
    if (On()) // noted in any case: the patch may be switched on later
        log::Info("menu_no_restart: console command {}; multiplayer will need a restart", g_consoleBlockedBy);
}

#ifdef _WIN32
void* ConsoleExecuteDetour(void* manager, void* result, const void* args) {
    if (!g_debugSaved)
        SaveDebugSwitches();
    void* r = g_consoleExecute(manager, result, args);
    OnConsoleCommand(result, args);
    return r;
}
#else
void* ConsoleExecuteDetour(void* result, void* manager, const void* args) {
    if (!g_debugSaved)
        SaveDebugSwitches();
    void* r = g_consoleExecute(result, manager, args);
    OnConsoleCommand(result, args);
    return r;
}
#endif

// The main menu's tooltip on the greyed-out Multiplayer button (CFrontEnd::GetCurrentTooltip) is the game's
// MUST_RESTART_TO_PLAY_MP ("... because you entered the singleplayer screen ..."). When the console is why, the tooltip
// says so instead: EU4CP_MP_LOCKED_CONSOLE with {CMD} (the command) and {WHY} (one of the EU4CP_MP_WHY_* texts). Our
// texts come from the settings menu's localisation folder; without it the game's own text stays.
using LocalizeFn      = void* (*)(game::GameString* result, const char* key, const void* pairs, int count);
LocalizeFn g_localize = nullptr;

void ReplaceAll(std::string& s, std::string_view from, std::string_view to) {
    for (size_t i = s.find(from); i != std::string::npos; i = s.find(from, i + to.size()))
        s.replace(i, from.size(), to);
}

std::string Text(const char* key) {
    game::GameString text{};
    g_localize(&text, key, nullptr, 0);
    std::string out = text.Text();
    text.Free();
    return out;
}

void* LocalizeDetour(game::GameString* result, const char* key, const void* pairs, int count) {
    if (g_consoleBlockedBy.empty() || !On() || !key || key[0] != 'M' || std::strcmp(key, "MUST_RESTART_TO_PLAY_MP") != 0)
        return g_localize(result, key, pairs, count);
    std::string text = Text("EU4CP_MP_LOCKED_CONSOLE");
    if (text == "EU4CP_MP_LOCKED_CONSOLE") // not loaded: keep the game's text
        return g_localize(result, key, pairs, count);
    const std::string_view why = Blocking(g_consoleCommand);
    const char* whyKey         = why.starts_with("reloads")                     ? "EU4CP_MP_WHY_RELOAD" :
                                 why.find("database") != std::string_view::npos ? "EU4CP_MP_WHY_DATABASE" :
                                                                                  "EU4CP_MP_WHY_UNCHECKED";
    ReplaceAll(text, "{CMD}", g_consoleCommand);
    ReplaceAll(text, "{WHY}", Text(whyKey));
    std::memset(static_cast<void*>(result), 0, sizeof(game::GameString)); // the caller's raw space for the result
#ifndef _WIN32
    result->data = result->inline_;
#else
    result->capacity = 15;
#endif
    result->Assign(text);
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
using ShowConfirmFn           = void* (*)(const game::GameName& title,
                                          const game::GameName& text,
                                          bool,
                                          const game::GameCallback& yes,
                                          const game::GameCallback& no);
ShowConfirmFn g_showConfirm   = nullptr;
using RestartFn               = void (*)(void* app, const void* arguments); // const CArray<CString>&
RestartFn g_restart           = nullptr;
using AppRefFn                = void* (*)();
AppRefFn g_appInstance        = nullptr;
void** g_appPointer           = nullptr; // Windows (AccessInstance inlined there): the application's pointer

void* App() {
#ifdef _WIN32
    return *g_appPointer;
#else
    return g_appInstance();
#endif
}

void RestartForMultiplayer() {
    log::Info("menu_no_restart: restarting the game for multiplayer");
    const game::GameName arg(std::string("-skiplauncher"));          // short: held in the string itself on Windows
    const game::GameName* arguments[3] = {&arg, &arg + 1, &arg + 1}; // a vector of one CString: begin, end, capacity
    if (void* app = App())
        g_restart(app, arguments);
}
void Nothing() {}

bool OnlyConsoleLocks() {
    if (!On() || g_consoleBlockedBy.empty() || *g_blockMultiplayer)
        return false;
    auto* gs = static_cast<char*>(*g_gameState);
    return gs && *reinterpret_cast<int32_t*>(gs + g_lockOffset) == 1;
}

// The ruler, heir and consort of a country that has none: three objects the game makes once per process, on first use,
// and never resets. Effects on such a country write into them (set_heir_culture on a country without an heir sets the
// null heir's culture, for every country without one), so a campaign after a return would start with what the last
// one wrote (found by Hamweard: a mod's event left a culture in the null heir, and the next campaign went another way
// than a fresh start). Each is kept as the main menu sees it before the process's first world reset (any campaign ends
// with one before the menu shows again) and put back after every reset: religion, culture, dynasty, and no flags. The
// objects stay where they are, as the game compares characters with them.
struct NullCharacter {
    const char* name = "";
    void** global    = nullptr;
    char* object     = nullptr; // as kept
    void* religion   = nullptr;
    void* culture    = nullptr;
    void* dynasty    = nullptr;
};
NullCharacter g_nullCharacters[3] = {{"ruler"}, {"heir"}, {"consort"}};
struct CharacterOffsets {
    int32_t religion, culture, dynasty, flags;
} g_character{};
void (*g_clearFlags)(void* flags) = nullptr;
bool g_resetSeen                  = false;
constexpr int32_t kFlagsBegin = 0x10, kFlagsEnd = 0x18; // CIntegerFlags::_Flags, a CArray<short> (both builds)

// NOLINTNEXTLINE(readability-non-const-parameter): the caller writes through the reference
void*& Pointer(char* object, int32_t offset) {
    return *reinterpret_cast<void**>(object + offset);
}

void KeepNullCharacters() {
    for (auto& c : g_nullCharacters) {
        auto* o = static_cast<char*>(*c.global);
        if (c.object || !o)
            continue;
        c.object   = o;
        c.religion = Pointer(o, g_character.religion);
        c.culture  = Pointer(o, g_character.culture);
        c.dynasty  = Pointer(o, g_character.dynasty);
        if (On())
            log::Info("menu_no_restart: null {} kept", c.name);
    }
}

void RestoreNullCharacters() {
    for (auto& c : g_nullCharacters) {
        auto* o = static_cast<char*>(*c.global);
        if (!o)
            continue;
        if (o != c.object) {
            log::Warn("menu_no_restart: null {} not put back: {}",
                      c.name,
                      c.object ? "not the object the main menu had" : "the game made it only after the first menu");
            continue;
        }
        char* flags        = o + g_character.flags;
        const auto* begin  = static_cast<const char*>(Pointer(flags, kFlagsBegin));
        const auto* end    = static_cast<const char*>(Pointer(flags, kFlagsEnd));
        const auto nFlags  = size_t(end - begin) / sizeof(int16_t);
        const bool changed = Pointer(o, g_character.religion) != c.religion || Pointer(o, g_character.culture) != c.culture ||
                             Pointer(o, g_character.dynasty) != c.dynasty || nFlags != 0;
        if (!changed)
            continue;
        log::Info("menu_no_restart: null {} put back ({}{}{}{} flags cleared)",
                  c.name,
                  Pointer(o, g_character.religion) != c.religion ? "religion, " : "",
                  Pointer(o, g_character.culture) != c.culture ? "culture, " : "",
                  Pointer(o, g_character.dynasty) != c.dynasty ? "dynasty, " : "",
                  nFlags);
        Pointer(o, g_character.religion) = c.religion;
        Pointer(o, g_character.culture)  = c.culture;
        Pointer(o, g_character.dynasty)  = c.dynasty;
        g_clearFlags(flags);
    }
}

int AvailabilityDetour(const void* view) {
    if (!g_resetSeen)
        KeepNullCharacters();
    const int r = g_availability(view);
    if (r != 0 && __builtin_return_address(0) == g_buttonSite && OnlyConsoleLocks())
        return 0;
    return r;
}

void MultiPlayerDetour(void* state) {
    if (!OnlyConsoleLocks())
        return g_multiPlayer(state);
    std::string text = Text("EU4CP_MP_RESTART_TEXT");
    if (text == "EU4CP_MP_RESTART_TEXT")
        return; // our texts are not loaded: the button does nothing, as when greyed out
    ReplaceAll(text, "{CMD}", g_consoleCommand);
    log::Info("menu_no_restart: Multiplayer clicked; asking to restart (console command {})", g_consoleCommand);
    const std::string title = Text("EU4CP_MP_RESTART_TITLE");
    const game::GameCallback yes(&RestartForMultiplayer), no(&Nothing);
    g_showConfirm(game::GameName(title), game::GameName(text), true, yes, no);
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

#ifdef _WIN32
// CStrengthFactorCacheManager::ClearCaches is inlined here (in CGameState::DailyUpdateAI): under the list's mutex, each
// cache's three hash maps (by unit +0x8, province +0x48, rebel faction +0x88) cleared. The list: data, size.
struct StrengthCaches {
    void** mutex                      = nullptr; // the mutex pointer
    void*** data                      = nullptr; // &list.data
    int32_t* size                     = nullptr; // &list.size
    int (*lock)(void*)                = nullptr;
    int (*unlock)(void*)              = nullptr;
    void (*clearUnits)(void* map)     = nullptr;
    void (*clearProvinces)(void* map) = nullptr; // also the rebel factions' (folded)
} g_caches;

void ClearStrengthCachesWindows() {
    void* mutex = *g_caches.mutex;
    if (!mutex) // made with the first cache: none was asked for
        return;
    if (g_caches.lock(mutex) != 0) {
        log::Warn("menu_no_restart: the AI strength caches' mutex could not be locked; not cleared");
        return;
    }
    void** caches = *g_caches.data;
    for (int32_t i = 0; caches && i < *g_caches.size; ++i) {
        auto* cache = static_cast<char*>(caches[i]);
        if (!cache)
            continue;
        g_caches.clearUnits(cache + 0x8);
        g_caches.clearProvinces(cache + 0x48);
        g_caches.clearProvinces(cache + 0x88);
    }
    g_caches.unlock(mutex);
}
#endif

void ClearStrengthCaches() {
#ifdef _WIN32
    ClearStrengthCachesWindows();
#else
    g_clearStrengthCaches();
#endif
}

void ResetGameDetour(void* app, bool arg) {
    if (!On()) {
        g_resetGame(app, arg);
        g_resetSeen = true;
        return;
    }
    ResetSwitches();
    RestoreDebugSwitches();
    auto* before               = static_cast<char*>(*g_gameState);
    const int32_t reasonBefore = before ? *reinterpret_cast<int32_t*>(before + g_lockOffset) : 0;
    g_resetGame(app, arg);
    g_resetSeen = true;
    RestoreNullCharacters();
    ClearStrengthCaches();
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
#ifndef _WIN32
unsigned char* g_canRestart = nullptr; // the value CApplication::CanRestart returns, in its code
#endif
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

// The command's deleting destructor: Itanium slot 1; MSVC slot 0, the scalar deleting destructor with flags 1.
void DeleteCommand(void* command) {
#ifdef _WIN32
    Virtual<void* (*)(void*, unsigned)>(command, 0)(command, 1);
#else
    Virtual<void (*)(void*)>(command, 8)(command);
#endif
}

// Takes the commands out of a CList the server returned, as ProcessCommands does; returns how many.
int Drain(List* list, std::vector<void*>& out) {
    if (!list)
        return 0;
    int n = 0;
    for (ListNode* node = list->head; node;) {
        ListNode* next = node->next;
        out.push_back(node->command);
        game::Deallocate(node, sizeof(ListNode)); // the game's operator delete
        node = next;
        ++n;
    }
    *list = {};
    return n;
}

// Puts the session where a fresh process has it before a save is loaded (see the top of the file).
void ForgetOldGame(void* app) {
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
using SetContinueFn         = void (*)(void* app, const game::GameString* save); // const CString&
AccessFn g_achievements     = nullptr;
AppFn2 g_findContinue       = nullptr;
SetContinueFn g_setContinue = nullptr;
AppFn2 g_clearBasicInfo = nullptr, g_clearHeaderInfo = nullptr;
const game::GameString* g_continueSave = nullptr;

// CBasicSaveInfo::Clear (inlined on Windows): not valid, its three names emptied in place, not a directory.
void ClearBasicSaveInfo(char* info) {
#ifdef _WIN32
    info[0x81] = 0;
    for (int offset : {0, 0x20, 0x40}) { // CString::Clear: the size 0, the buffer kept
        auto* name                         = reinterpret_cast<game::GameString*>(info + offset);
        name->size                         = 0;
        const_cast<char*>(name->Data())[0] = 0;
    }
    info[0x80] = 0;
#else
    g_clearBasicInfo(info);
#endif
}
int32_t g_achCompleted = 0, g_achLoaded = 0, g_cloudSave = 0, g_achTag = 0, g_continueInfo = 0;

// Returns the tag the Continue save's player has now.
std::string FindContinueSaveAgain(char* manager) {
    static const char kNoTag[8] = {'-', '-', '-', 0, 0, 0, 0, 0};
    std::memcpy(manager + g_achTag, kNoTag, sizeof kNoTag);
    if (void* app = App()) {
        if (auto* info = *reinterpret_cast<char**>(static_cast<char*>(app) + g_continueInfo)) {
            ClearBasicSaveInfo(info);
            g_clearHeaderInfo(info + 0x88);
        }
        if (g_continueSave->size != 0)
            g_setContinue(app, g_continueSave);
        else
            g_findContinue(app);
    }
    return {manager + g_achTag, strnlen(manager + g_achTag, 8)};
}

void ForgetCampaignState() {
    session::EndGame();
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
        ForgetOldGame(g_app());
        ForgetCampaignState();
        log::Info("menu_no_restart: back in the main menu without a restart ({} so far)", g_fixed);
        if (!idler)
            return;
    }
    g_updateTI(idler);
}

#ifdef _WIN32
// ---- Windows: the in-process exit, which this build does not have -----------------------------------------------
//
// The Windows build was compiled with the restart only: CInGameIdler::Idle's Exit to Menu runs NiceMultiplayerExit and
// HandleIronmanSave, then CApplication::Restart(app, {"-skiplauncher"}), which only sets the quit and restart flags
// (app+0x83, +0x84); CanRestart and the in-process branch are gone. The patch hooks Restart: called from that one place
// (its return address) in single player, it runs the steps of the Linux build's in-process branch instead and returns
// without the flags, and Idle goes on as it does on Linux after that branch. Each step is the game's own function where
// this build has it; where it is inlined here, the patch does what the Linux function does (named on each step). In a
// multiplayer game the restart stays.
namespace win {

struct Functions {
    void (*restart)(void* app, const void* args);
    void (*telemetry)(void* idler, bool, bool);
    void (*hideViews)(void* idler);
    void (*alertDestructor)(void* alerts);
    void (*musicStop)();
    void (*setBusy)(bool busy);
    void (*createLoadScreen)(void* graphics, void* gui, bool);
    void (*showLoadscreen)();
    void (*renderLoadScreen)(void* app, const game::GameString& text, bool, bool);
    void (*setGameStarted)(void* gameState, bool started);
    bool (*isRandomNewWorld)(const void* gameState);
    void (*setRandomNewWorld)(void* gameState, bool on);
    void (*setSeed)(void* randomize, int seed);
    bool (*restoreMap)(void* randomize, bool);
    void (*updateUsedProvinces)(void* gameState);
    void (*resetGamestate)(void* idler, bool);
    void* (*frontEnd)(void* memory, void* graphics, void* gui, void* app);
    void (*setIdler)(void* app, void** idler, bool);
    void (*removeLines)(void* minimap);
    void (*updateTI)(void* idler);
    void (*localize)(game::GameString* out, const char* key, const void* pairs, int count);
    void (*back)(void* setup);
    void (*clearCustomCountries)();
} f{};

struct Offsets {
    int32_t appIdler, idlerApp, idlerGui, alerts, alertsSize, warOverview, minimapPanel, minimap, warList, graphics, tutorial,
        session, sessionDummy, quitFlags, appMap, appGraphics, appGui, provinces, provinceSize, mapIcons, randomize, worldSeed,
        seed, frontEndSize, viewState, guiObjects, vKillObject, vOnKillAll;
} o{};

const void* g_exitSite = nullptr; // return address of Idle's Restart call
void** g_buttonMenu    = nullptr; // &CButtonMenu::_pMainButtonMenu

// MSVC: slot 0 is the scalar deleting destructor; flags 1 frees the object.
void DeleteObject(void* object) {
    Virtual<void* (*)(void*, unsigned)>(object, 0)(object, 1);
}

// CGui::KillAll (inlined here): every object's KillObject, the list read again each time, then OnKillAll.
void KillAll(void* gui) {
    for (size_t i = 0;; ++i) {
        auto* const* begin = Field<void* const*>(gui, o.guiObjects);
        auto* const* end   = Field<void* const*>(gui, o.guiObjects + 8);
        if (begin + i >= end)
            break;
        Virtual<void (*)(void*)>(begin[i], o.vKillObject)(begin[i]);
    }
    Virtual<void (*)(void*)>(gui, o.vOnKillAll)(gui);
}

// CEU3GraphicalMap::PurgeMapIconWindows (inlined here): each province's map icons forgotten.
void PurgeMapIcons(void* map) {
    auto* provinces         = Field<char*>(map, o.provinces);
    const int32_t n         = Field<int32_t>(map, o.provinces + 12);
    constexpr size_t kIcons = 59 * sizeof(void*);
    for (int32_t i = 0; provinces && i < n; ++i)
        std::memset(provinces + size_t(i) * size_t(o.provinceSize) + o.mapIcons, 0, kIcons);
}

void RestoreRandomNewWorld(void* gameState);

void InProcessExit(void* idler) {
    void* app       = Field<void*>(idler, o.idlerApp);
    void* gui       = Field<void*>(idler, o.idlerGui);
    void* gameState = *g_gameState;
    f.telemetry(idler, false, false);
    f.hideViews(idler);
    if (void*& alerts = Field<void*>(idler, o.alerts)) {
        f.alertDestructor(alerts);
        game::Deallocate(alerts, size_t(o.alertsSize));
        alerts = nullptr;
    }
    f.musicStop();
    if (void*& overview = Field<void*>(idler, o.warOverview)) {
        DeleteObject(overview);
        overview = nullptr;
    }
    KillAll(gui);
    // CButtonMenu::Reset deletes the main button menu; its destructor is inlined here, and the game makes a new menu
    // when the pointer is null (CGui::HandleMouseEvent), so the old one is only let go.
    *g_buttonMenu = nullptr;
    if (void* panel = Field<void*>(idler, o.minimapPanel)) // CMinimapPanel::OnQuit
        if (void* minimap = Field<void*>(panel, o.minimap))
            f.removeLines(minimap);
    if (void* map = Field<void*>(app, o.appMap))
        PurgeMapIcons(map);
    f.setBusy(true);
    f.createLoadScreen(Field<void*>(app, o.appGraphics), Field<void*>(app, o.appGui), true); // CreateLoadScreenIfAllowed
    f.showLoadscreen();
    game::GameString text{};
    f.localize(&text, "RESETTING_GAMESTATE", nullptr, 0);
    f.renderLoadScreen(app, text, false, true);
    text.Free();
    Field<void*>(idler, o.warList) = nullptr;
    if (gameState) {
        f.setGameStarted(gameState, false);
        RestoreRandomNewWorld(gameState);
    }
    f.resetGamestate(idler, false);
    void* menu = game::Allocate(size_t(o.frontEndSize));
    f.frontEnd(menu, Field<void*>(idler, o.graphics), gui, app);
    if (Field<void*>(idler, o.tutorial)) // CFrontEnd::SetState(5), inlined here
        Field<int32_t>(menu, o.viewState) = 5;
    f.setIdler(app, &menu, false); // takes the idler (MSVC: the callee owns a by-value argument)
    f.setBusy(false);
    f.updateTI(idler); // as Linux: the map's texts marked for an update (the old idler lives until Idle returns)
    ForgetOldGame(app);
}

// The Random New World map put back, as the Linux exit does before its reset (the seed set again first).
void RestoreRandomNewWorld(void* gameState) {
    if (!gameState || !f.isRandomNewWorld(gameState))
        return;
    void* randomize = Field<void*>(gameState, o.randomize);
    f.setSeed(randomize, Field<int32_t>(randomize, o.seed));
    Field<int32_t>(gameState, o.worldSeed) = Field<int32_t>(randomize, o.seed);
    f.setRandomNewWorld(gameState, false);
    f.restoreMap(Field<void*>(gameState, o.randomize), true);
    f.updateUsedProvinces(gameState);
}

// CGameSetup::Back (leaving the setup screen for the main menu): the Linux build has an in-process branch, this one
// only the restart (inlined: both flags set). In single player the patch takes the flags back and does what that branch
// does in single player: the lobby's custom nations forgotten (CustomCountryManager::Clear) and a new main menu; like it,
// no world reset (a reset here, inside Back, made the next start crash in CGameSetup::DoStart). A multiplayer lobby
// restarts.
void BackDetour(void* setup) {
    f.back(setup);
    void* app = App();
    if (!app || !On())
        return;
    auto& flags = Field<uint16_t>(app, o.quitFlags);
    if (flags != 0x0101)
        return;
    void* session = Field<void*>(app, o.session);
    if (session && !Field<uint8_t>(session, o.sessionDummy)) {
        log::Info("menu_no_restart: Back in a multiplayer lobby: the game restarts");
        return;
    }
    flags = 0;
    f.clearCustomCountries();
    void* menu = game::Allocate(size_t(o.frontEndSize));
    f.frontEnd(menu, Field<void*>(app, o.appGraphics), Field<void*>(app, o.appGui), app);
    f.setIdler(app, &menu, false);
    ++g_fixed;
    log::Info("menu_no_restart: Back to the main menu without a restart ({} so far)", g_fixed);
}

void RestartDetour(void* app, const void* args) {
    if (!On() || __builtin_return_address(0) != g_exitSite || session::Current() == session::Kind::Multi)
        return f.restart(app, args);
    void* idler = Field<void*>(app, o.appIdler);
    if (!idler)
        return f.restart(app, args);
    InProcessExit(idler);
    ForgetCampaignState();
    ++g_fixed;
    log::Info("menu_no_restart: back in the main menu without a restart ({} so far)", g_fixed);
}

bool Install(PatchContext& ctx) {
    const auto& g      = ctx.game;
    f.telemetry        = reinterpret_cast<decltype(f.telemetry)>(g.Get(GameFn::CInGameIdler_SendSessionOverTelemetryEvent));
    f.hideViews        = reinterpret_cast<decltype(f.hideViews)>(g.Get(GameFn::CInGameIdler_HideViews));
    f.alertDestructor  = reinterpret_cast<decltype(f.alertDestructor)>(g.Get(GameFn::CAlertManager_Destructor));
    f.musicStop        = reinterpret_cast<decltype(f.musicStop)>(g.Get(GameFn::EU4MusicStop));
    f.setBusy          = reinterpret_cast<decltype(f.setBusy)>(g.Get(GameFn::NBusyCursor_SetBusy));
    f.createLoadScreen = reinterpret_cast<decltype(f.createLoadScreen)>(g.Get(GameFn::CreateLoadScreen));
    f.showLoadscreen   = reinterpret_cast<decltype(f.showLoadscreen)>(g.Get(GameFn::ShowLoadscreenWindow));
    f.renderLoadScreen = reinterpret_cast<decltype(f.renderLoadScreen)>(g.Get(GameFn::CEU4Application_RenderLoadScreenIfAllowed));
    f.setGameStarted   = reinterpret_cast<decltype(f.setGameStarted)>(g.Get(GameFn::CCurrentGameState_SetGameStarted));
    f.isRandomNewWorld = reinterpret_cast<decltype(f.isRandomNewWorld)>(g.Get(GameFn::CGameState_IsRandomNewWorld));
    f.setRandomNewWorld   = reinterpret_cast<decltype(f.setRandomNewWorld)>(g.Get(GameFn::CGameState_SetRandomNewWorld));
    f.setSeed             = reinterpret_cast<decltype(f.setSeed)>(g.Get(GameFn::CMapRandomize_SetSeed));
    f.restoreMap          = reinterpret_cast<decltype(f.restoreMap)>(g.Get(GameFn::CMapRandomize_Restore));
    f.updateUsedProvinces = reinterpret_cast<decltype(f.updateUsedProvinces)>(g.Get(GameFn::CGameState_UpdateUsedProvinces));
    f.resetGamestate      = reinterpret_cast<decltype(f.resetGamestate)>(g.Get(GameFn::CInGameIdler_ResetGamestate));
    f.frontEnd            = reinterpret_cast<decltype(f.frontEnd)>(g.Get(GameFn::CFrontEnd_Ctor));
    f.setIdler            = reinterpret_cast<decltype(f.setIdler)>(g.Get(GameFn::CApplication_SetIdler));
    f.removeLines         = reinterpret_cast<decltype(f.removeLines)>(g.Get(GameFn::CEU3Minimap_RemoveLines));
    f.updateTI            = reinterpret_cast<decltype(f.updateTI)>(g.Get(GameFn::CEU3Idler_UpdateTI));
    f.localize            = reinterpret_cast<decltype(f.localize)>(g.Get(GameFn::PdxLocalizeAndReplace));
    o                     = {g.Offset(GameField::CApplication_Idler),
                             g.Offset(GameField::CEU3Idler_App),
                             g.Offset(GameField::CEU3Idler_Gui),
                             g.Offset(GameField::CInGameIdler_AlertManager),
                             g.Offset(GameField::CAlertManager_Size),
                             g.Offset(GameField::CInGameIdler_WarOverview),
                             g.Offset(GameField::CInGameIdler_MinimapPanel),
                             g.Offset(GameField::CMinimapPanel_Minimap),
                             g.Offset(GameField::CInGameIdler_WarList),
                             g.Offset(GameField::CInGameIdler_Graphics),
                             g.Offset(GameField::CInGameIdler_Tutorial),
                             g.Offset(GameField::CEU4Application_Session),
                             g.Offset(GameField::CSession_IsDummy),
                             g.Offset(GameField::CApplication_QuitFlags),
                             g.Offset(GameField::CEU4Application_Map),
                             g.Offset(GameField::CEU4Application_Graphics),
                             g.Offset(GameField::CEU4Application_Gui),
                             g.Offset(GameField::CEU3GraphicalMap_ProvinceGraphics),
                             g.Offset(GameField::CProvinceGraphics_Size),
                             g.Offset(GameField::CProvinceGraphics_MapIcons),
                             g.Offset(GameField::CGameState_MapRandomize),
                             g.Offset(GameField::CGameState_RandomWorldSeed),
                             g.Offset(GameField::CMapRandomize_Seed),
                             g.Offset(GameField::CFrontEnd_Size),
                             g.Offset(GameField::CFrontEnd_ViewState),
                             g.Offset(GameField::CGui_Objects),
                             g.Offset(GameField::CGuiObject_vKillObject),
                             g.Offset(GameField::CGui_vOnKillAll)};
    menu_no_restart::o    = {g.Offset(GameField::CEU4Application_Session),
                             g.Offset(GameField::CSession_Server),
                             g.Offset(GameField::CSession_Pending),
                             g.Offset(GameField::CServer_vUpdate),
                             g.Offset(GameField::CServer_vCollect),
                             g.Offset(GameField::CServer_vAsyncCommands)};
    g_gameState           = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_appPointer          = g.As<void*>(GameVar::CApplication_pInstance);
    g_buttonMenu          = g.As<void*>(GameVar::CButtonMenu_pMainButtonMenu);
    g_exitSite =
        static_cast<const char*>(g.Get(GameFn::CInGameIdler_Idle)) + g.Offset(GameField::CInGameIdler_Idle_RestartReturn);
    if (!game::BindHeap(g))
        return false;
    { // the call there must be Restart's, or this is another build
        const auto* r = static_cast<const uint8_t*>(g_exitSite);
        int32_t rel   = 0;
        std::memcpy(&rel, r - 4, 4);
        if (r[-5] != 0xe8 || r + rel != g.Get(GameFn::CApplication_Restart)) {
            log::Error("menu_no_restart: CInGameIdler::Idle does not call CApplication::Restart where expected; not patched");
            return false;
        }
    }
    ctx.hooks.Add(g.Get(GameFn::CApplication_Restart), &RestartDetour, &f.restart, "CApplication::Restart");
    f.clearCustomCountries = reinterpret_cast<decltype(f.clearCustomCountries)>(g.Get(GameFn::CustomCountryManager_Clear));
    ctx.hooks.Add(g.Get(GameFn::CGameSetup_Back), &BackDetour, &f.back, "CGameSetup::Back");
    return true;
}

} // namespace win
#endif

} // namespace

bool Install(PatchContext& ctx) {
    g_on          = ctx.on;
    const auto& g = ctx.game;
#ifdef _WIN32
    if (!win::Install(ctx))
        return false;
#else
    auto* code                             = static_cast<unsigned char*>(ctx.game.Get(GameFn::CApplication_CanRestart));
    static const unsigned char kExpected[] = {0xb0, 0x01, 0xc3}; // mov $1,%al; ret
    if (std::memcmp(code, kExpected, sizeof(kExpected)) != 0) {
        log::Error("menu_no_restart: CApplication::CanRestart is not the expected `mov $1,%al; ret`; not patched");
        return false;
    }
    g_canRestart          = code + 1;
    g_staleSite           = static_cast<const char*>(ctx.game.Get(GameFn::CInGameIdler_Idle)) +
                            ctx.game.Offset(GameField::CInGameIdler_Idle_UpdateTIReturn);
    g_ownerOffset         = size_t(ctx.game.Offset(GameField::CGameState_GraphicsOwner));
    g_app                 = reinterpret_cast<AppFn>(ctx.game.Get(GameFn::CApplication_AccessInstance));
    g_appInstance         = reinterpret_cast<AppRefFn>(g.Get(GameFn::CApplication_AccessInstance));
    g_clearBasicInfo      = reinterpret_cast<AppFn2>(g.Get(GameFn::CBasicSaveInfo_Clear));
    g_clearStrengthCaches = reinterpret_cast<ClearCachesFn>(g.Get(GameFn::CStrengthFactorCacheManager_ClearCaches));
    ctx.hooks.Add(ctx.game.Get(GameFn::CEU3Idler_UpdateTI), &UpdateTIDetour, &g_updateTI, "CEU3Idler::UpdateTI");
#endif
    g_gameState                = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_nullCharacters[0].global = g.As<void*>(GameVar::CNullMonarch_pNullMonarch);
    g_nullCharacters[1].global = g.As<void*>(GameVar::CNullHeir_pNullHeir);
    g_nullCharacters[2].global = g.As<void*>(GameVar::CNullQueen_pNullQueen);
    g_character                = {g.Offset(GameField::CMonarch_Religion),
                                  g.Offset(GameField::CMonarch_Culture),
                                  g.Offset(GameField::CMonarch_Dynasty),
                                  g.Offset(GameField::CMonarch_RulerFlags)};
    g_clearFlags               = reinterpret_cast<void (*)(void*)>(g.Get(GameFn::CIntegerFlags_Clear));
    o                          = {g.Offset(GameField::CEU4Application_Session),
                                  g.Offset(GameField::CSession_Server),
                                  g.Offset(GameField::CSession_Pending),
                                  g.Offset(GameField::CServer_vUpdate),
                                  g.Offset(GameField::CServer_vCollect),
                                  g.Offset(GameField::CServer_vAsyncCommands)};
    g_achievements             = reinterpret_cast<AccessFn>(g.Get(GameFn::CAchievementsManager_AccessInstance));
    g_achCompleted             = g.Offset(GameField::CAchievementsManager_Completed);
    g_achLoaded                = g.Offset(GameField::CAchievementsManager_LastLoaded);
    g_cloudSave                = g.Offset(GameField::CCurrentGameState_CloudSave);
    g_achTag                   = g.Offset(GameField::CAchievementsManager_ExpectedTag);
    g_continueInfo             = g.Offset(GameField::CEU4Application_ContinueInfo);
    g_findContinue             = reinterpret_cast<AppFn2>(g.Get(GameFn::CEU4Application_FindContinueSave));
    g_setContinue              = reinterpret_cast<SetContinueFn>(g.Get(GameFn::CEU4Application_SetNewContinueSave));
    g_clearHeaderInfo          = reinterpret_cast<AppFn2>(g.Get(GameFn::CSaveHeaderInfo_Clear));
    g_continueSave             = g.As<game::GameString>(GameVar::g_ContinueSave);
    g_blockMultiplayer         = g.As<bool>(GameVar::g_bBlockMultiplayer);
    g_lockOffset               = size_t(g.Offset(GameField::CGameState_MultiplayerLock));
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
    ctx.hooks.Add(g.Get(GameFn::CFrontEndView_GetMultiplayerAvailability),
                  &AvailabilityDetour,
                  &g_availability,
                  "CFrontEndView::GetMultiplayerAvailability");
    ctx.hooks.Add(g.Get(GameFn::CFrontEndState_MultiPlayer), &MultiPlayerDetour, &g_multiPlayer, "CFrontEndState::MultiPlayer");
    ctx.hooks.Add(g.Get(GameFn::CConsoleCmdManager_Execute),
                  &ConsoleExecuteDetour,
                  &g_consoleExecute,
                  "CConsoleCmdManager::Execute");
#ifdef _WIN32
    g_caches = {g.As<void*>(GameVar::StrengthCache_Mutex),
                g.As<void**>(GameVar::StrengthCache_ListData),
                g.As<int32_t>(GameVar::StrengthCache_ListSize),
                reinterpret_cast<int (*)(void*)>(g.Get(GameFn::Game_MtxLock)),
                reinterpret_cast<int (*)(void*)>(g.Get(GameFn::Game_MtxUnlock)),
                reinterpret_cast<void (*)(void*)>(g.Get(GameFn::StrengthCache_ClearUnits)),
                reinterpret_cast<void (*)(void*)>(g.Get(GameFn::StrengthCache_ClearProvinces))};
#endif
    g_switches[0] = {g.As<char>(GameVar::g_bInfiniteCombat), 1, 0, "infinite_combat"};
    g_switches[1] = {g.As<char>(GameVar::g_bInstantBuild), 1, 0, "the tutorial's instant buildings"};
    g_switches[2] = {g.As<char>(GameVar::g_bInstantColonyBuild), 1, 0, "the tutorial's instant colonies"};
    g_switches[3] = {g.As<char>(GameVar::g_nRunYear), 4, 0, "run_year"};
    g_switches[4] = {g.As<char>(GameVar::nFixedDice), 4, -1, "fixed_dice"};
    g_switches[5] = {g.As<char>(GameVar::s_bDisableDLC), 1, 0, "disable_dlc"};
    size_t k      = 0;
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
    return ctx.hooks.Ok();
}

// Called once the hooks are in: without them the in-process path crashes.
void Switched(bool on) {
#ifdef _WIN32
    if (on)
        log::Info("menu_no_restart: exit to menu stays in this process (the patch's own exit; this build has none)");
#else
    const unsigned char canRestart = on ? 0x00 : 0x01;
    if (*g_canRestart == canRestart)
        return;
    if (!platform::PatchCode(g_canRestart, &canRestart, 1))
        log::Error("menu_no_restart: cannot write CApplication::CanRestart");
    else
        log::Info("menu_no_restart: exit to menu {} (CApplication::CanRestart returns {})",
                  on ? "stays in this process" : "restarts the game again",
                  on ? "false" : "true");
#endif
}

} // namespace eu4cp::menu_no_restart
