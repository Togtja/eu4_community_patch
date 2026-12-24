// Automated test run: the game drives itself through one benchmark and quits.
//
// tools/test/autotest.sh writes <data folder>/autotest.ini and starts the game with -continuelastsave (which loads the save
// named in continue_game.json). At start-up the library reads that file and deletes it at once, so the next normal
// launch is never an autotest. Once the save is loaded and the in-game idler runs, the autotest sets speed 5,
// unpauses (again whenever something pauses it), and after `days` game days logs the result, writes
// autotest_result.txt and asks the game to quit (what CApplication::DoQuitNextUpdate does, the game's own clean exit). If no
// game is running after `timeout` seconds, or the days are not reached in time, it quits too and says so.
//
// autotest.ini:
//   days = 1095       game days to run after the first unpause
//   timeout = 900     seconds from process start to give up
//   settle = 3        seconds to wait after the game is shown before unpausing (loading finishes drawing)
//   scenario = ...    a test scenario run when the run starts (AutotestScenario.cpp)
//   console = ...     a console command run when the run starts, through the game's CConsoleCmdManager::Execute
//   menu_after = 10   first run this many days, then exit to the main menu (CInGameIdler::EndGame) and have the menu
//                     continue the same save (g_bContinue, as -continuelastsave); `days` then run in that second game
//   desync_after = D  after D days, change one country's prestige in this game only (not sent to the others): a
//                     multiplayer test then must report the out of sync (tools/test/mp_test.sh --desync)
//   menu_cycles = 1   how many times to do that (each game runs menu_after days, the last one `days`)
//   save = <file>     the save in "save games" (for menu_after: continue_game.json is pointed at it again)
//   save_as = <name>  at the end, pause and save the game as "save games/<name>.eu4", then quit once it is written
//   ui = ...          steps through the game's menus before the game starts (UiDriver.cpp), e.g. to host or join a
//                     multiplayer game; the timeout also covers the menus then
//   menu_stay = 1     with menu_after: stay in the menu after the exit, run the ui steps there, then "ok"
//   menu_only = 1     no game: the ui steps run in the main menu, and the run is "ok" once they are done
//   role = guest      multiplayer guest: never sets the speed or unpauses (the host does), only counts the days
// In multiplayer (role = host or guest) the run also counts the "is now in sync" reports (a player joined or a game started) and
// every player that goes out of sync (CClientWentOOSCommand::Execute); the result is "oos" when anyone did.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "patches/autotest/AutotestScenario.h"
#include "patches/autotest/UiDriver.h"
#include "platform/Platform.h"

namespace eu4cp::autotest {

namespace {

using Clock         = std::chrono::steady_clock;
using IdleFn        = void (*)(void* idler, bool arg);
using VoidFn        = void (*)(void* self);
using SpeedFn       = void (*)(void* gameState, int speed);
using PausedFn      = bool (*)(const void* gameSpeed);
using TogglePauseFn = void (*)(void* idler, bool fromGui);

IdleFn g_idle                     = nullptr;
TogglePauseFn g_togglePauseCommon = nullptr;
SpeedFn g_setSpeed                = nullptr;
PausedFn g_isPaused               = nullptr;
void** g_gameState                = nullptr;
void** g_application              = nullptr;
size_t g_awaitPauseOffset = 0, g_quitOffset = 0;
std::atomic<int> g_checksumDays{0}; // days whose checksums this game compared with the host's
size_t g_dateOffset = 0, g_gameSpeedOffset = 0;

// What three small game functions do, here because Windows inlines them:
// CInGameIdler::TogglePauseNoGUI: CGameSpeed::AwaitPause (a flag), then TogglePauseCommon(false).
void TogglePause(void* idler) {
    if (auto* speed = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(idler) + g_gameSpeedOffset))
        speed[g_awaitPauseOffset] = 1;
    g_togglePauseCommon(idler, false);
}
// CGregorianDate::GetTotalDays: the date counts hours (from year -5000); only differences are used here.
int Today(const uint8_t* gameState) {
    int32_t hours = 0;
    std::memcpy(&hours, gameState + g_dateOffset, sizeof hours);
    return hours / 24;
}
// CApplication::DoQuitNextUpdate on CApplication::AccessInstance(): a flag the next frame acts on.
void QuitNextUpdate() {
    if (auto* app = static_cast<uint8_t*>(*g_application))
        app[g_quitOffset] = 1;
}

// Only trivially constructed globals: InstallIfRequested runs from the library's start-up, which may come before this
// file's dynamic initialisers.
std::filesystem::path* g_dir = nullptr;
std::string* g_scenario      = nullptr;
std::string* g_console       = nullptr;
// CConsoleCmdManager::Execute(CArray<CString> const&): CArray<CString> is a vector of CString (begin, end, capacity);
// the result comes back by value (a flag byte, then a CString at +8): its address passed first on Linux, after the
// manager on Windows (an MSVC member function).
#ifdef _WIN32
using ConsoleExecuteFn = void* (*)(void* manager, void* result, const void* words);
#else
using ConsoleExecuteFn = void* (*)(void* result, void* manager, const void* words);
#endif
ConsoleExecuteFn g_consoleExecute = nullptr;
void** g_consoleManager           = nullptr;

// Runs the commands (separated by ';').
void RunCommands(const std::string& commands) {
    if (!*g_consoleManager)
        return log::Error("autotest: no console manager; no console command run");
    size_t start = 0;
    while (start <= commands.size()) {
        const size_t end          = std::min(commands.find(';', start), commands.size());
        const std::string command = commands.substr(start, end - start);
        start                     = end + 1;
        std::vector<std::string> words;
        for (size_t i = 0; i < command.size();) {
            const size_t j = std::min(command.find(' ', i), command.size());
            if (j > i)
                words.emplace_back(command.substr(i, j - i));
            i = j + 1;
        }
        if (words.empty())
            continue;
        std::vector<game::GameName> names; // the game's CStrings (the words outlive the call)
        names.reserve(words.size());
        for (const std::string& w : words)
            names.emplace_back(w);
        const game::GameName* vector[3]        = {names.data(), names.data() + names.size(), names.data() + names.size()};
        alignas(16) unsigned char result[0x40] = {};
#ifdef _WIN32
        g_consoleExecute(*g_consoleManager, result, vector);
#else
        g_consoleExecute(result, *g_consoleManager, vector);
#endif
        auto* text = reinterpret_cast<game::GameString*>(result + 8);
        log::Info("autotest: console \"{}\" ran: \"{}\"", command.substr(command.find_first_not_of(' ')), text->Text());
        text->Free();
    }
}

// Once per process: in the first game, not in a game continued after a return to the menu.
void RunConsole() {
    static bool done = false;
    if (!std::exchange(done, true))
        RunCommands(*g_console);
}
std::string* g_save     = nullptr; // save = (file name in "save games")
bool g_menuOnly         = false;   // menu_only = 1: only the ui steps, in the main menu
bool g_searchContinue   = false;   // search_continue = 1: started without -continuelastsave (see tools/test/autotest.sh)
std::string* g_saveAs   = nullptr; // save_as =
long g_menuAfter        = 0;       // menu_after =
long g_desyncAfter      = 0;       // desync_after =
bool g_desynced         = false;
long g_menuCycles       = 1; // menu_cycles =
long g_menuDone         = 0;
bool g_menuStay         = false;   // menu_stay = 1
const void* g_oldIdler  = nullptr; // the game's idler before the exit to menu (it runs Idle once more, until the menu)
const void* g_lastIdler = nullptr; // the same, kept: the next game's idler can be allocated at its address

using EndGameFn = void (*)(void* idler);
// The CString argument is passed by value: on both ABIs that is the address of a copy. Linux's CString is this
// library's std::string; the Windows game's is MSVC's, built by GameString below. An empty vector is three null
// pointers in both.
#ifdef _WIN32
struct GameString {
    union {
        char inline_[16];
        char* heap;
    };
    size_t size, capacity;
};
#else
using GameString = std::string;
#endif
using LocalSaveFn                = int (*)(GameString* name, bool, bool, bool, bool, const void* folder);
EndGameFn g_endGame              = nullptr;
LocalSaveFn g_localSave          = nullptr;
using NewFn                      = void* (*)(size_t);
[[maybe_unused]] NewFn g_gameNew = nullptr;

// MSVC's std::string holding `text`: up to 15 characters inline, else in the game's own heap, as the callee moves
// the buffer out and frees it with the game's operator delete.
GameString MakeGameString(const std::string& text) {
#ifdef _WIN32
    GameString s{};
    s.size   = text.size();
    char* to = s.inline_;
    if (text.size() < sizeof s.inline_)
        s.capacity = sizeof s.inline_ - 1;
    else {
        s.capacity = text.size();
        to = s.heap = static_cast<char*>(g_gameNew(text.size() + 1));
    }
    std::memcpy(to, text.c_str(), text.size() + 1);
    return s;
#else
    return text;
#endif
}
bool* g_continue                  = nullptr;
std::filesystem::path* g_saveFile = nullptr; // being written (save_as)
uintmax_t g_saveSize              = 0;
constinit Clock::time_point g_saveStable{};
long g_days = 1095, g_timeout = 900, g_settle = 3;
constinit Clock::time_point g_processStart{};

enum class Phase { Waiting, Running, Saving, Done };
Phase g_phase = Phase::Waiting;
constinit Clock::time_point g_firstIdle{}, g_runStart{}, g_lastUnpause{};
int g_startDay  = 0;
bool g_seenIdle = false;
int g_unpauses  = 0;

std::string* g_ui             = nullptr; // ui =
std::string* g_role           = nullptr; // role =
IdleFn g_frontIdle            = nullptr;
using CommandExecuteFn        = void (*)(const void* command);
CommandExecuteFn g_oosExecute = nullptr, g_syncExecute = nullptr;
std::atomic<int> g_outOfSync{0}, g_syncChecks{0};

bool Guest() {
    return g_role && *g_role == "guest";
}

// desync_after: France's prestige one point away from what the other games have.
// CCountryTag (8 bytes: the tag, then its index at +4) by value: in rax on Linux, through a hidden pointer after `this`
// on Windows (an MSVC member function returning a class).
#ifdef _WIN32
using GetTagFn = void* (*)(void* db, uint64_t* tag, const char* name, bool);
#else
using GetTagFn = uint64_t (*)(void* db, const char* name, bool);
#endif
GetTagFn g_getTag     = nullptr;
void** g_countryDb    = nullptr;
size_t g_countriesOff = 0, g_prestigeOff = 0;
void Desync() {
#ifdef _WIN32
    uint64_t tag = 0;
    g_getTag(*g_countryDb, &tag, "FRA", false);
#else
    const uint64_t tag = g_getTag(*g_countryDb, "FRA", false);
#endif
    const auto index = int16_t(tag >> 32);
    auto* country =
        index >= 0 ? (*reinterpret_cast<uint8_t***>(static_cast<uint8_t*>(*g_countryDb) + g_countriesOff))[index] : nullptr;
    if (!country)
        return log::Error("autotest: desync: no France");
    auto& prestige    = *reinterpret_cast<int32_t*>(country + g_prestigeOff); // fixed point, x1000, -100..100
    const int32_t was = prestige;
    prestige += prestige < 99000 ? 1000 : -1000;
    log::Info("autotest: desync: France's prestige {:.3f} -> {:.3f} in this game only", was / 1000.0, prestige / 1000.0);
}

double Since(Clock::time_point t) {
    return std::chrono::duration<double>(Clock::now() - t).count();
}

// quit_when = PATH: after the result is written, the game keeps running until PATH exists (a multiplayer host waits
// for its guest this way: when the host leaves, the guest's game stops), at most kLingerLimit seconds.
std::string* g_quitWhen       = nullptr;
constexpr double kLingerLimit = 900;
constinit Clock::time_point g_finishedAt{};
bool g_quitPending = false;

// A request this build cannot run: logged, and written as an "error" result at once, so tools/test/autotest.sh stops the
// game instead of waiting for its timeout.
template<class... Args>
void Refuse(std::format_string<Args...> reason, Args&&... args) {
    const std::string text = std::format(reason, std::forward<Args>(args)...);
    log::Error("autotest: {}; no autotest", text);
    if (std::ofstream out(*g_dir / "autotest_result.txt", std::ios::binary | std::ios::trunc); out)
        out << "error\n" << text << "\n";
}

void QuitWhenAllowed() {
    if (!g_quitPending)
        return;
    std::error_code ec;
    if (g_quitWhen && !std::filesystem::exists(*g_quitWhen, ec) && Since(g_finishedAt) < kLingerLimit)
        return;
    g_quitPending = false;
    QuitNextUpdate();
}

void Finish(std::string outcome, std::string detail) {
    g_phase = Phase::Done;
    if (g_role) {
        detail += "; " + std::to_string(g_checksumDays.load()) + " days checksummed, " + std::to_string(g_syncChecks.load()) +
                  " in-sync reports, " + std::to_string(g_outOfSync.load()) + " out of sync";
        if (g_outOfSync.load() > 0 && outcome == "ok")
            outcome = "oos";
    }
    log::Info("autotest: {}: {}", outcome, detail);
    ReportInstalledPatches();
    if (std::ofstream out(*g_dir / "autotest_result.txt", std::ios::binary | std::ios::trunc); out)
        out << outcome << "\n" << detail << "\n";
    g_finishedAt  = Clock::now();
    g_quitPending = true;
    if (g_quitWhen)
        log::Info("autotest: waiting for {} before quitting", *g_quitWhen);
    QuitWhenAllowed();
}

// In a multiplayer run, logs the game's day and pause state every 10 s, so the two logs show who waited for whom.
constinit Clock::time_point g_lastProgress{};
void LogProgress(void* idler) {
    if (!g_role || g_phase == Phase::Waiting || Since(g_lastProgress) < 10.0)
        return;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    if (!gs)
        return;
    g_lastProgress  = Clock::now();
    void* gameSpeed = *reinterpret_cast<void**>(static_cast<uint8_t*>(idler) + g_gameSpeedOffset);
    log::Info("autotest: progress: day {} of the run{}",
              Today(gs) - g_startDay,
              gameSpeed && g_isPaused(gameSpeed) ? ", paused" : "");
}

// A host waiting for its guest keeps the game running: when the guest falls DAYS_BEHIND_PAUSE (25) days behind, the
// game pauses for everyone, and the guest only catches up once the host unpauses, as a player would.
void KeepRunningForGuest(void* idler) {
    if (!g_quitPending || !g_quitWhen || Guest())
        return;
    void* gameSpeed = *reinterpret_cast<void**>(static_cast<uint8_t*>(idler) + g_gameSpeedOffset);
    if (gameSpeed && g_isPaused(gameSpeed) && Since(g_lastUnpause) > 1.0) {
        TogglePause(idler);
        g_lastUnpause = Clock::now();
    }
}

void IdleDetour(void* idler, bool arg) {
    g_idle(idler, arg);
    LogProgress(idler);
    if (g_phase == Phase::Done) {
        KeepRunningForGuest(idler);
        return QuitWhenAllowed();
    }
    if (ui::Configured() && !g_menuStay) {
        ui::Tick();
        if (!ui::Failure().empty())
            return Finish("error", ui::Failure());
    }
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    if (!gs)
        return;
    const int today = Today(gs);
    void* gameSpeed = *reinterpret_cast<void**>(static_cast<uint8_t*>(idler) + g_gameSpeedOffset);

    if (g_phase == Phase::Waiting) {
        if (idler == g_oldIdler)
            return;
        if (!g_seenIdle) {
            g_seenIdle  = true;
            g_firstIdle = Clock::now();
            log::Info("autotest: game shown after {:.1f} s; starting in {} s{}",
                      Since(g_processStart),
                      g_settle,
                      idler == g_lastIdler ? " (its idler is at the last game's address)" : "");
        }
        if (Since(g_firstIdle) < double(g_settle))
            return;
        if (g_role && !ui::Done()) // a multiplayer game starts through its menus (the host's Start in the lobby)
            return;
        if (!Guest()) {
            g_setSpeed(*g_gameState, 4); // 0-based: speed 5
            if (gameSpeed && g_isPaused(gameSpeed))
                TogglePause(idler);
        }
        g_phase    = Phase::Running;
        g_runStart = g_lastUnpause = Clock::now();
        g_startDay                 = today;
        if (ScenarioRequested())
            RunScenario();
        if (g_console)
            RunConsole();
        log::Info("autotest: running {} days{}", g_days, Guest() ? " (guest: the host sets the speed)" : " at speed 5");
        return;
    }

    if (g_phase == Phase::Saving) {
        std::error_code ec;
        const uintmax_t size = std::filesystem::file_size(*g_saveFile, ec);
        if (ec || size == 0) {
            if (Since(g_saveStable) > 60)
                return Finish("error", "the save " + g_saveFile->string() + " was not written");
            return;
        }
        if (size != g_saveSize) {
            g_saveSize   = size;
            g_saveStable = Clock::now();
            return;
        }
        if (Since(g_saveStable) < 3.0)
            return;
        return Finish("ok",
                      "saved " + g_saveFile->filename().string() + " (" + std::to_string(size) + " bytes) at day " +
                          std::to_string(today - g_startDay));
    }

    // Running.
    const int done = today - g_startDay;
    if (g_desyncAfter > 0 && !g_desynced && done >= g_desyncAfter) {
        g_desynced = true;
        Desync();
    }
    if (g_menuAfter > 0 && g_menuDone < g_menuCycles && done >= g_menuAfter) {
        ++g_menuDone;
        const platform::MemoryUse memory = platform::CurrentMemory();
        log::Info("autotest: exit to menu {} of {}; resident memory {} MB, committed {} MB",
                  g_menuDone,
                  g_menuCycles,
                  memory.resident / (1024 * 1024),
                  memory.committed / (1024 * 1024));
        if (g_save) {
            const auto dir = g_dir->parent_path();
            if (std::ofstream out(dir / "continue_game.json", std::ios::trunc); out)
                out << "{\n\t\"title\":\t\"eu4cp autotest\",\n\t\"desc\":\t\"\",\n\t\"date\":\t\"\",\n\t\"filename\":\t\"save "
                       "games/"
                    << *g_save << "\"\n}\n";
            // A game started without -continuelastsave finds its Continue save by date (the newest save), also at
            // the return (menu_no_restart), so the save to continue is made the newest.
            std::error_code ec;
            std::filesystem::last_write_time(dir / "save games" / *g_save, std::filesystem::file_time_type::clock::now(), ec);
        }
        const bool stay = g_menuStay && g_menuDone >= g_menuCycles;
        log::Info("autotest: {} days done; exit to menu, then {}",
                  done,
                  stay ? std::string("the ui steps there") : "continue " + (g_save ? *g_save : "the last save"));
        g_endGame(idler);
        g_oldIdler = g_lastIdler = idler;
        *g_continue              = !stay;
        g_phase                  = Phase::Waiting;
        g_seenIdle               = false;
        return;
    }
    if (done >= g_days && g_saveAs) {
        if (gameSpeed && !g_isPaused(gameSpeed))
            TogglePause(idler);
        g_saveFile = new std::filesystem::path(g_dir->parent_path() / "save games" / (*g_saveAs + ".eu4"));
        std::error_code ec;
        std::filesystem::remove(*g_saveFile, ec);
        GameString name = MakeGameString(*g_saveAs);
        const std::array<void*, 3> folder{}; // an empty std::vector<CString>
        const int status = g_localSave(&name, false, true, false, false, &folder);
        log::Info("autotest: {} days done (day {}); saving as {} (status {})", done, today, *g_saveAs, status);
        g_phase      = Phase::Saving;
        g_saveStable = Clock::now();
        return;
    }
    if (done >= g_days) {
        const double s = Since(g_runStart);
        std::ostringstream d;
        d.precision(3);
        d << done << " days in " << s << " s = " << double(done) / s << " days/s (unpaused " << g_unpauses
          << " time(s) after a pause)";
        return Finish("ok", d.str());
    }
    if (Since(g_processStart) > double(g_timeout))
        return Finish("timeout", std::to_string(done) + " of " + std::to_string(g_days) + " days done");
    if (ui::Hold()) {
        if (gameSpeed && !g_isPaused(gameSpeed))
            TogglePause(idler);
        return;
    }
    if (!Guest() && gameSpeed && g_isPaused(gameSpeed) && Since(g_lastUnpause) > 1.0) {
        TogglePause(idler);
        g_lastUnpause = Clock::now();
        ++g_unpauses;
    }
}

// The main menu and the lobby: the ui steps, and the timeout while no game runs.
// A single player run continues its save unattended, so it answers yes to a dialog the main menu opens on the way, such
// as "One or more DLCs have now been toggled..." when the save was made with other DLCs (a GOG copy continuing a Steam
// copy's save). Only a dialog made while the game continues the save (CFrontEndState::TryContinueGame) is answered, a
// second after it was made, with its own agree button, unless the game has destroyed it by then. Other dialogs are left
// alone: some of a return to the menu stay alive without their window.
using DialogCtorFn          = void* (*)(void* dialog, void* idler, const void* text, const void* onAgree, const void* onDecline);
using AgreeButtonFn         = void* (*)(const void* dialog);
using ButtonFn              = void (*)(void* button);
using ReleaseFn             = void (*)(void* button, bool click, const void* at);
using DialogDtorFn          = void (*)(void* dialog);
using TryContinueFn         = void (*)(void* state, void* glue);
DialogCtorFn g_dialogCtor   = nullptr;
DialogDtorFn g_dialogDtor   = nullptr;
TryContinueFn g_tryContinue = nullptr;
bool g_inContinue           = false;
AgreeButtonFn g_agreeButton = nullptr;
ButtonFn g_pressDown        = nullptr;
ReleaseFn g_release         = nullptr;
void* g_menuDialog          = nullptr;
constinit Clock::time_point g_menuDialogAt{};

void* DialogCtorDetour(void* dialog, void* idler, const void* text, const void* onAgree, const void* onDecline) {
    void* result = g_dialogCtor(dialog, idler, text, onAgree, onDecline); // `this` on MSVC, as in Runtime.cpp
    if (g_inContinue) {
        g_menuDialog   = dialog;
        g_menuDialogAt = Clock::now();
    }
    return result;
}

void TryContinueDetour(void* state, void* glue) {
    g_inContinue = true;
    g_tryContinue(state, glue);
    g_inContinue = false;
}

void DialogDtorDetour(void* dialog) {
    if (dialog == g_menuDialog)
        g_menuDialog = nullptr;
    g_dialogDtor(dialog);
}

void AnswerMenuDialog() {
    if (!g_menuDialog || Since(g_menuDialogAt) < 1.0)
        return;
    void* button = g_agreeButton(g_menuDialog);
    g_menuDialog = nullptr;
    if (!button)
        return log::Warn("autotest: a dialog opened in the menu, without an agree button");
    const int at[2] = {0, 0};
    g_pressDown(button);
    g_release(button, true, at);
    log::Info("autotest: a dialog opened in the menu; answered yes");
}

void FrontIdleDetour(void* frontEnd, bool arg) {
    g_frontIdle(frontEnd, arg);
    g_oldIdler = nullptr; // the menu runs, so the old game's idler is gone; the next one may get its address
    if (g_phase == Phase::Done)
        return QuitWhenAllowed();
    if (g_agreeButton)
        AnswerMenuDialog();
    const bool stayed = g_menuStay && g_menuDone >= g_menuCycles;
    if (ui::Configured() && (stayed || !g_menuStay))
        ui::Tick();
    if (!ui::Failure().empty())
        return Finish("error", ui::Failure());
    if ((g_menuOnly || stayed) && ui::Done())
        return Finish("ok", "ui steps done in the main menu");
    if (Since(g_processStart) > double(g_timeout))
        return Finish("timeout", "still in the menu");
}

using SessionChangeFn           = void (*)(void* view, int type);
using ConnectFn                 = bool (*)(void* session, double timeout, const char* password);
SessionChangeFn g_sessionChange = nullptr;
ConnectFn g_connect             = nullptr;

void SessionChangeDetour(void* view, int type) {
    log::Info("autotest: multiplayer session event {}", type);
    g_sessionChange(view, type);
}

bool ConnectDetour(void* session, double timeout, const char* password) {
    const bool ok = g_connect(session, timeout, password);
    log::Info("autotest: CSession::Connect (timeout {} s): {}", timeout, ok ? "ok" : "failed");
    return ok;
}

VoidFn g_onConnect = nullptr;
void OnConnectDetour(void* listener) {
    log::Info("autotest: connected to the multiplayer service");
    ui::SetOnline();
    g_onConnect(listener);
}

// Steps of joining a game, logged so a multiplayer run shows how far each game got. Each detour passes its arguments
// on unchanged: every traced function takes at most four integer or pointer arguments and returns nothing.
struct TracedStep {
    GameFn fn;
    const char* what;
};
constexpr TracedStep kJoinSteps[] = {
    {GameFn::CMatchmakingGui_OnRefreshServersDone, "the server list is complete"},
    {GameFn::CMatchmakingGui_OnSelect, "a listed game was selected"},
    {GameFn::CMatchmakingGui_Join, "the server list's Join was pressed"},
    {GameFn::CFrontendMultiplayerView_JoinDirect3, "the password dialog was opened for a game"},
    {GameFn::CFrontendMultiplayerView_JoinNoPassword, "joining a game without a password"},
    {GameFn::CFrontendMultiplayerView_DoJoinDirect, "the password dialog's OK was pressed"},
    {GameFn::CFrontendMultiplayerView_ConnectToGame, "connecting to the chosen game"},
};
using TracedFn = void (*)(void*, void*, void*, void*);

// A server list entry given its game: the name is the first field of the game's details, at +0x48 (after its
// SNetAddress), as SetServer reads it. A "select NAME" ui step clicks the entry of that name (Select hands the list the
// entry's own copy of the game; the record SetServer gets is gone after the refresh, and the join reads the game's name
// from the selected game: the host's password hash is MD5(password + game name)).
using SetServerFn       = void (*)(void* item, const void* server);
using ItemFn            = void (*)(void* item);
SetServerFn g_setServer = nullptr;
ItemFn g_selectItem     = nullptr;

void SetServerDetour(void* item, const void* server) {
    g_setServer(item, server);
    const char* name         = *reinterpret_cast<const char* const*>(static_cast<const char*>(server) + 0x48);
    const std::string wanted = ui::WantedServer();
    if (!wanted.empty() && name && wanted == name) {
        log::Info("autotest: \"{}\" is in the server list; selecting it", name);
        g_selectItem(item);
        ui::Selected();
    }
}

using JoinToFn    = void (*)(void* view, const void* address, const char* password);
JoinToFn g_joinTo = nullptr;
void JoinToDetour(void* view, const void* address, const char* password) {
    const bool hashed = *reinterpret_cast<const uint64_t*>(static_cast<char*>(view) + 0x590) != 0;
    log::Info("autotest: joining with a {}-character password; the game {} one",
              password ? std::strlen(password) : 0,
              hashed ? "has" : "has no");
    g_joinTo(view, address, password);
}

TracedFn g_traced[std::size(kJoinSteps)]{};

template<size_t I>
void TracedDetour(void* a, void* b, void* c, void* d) {
    log::Info("autotest: {}", kJoinSteps[I].what);
    g_traced[I](a, b, c, d);
}

template<size_t... I>
void AddJoinTraces(HookSet& hooks, const GameBinding& g, std::index_sequence<I...>) {
    (
        [&] {
            if (g.Has(kJoinSteps[I].fn))
                hooks.Add(g.Get(kJoinSteps[I].fn), &TracedDetour<I>, &g_traced[I], kJoinSteps[I].what);
        }(),
        ...);
}

void OosExecuteDetour(const void* command) {
    g_outOfSync.fetch_add(1);
    log::Error("autotest: a player went out of sync (CClientWentOOSCommand)");
    g_oosExecute(command);
}

// The daily checksum comparison (each day's tick from the host carries its checksums) and a mismatch found by it.
using MakeSyncCheckFn           = void (*)(void* handler, const void* checksums);
using WeWentOosFn               = void (*)(void* handler, const char* what);
MakeSyncCheckFn g_makeSyncCheck = nullptr;
WeWentOosFn g_weWentOos         = nullptr;
// Each day, right after its tick (CDailyTickCommand::Execute, run by every player at the same point of the day), the
// game state's 140 sync checksums (CalcChecksums, what the game's own check uses) go to autotest_sync.txt as "date v0 … v139":
// tools/test/mp_test.sh compares the players' files, and so names the first day that differs, also when the game's own
// check (MakeSyncCheck, active only after the host's Start in the in-game lobby: CIngameLobby::GameStarted) says nothing.
using CalcChecksumsFn           = void (*)(const void* gameState, void* checksums);
using DailyTickFn               = void (*)(const void* command);
CalcChecksumsFn g_calcChecksums = nullptr;
DailyTickFn g_dailyTick         = nullptr;
const void* g_checksumVtable    = nullptr;
std::ofstream* g_syncFile       = nullptr;
constexpr size_t kChecksumParts = 140; // what COOSHandler::MakeSyncCheck sizes its own vector to

// A CBasicChecksum as its constructor makes it (type token 0x165, sum 0). Linux: vtable + 0x10 (past the offset to top
// and the type info), the sum right after the token: 16 bytes. Windows: the vftable itself, a 16-byte CPersistent base,
// then the sum: 24 bytes.
#ifdef _WIN32
struct ChecksumPart {
    const void* vtable;
    int32_t token;
    int32_t pad;
    int32_t value;
    int32_t pad2;
};
static_assert(sizeof(ChecksumPart) == 0x18);
constexpr size_t kChecksumVtablePoint = 0;
#else
struct ChecksumPart {
    const void* vtable;
    int32_t token;
    int32_t value;
};
static_assert(sizeof(ChecksumPart) == 0x10);
constexpr size_t kChecksumVtablePoint = 0x10;
#endif

void DailyTickDetour(const void* command) {
    g_dailyTick(command);
    if (!g_role || !*g_gameState)
        return;
    // The game fills the parts in place (CalcChecksums does not resize the array).
    std::vector<ChecksumPart> parts(kChecksumParts);
    for (ChecksumPart& part : parts) {
        part.vtable = g_checksumVtable;
        part.token  = 0x165;
    }
    g_calcChecksums(*g_gameState, &parts);
    const int date = *reinterpret_cast<const int*>(static_cast<const uint8_t*>(*g_gameState) + g_dateOffset);
    *g_syncFile << date;
    for (const ChecksumPart& part : parts)
        *g_syncFile << ' ' << part.value;
    *g_syncFile << '\n';
    g_syncFile->flush();
    g_checksumDays.fetch_add(1);
}

// The host's checksums are a std::vector of CBasicChecksum (ChecksumPart); the game compares them only when there are as many
// as its own (140), and otherwise returns without a word.
void MakeSyncCheckDetour(void* handler, const void* checksums) {
    const auto* v      = static_cast<const char* const*>(checksums);
    const size_t parts = size_t(v[1] - v[0]) / sizeof(ChecksumPart);
    static bool logged = false;
    if (!logged) {
        logged = true;
        log::Info("autotest: first daily tick from the host: {} checksum parts", parts);
    }
    g_makeSyncCheck(handler, checksums);
}

void WeWentOosDetour(void* handler, const char* what) {
    log::Error("autotest: this game's checksums differ from the host's ({})", what ? what : "");
    g_outOfSync.fetch_add(1);
    g_weWentOos(handler, what);
}

void SyncExecuteDetour(const void* command) {
    if (g_syncChecks.fetch_add(1) == 0)
        log::Info("autotest: first \"is now in sync\" report");
    g_syncExecute(command);
}

// key = value lines; returns false when the file does not exist.
bool ReadRequest(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in)
        return false;
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = line.substr(0, eq);
        key.erase(0, key.find_first_not_of(" \t"));
        key.erase(key.find_last_not_of(" \t") + 1);
        const long value = std::strtol(line.c_str() + eq + 1, nullptr, 10);
        if (key == "days" && value > 0)
            g_days = value;
        if (key == "timeout" && value > 0)
            g_timeout = value;
        if (key == "settle" && value >= 0)
            g_settle = value;
        if (key == "menu_after" && value > 0)
            g_menuAfter = value;
        if (key == "desync_after" && value > 0)
            g_desyncAfter = value;
        if (key == "menu_cycles" && value > 0)
            g_menuCycles = value;
        if (key == "search_continue")
            g_searchContinue = value > 0;
        if (key == "menu_stay")
            g_menuStay = value > 0;
        if (key == "menu_only")
            g_menuOnly = value > 0;
        if (key == "save" || key == "save_as") {
            std::string v = line.substr(eq + 1);
            v.erase(0, v.find_first_not_of(" \t"));
            v.erase(v.find_last_not_of(" \t\r") + 1);
            (key == "save" ? g_save : g_saveAs) = new std::string(v);
        }
        if (key == "console") {
            std::string v = line.substr(eq + 1);
            v.erase(0, v.find_first_not_of(" \t"));
            v.erase(v.find_last_not_of(" \t\r") + 1);
            g_console = new std::string(v);
        }
        if (key == "ui" || key == "role" || key == "quit_when") {
            std::string v = line.substr(eq + 1);
            v.erase(0, v.find_first_not_of(" \t"));
            v.erase(v.find_last_not_of(" \t\r") + 1);
            (key == "ui" ? g_ui : key == "role" ? g_role : g_quitWhen) = new std::string(v);
        }
        if (key == "scenario") {
            std::string v = line.substr(eq + 1);
            v.erase(0, v.find_first_not_of(" \t"));
            g_scenario = new std::string(v);
        }
    }
    return true;
}

} // namespace

void InstallIfRequested(const GameBinding& g, const std::filesystem::path& dataDir) {
    const auto file = dataDir / "autotest.ini";
    if (!ReadRequest(file))
        return;
    std::error_code ec;
    std::filesystem::remove(file, ec); // one run only, even if this one crashes
    g_dir          = new std::filesystem::path(dataDir);
    g_processStart = Clock::now();
    std::filesystem::remove(dataDir / "autotest_result.txt", ec);

    for (GameFn fn : {GameFn::CInGameIdler_Idle,
                      GameFn::CInGameIdler_TogglePauseCommon,
                      GameFn::CGameState_SetGamespeed,
                      GameFn::CGameSpeed_IsActuallyPaused})
        if (!g.Has(fn))
            return Refuse("{} not found", GameFnId(fn));
    if (!g.Has(GameVar::CCurrentGameState_pInstance) || !g.Has(GameVar::pApplicationInstance) ||
        !g.Has(GameField::CGameState_Date) || !g.Has(GameField::CInGameIdler_GameSpeed) ||
        !g.Has(GameField::CGameSpeed_AwaitPause) || !g.Has(GameField::CApplication_QuitNextUpdate))
        return Refuse("game state fields not known");

    g_togglePauseCommon = reinterpret_cast<TogglePauseFn>(g.Get(GameFn::CInGameIdler_TogglePauseCommon));
    g_setSpeed          = reinterpret_cast<SpeedFn>(g.Get(GameFn::CGameState_SetGamespeed));
    g_isPaused          = reinterpret_cast<PausedFn>(g.Get(GameFn::CGameSpeed_IsActuallyPaused));
    g_gameState         = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_application       = g.As<void*>(GameVar::pApplicationInstance);
    g_awaitPauseOffset  = size_t(g.Offset(GameField::CGameSpeed_AwaitPause));
    g_quitOffset        = size_t(g.Offset(GameField::CApplication_QuitNextUpdate));

    g_dateOffset      = size_t(g.Offset(GameField::CGameState_Date));
    g_gameSpeedOffset = size_t(g.Offset(GameField::CInGameIdler_GameSpeed));

    if (g_searchContinue) { // what -continuelastsave sets in main, without the save it names: the newest is continued
        if (!g.Has(GameVar::g_bContinue))
            return Refuse("cannot continue without -continuelastsave");
        *g.As<bool>(GameVar::g_bContinue) = true;
    }
    if (g_menuAfter > 0) {
        if (!g.Has(GameFn::CInGameIdler_EndGame) || !g.Has(GameVar::g_bContinue))
            return Refuse("exit to menu not available");
        g_endGame  = reinterpret_cast<EndGameFn>(g.Get(GameFn::CInGameIdler_EndGame));
        g_continue = g.As<bool>(GameVar::g_bContinue);
    }
    if (g_desyncAfter > 0) {
        if (!g.Has(GameFn::CCountryDataBase_GetTag) || !g.Has(GameVar::CCountryDataBase_pInstance) ||
            !g.Has(GameField::CCountry_Prestige))
            return Refuse("desync not available");
        g_getTag       = reinterpret_cast<GetTagFn>(g.Get(GameFn::CCountryDataBase_GetTag));
        g_countryDb    = g.As<void*>(GameVar::CCountryDataBase_pInstance);
        g_countriesOff = size_t(g.Offset(GameField::CCountryDataBase_Countries));
        g_prestigeOff  = size_t(g.Offset(GameField::CCountry_Prestige));
    }
    if (g_saveAs) {
        if (!g.Has(GameFn::EU4SaveGameHelper_HandleLocalSave))
            return Refuse("cannot save");
#ifdef _WIN32
        if (!g.Has(GameFn::Game_OperatorNewArray))
            return Refuse("cannot save");
        g_gameNew = reinterpret_cast<NewFn>(g.Get(GameFn::Game_OperatorNewArray));
#endif
        g_localSave = reinterpret_cast<LocalSaveFn>(g.Get(GameFn::EU4SaveGameHelper_HandleLocalSave));
    }

    if (g_scenario)
        SetScenario(*g_scenario, g);
    // The reply is freed on the game's heap.
    if (g.Has(GameFn::CConsoleCmdManager_Execute) && g.Has(GameVar::CConsoleCmdManager_pInstance) && game::BindHeap(g)) {
        g_consoleExecute = reinterpret_cast<ConsoleExecuteFn>(g.Get(GameFn::CConsoleCmdManager_Execute));
        g_consoleManager = g.As<void*>(GameVar::CConsoleCmdManager_pInstance);
    }
    if (g_console && !g_consoleExecute)
        return Refuse("cannot run console commands");

    auto* hooks = new HookSet(); // kept for the life of the process
    hooks->Add(g.Get(GameFn::CInGameIdler_Idle), &IdleDetour, &g_idle, "CInGameIdler::Idle");
    if (g.Has(GameFn::CFrontEnd_Idle)) // the ui steps, the menu dialogs and the timeout while no game runs
        hooks->Add(g.Get(GameFn::CFrontEnd_Idle), &FrontIdleDetour, &g_frontIdle, "CFrontEnd::Idle");
    if (!g_role && g.Has(GameFn::CEU3Dialog_Ctor) && g.Has(GameFn::CEU3Dialog_Dtor) && g.Has(GameFn::CEU3Dialog_GetAgreeButton) &&
        g.Has(GameFn::CFrontEndState_TryContinueGame) && g.Has(GameFn::CButton_PressDown) && g.Has(GameFn::CButton_Release)) {
        g_agreeButton = reinterpret_cast<AgreeButtonFn>(g.Get(GameFn::CEU3Dialog_GetAgreeButton));
        g_pressDown   = reinterpret_cast<ButtonFn>(g.Get(GameFn::CButton_PressDown));
        g_release     = reinterpret_cast<ReleaseFn>(g.Get(GameFn::CButton_Release));
        hooks->Add(g.Get(GameFn::CEU3Dialog_Ctor), &DialogCtorDetour, &g_dialogCtor, "CEU3Dialog::CEU3Dialog");
        hooks->Add(g.Get(GameFn::CEU3Dialog_Dtor), &DialogDtorDetour, &g_dialogDtor, "CEU3Dialog::~CEU3Dialog");
        hooks->Add(g.Get(GameFn::CFrontEndState_TryContinueGame),
                   &TryContinueDetour,
                   &g_tryContinue,
                   "CFrontEndState::TryContinueGame");
    }
    if (g_ui) {
        if (!g.Has(GameFn::CFrontEnd_Idle) || !ui::Configure(*g_ui, g, g_consoleExecute ? &RunCommands : nullptr))
            return Refuse("ui steps not available");
        if (g.Has(GameFn::CNakamaClientListener_onConnect))
            hooks->Add(g.Get(GameFn::CNakamaClientListener_onConnect),
                       &OnConnectDetour,
                       &g_onConnect,
                       "CNakamaClientListener::onConnect");
        if (g.Has(GameFn::CMatchmakingGuiServerItem_SetServer) && g.Has(GameFn::CMatchmakingGuiServerItem_Select)) {
            g_selectItem = reinterpret_cast<ItemFn>(g.Get(GameFn::CMatchmakingGuiServerItem_Select));
            hooks->Add(g.Get(GameFn::CMatchmakingGuiServerItem_SetServer),
                       &SetServerDetour,
                       &g_setServer,
                       "CMatchmakingGuiServerItem::SetServer");
        }
    }
    if (g_role) {
        if (*g_role != "host" && *g_role != "guest")
            return Refuse("role must be host or guest");
        if (!g.Has(GameFn::CClientWentOOSCommand_Execute) || !g.Has(GameFn::CCheckSyncResponseCommand_Execute))
            return Refuse("sync commands not found");
        hooks->Add(g.Get(GameFn::CClientWentOOSCommand_Execute),
                   &OosExecuteDetour,
                   &g_oosExecute,
                   "CClientWentOOSCommand::Execute");
        AddJoinTraces(*hooks, g, std::make_index_sequence<std::size(kJoinSteps)>{});
        if (g.Has(GameFn::CFrontendMultiplayerView_DoJoinDirectTo))
            hooks->Add(g.Get(GameFn::CFrontendMultiplayerView_DoJoinDirectTo),
                       &JoinToDetour,
                       &g_joinTo,
                       "CFrontendMultiplayerView::DoJoinDirect(address, password)");
        if (g.Has(GameFn::CFrontendMultiplayerView_OnSessionChange) && g.Has(GameFn::CSession_Connect)) {
            hooks->Add(g.Get(GameFn::CFrontendMultiplayerView_OnSessionChange),
                       &SessionChangeDetour,
                       &g_sessionChange,
                       "CFrontendMultiplayerView::OnSessionChange");
            hooks->Add(g.Get(GameFn::CSession_Connect), &ConnectDetour, &g_connect, "CSession::Connect");
        }
        hooks->Add(g.Get(GameFn::CCheckSyncResponseCommand_Execute),
                   &SyncExecuteDetour,
                   &g_syncExecute,
                   "CCheckSyncResponseCommand::Execute");
        if (g.Has(GameFn::CalcChecksums) && g.Has(GameFn::CDailyTickCommand_Execute) && g.Has(GameVar::CBasicChecksum_vtable)) {
            g_calcChecksums  = reinterpret_cast<CalcChecksumsFn>(g.Get(GameFn::CalcChecksums));
            g_checksumVtable = static_cast<const char*>(g.Get(GameVar::CBasicChecksum_vtable)) + kChecksumVtablePoint;
            g_syncFile       = new std::ofstream(*g_dir / "autotest_sync.txt", std::ios::binary | std::ios::trunc);
            hooks->Add(g.Get(GameFn::CDailyTickCommand_Execute), &DailyTickDetour, &g_dailyTick, "CDailyTickCommand::Execute");
        }
        if (g.Has(GameFn::COOSHandler_MakeSyncCheck) && g.Has(GameFn::COOSHandler_WeWentOOS)) {
            hooks->Add(g.Get(GameFn::COOSHandler_MakeSyncCheck),
                       &MakeSyncCheckDetour,
                       &g_makeSyncCheck,
                       "COOSHandler::MakeSyncCheck");
            hooks->Add(g.Get(GameFn::COOSHandler_WeWentOOS), &WeWentOosDetour, &g_weWentOos, "COOSHandler::WeWentOOS");
        }
    }
    if (!hooks->Ok() || !hooks->Install())
        return Refuse("hook not installed");
    log::Info("autotest: requested: {} days at speed 5, timeout {} s{}{}",
              g_days,
              g_timeout,
              g_menuAfter > 0 ? ", exit to menu and continue after " + std::to_string(g_menuAfter) + " days" : "",
              g_saveAs ? ", then save as " + *g_saveAs : "");
}

} // namespace eu4cp::autotest
