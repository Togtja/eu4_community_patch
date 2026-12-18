// Automated test run: the game drives itself through one benchmark and quits.
//
// tools/autotest.sh writes <data folder>/autotest.ini and starts the game with -continuelastsave (which loads the save
// named in continue_game.json). At start-up the library reads that file and deletes it at once, so the next normal
// launch is never an autotest. Once the save is loaded and the in-game idler runs, the autotest sets speed 5,
// unpauses (again whenever something pauses it), and after `days` game days logs the result, writes
// autotest_result.txt and asks the game to quit (CApplication::DoQuitNextUpdate, the game's own clean exit). If no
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
//   menu_cycles = 1   how many times to do that (each game runs menu_after days, the last one `days`)
//   save = <file>     the save in "save games" (for menu_after: continue_game.json is pointed at it again)
//   save_as = <name>  at the end, pause and save the game as "save games/<name>.eu4", then quit once it is written

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "core/Log.h"
#include "patches/Patches.h"
#include "patches/autotest/AutotestScenario.h"

namespace eu4cp::autotest {

namespace {

using Clock    = std::chrono::steady_clock;
using IdleFn   = void (*)(void* idler, bool arg);
using VoidFn   = void (*)(void* self);
using SpeedFn  = void (*)(void* gameState, int speed);
using PausedFn = bool (*)(const void* gameSpeed);
using DaysFn   = int (*)(const void* date);
using AppFn    = void* (*)();

IdleFn g_idle        = nullptr;
VoidFn g_togglePause = nullptr, g_quit = nullptr;
SpeedFn g_setSpeed  = nullptr;
PausedFn g_isPaused = nullptr;
DaysFn g_totalDays  = nullptr;
AppFn g_app         = nullptr;
void** g_gameState  = nullptr;
size_t g_dateOffset = 0, g_gameSpeedOffset = 0;

// Only trivially constructed globals: InstallIfRequested runs from the library's start-up, which may come before this
// file's dynamic initialisers.
std::filesystem::path* g_dir = nullptr;
std::string* g_scenario      = nullptr;
std::string* g_console       = nullptr;
// CConsoleCmdManager::Execute(CArray<CString> const&): CArray<CString> is a std::vector of CString, which is a
// std::string; the result comes back by value (a flag byte, then a CString at +8), its address passed first.
using ConsoleExecuteFn            = void* (*)(void* result, void* manager, const std::vector<std::string>* words);
ConsoleExecuteFn g_consoleExecute = nullptr;
void** g_consoleManager           = nullptr;

// Runs the commands (separated by ';') once per process: in the first game, not in a game continued after a return
// to the menu.
void RunConsole() {
    static bool done = false;
    if (done)
        return;
    done = true;
    if (!*g_consoleManager)
        return log::Error("autotest: no console manager; no console command run");
    size_t start = 0;
    while (start <= g_console->size()) {
        const size_t end          = std::min(g_console->find(';', start), g_console->size());
        const std::string command = g_console->substr(start, end - start);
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
        alignas(16) unsigned char result[0x40] = {};
        g_consoleExecute(result, *g_consoleManager, &words);
        auto* text = reinterpret_cast<std::string*>(result + 8);
        log::Info("autotest: console \"{}\" ran: \"{}\"", command.substr(command.find_first_not_of(' ')), *text);
        std::destroy_at(text);
    }
}
std::string* g_save    = nullptr; // save = (file name in "save games")
std::string* g_saveAs  = nullptr; // save_as =
long g_menuAfter       = 0;       // menu_after =
long g_menuCycles      = 1;       // menu_cycles =
long g_menuDone        = 0;
const void* g_oldIdler = nullptr; // the game's idler before the exit to menu (it runs Idle once more)

using EndGameFn                   = void (*)(void* idler);
using LocalSaveFn                 = int (*)(std::string* name, bool, bool, bool, bool, const std::vector<std::string>* folder);
EndGameFn g_endGame               = nullptr;
LocalSaveFn g_localSave           = nullptr;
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

double Since(Clock::time_point t) {
    return std::chrono::duration<double>(Clock::now() - t).count();
}

void Finish(const std::string& outcome, const std::string& detail) {
    g_phase = Phase::Done;
    log::Info("autotest: {}: {}", outcome, detail);
    ReportInstalledPatches();
    if (std::ofstream out(*g_dir / "autotest_result.txt", std::ios::trunc); out)
        out << outcome << "\n" << detail << "\n";
    if (void* app = g_app())
        g_quit(app);
}

void IdleDetour(void* idler, bool arg) {
    g_idle(idler, arg);
    if (g_phase == Phase::Done)
        return;
    const auto* gs = static_cast<const uint8_t*>(*g_gameState);
    if (!gs)
        return;
    const int today = g_totalDays(gs + g_dateOffset);
    void* gameSpeed = *reinterpret_cast<void**>(static_cast<uint8_t*>(idler) + g_gameSpeedOffset);

    if (g_phase == Phase::Waiting) {
        if (idler == g_oldIdler)
            return;
        if (!g_seenIdle) {
            g_seenIdle  = true;
            g_firstIdle = Clock::now();
            log::Info("autotest: game shown after {:.1f} s; starting in {} s", Since(g_processStart), g_settle);
        }
        if (Since(g_firstIdle) < double(g_settle))
            return;
        g_setSpeed(*g_gameState, 4); // 0-based: speed 5
        if (gameSpeed && g_isPaused(gameSpeed))
            g_togglePause(idler);
        g_phase    = Phase::Running;
        g_runStart = g_lastUnpause = Clock::now();
        g_startDay                 = today;
        if (ScenarioRequested())
            RunScenario();
        if (g_console)
            RunConsole();
        log::Info("autotest: running {} days at speed 5", g_days);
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
    if (g_menuAfter > 0 && g_menuDone < g_menuCycles && done >= g_menuAfter) {
        ++g_menuDone;
        long rssPages = 0;
        if (std::ifstream statm("/proc/self/statm"); statm)
            statm >> rssPages >> rssPages;
        log::Info("autotest: exit to menu {} of {}; resident memory {} MB",
                  g_menuDone,
                  g_menuCycles,
                  rssPages * 4096 / (1024 * 1024));
        if (g_save) {
            const auto dir = g_dir->parent_path();
            if (std::ofstream out(dir / "continue_game.json", std::ios::trunc); out)
                out << "{\n\t\"title\":\t\"eu4cp autotest\",\n\t\"desc\":\t\"\",\n\t\"date\":\t\"\",\n\t\"filename\":\t\"save "
                       "games/"
                    << *g_save << "\"\n}\n";
        }
        log::Info("autotest: {} days done; exit to menu, then continue {}", done, g_save ? *g_save : "the last save");
        g_endGame(idler);
        g_oldIdler  = idler;
        *g_continue = true;
        g_phase     = Phase::Waiting;
        g_seenIdle  = false;
        return;
    }
    if (done >= g_days && g_saveAs) {
        if (gameSpeed && !g_isPaused(gameSpeed))
            g_togglePause(idler);
        g_saveFile = new std::filesystem::path(g_dir->parent_path() / "save games" / (*g_saveAs + ".eu4"));
        std::error_code ec;
        std::filesystem::remove(*g_saveFile, ec);
        std::string name = *g_saveAs;
        const std::vector<std::string> folder;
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
    if (gameSpeed && g_isPaused(gameSpeed) && Since(g_lastUnpause) > 1.0) {
        g_togglePause(idler);
        g_lastUnpause = Clock::now();
        ++g_unpauses;
    }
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
        if (key == "menu_cycles" && value > 0)
            g_menuCycles = value;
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
                      GameFn::CInGameIdler_TogglePauseNoGUI,
                      GameFn::CGameState_SetGamespeed,
                      GameFn::CGameSpeed_IsActuallyPaused,
                      GameFn::CGregorianDate_GetTotalDays,
                      GameFn::CApplication_AccessInstance,
                      GameFn::CApplication_DoQuitNextUpdate})
        if (!g.Has(fn))
            return log::Error("autotest: {} not found; no autotest", GameFnId(fn));
    if (!g.Has(GameVar::CCurrentGameState_pInstance) || !g.Has(GameField::CGameState_Date) ||
        !g.Has(GameField::CInGameIdler_GameSpeed))
        return log::Error("autotest: game state fields not known; no autotest");

    g_togglePause     = reinterpret_cast<VoidFn>(g.Get(GameFn::CInGameIdler_TogglePauseNoGUI));
    g_setSpeed        = reinterpret_cast<SpeedFn>(g.Get(GameFn::CGameState_SetGamespeed));
    g_isPaused        = reinterpret_cast<PausedFn>(g.Get(GameFn::CGameSpeed_IsActuallyPaused));
    g_totalDays       = reinterpret_cast<DaysFn>(g.Get(GameFn::CGregorianDate_GetTotalDays));
    g_app             = reinterpret_cast<AppFn>(g.Get(GameFn::CApplication_AccessInstance));
    g_quit            = reinterpret_cast<VoidFn>(g.Get(GameFn::CApplication_DoQuitNextUpdate));
    g_gameState       = g.As<void*>(GameVar::CCurrentGameState_pInstance);
    g_dateOffset      = size_t(g.Offset(GameField::CGameState_Date));
    g_gameSpeedOffset = size_t(g.Offset(GameField::CInGameIdler_GameSpeed));

    if (g_menuAfter > 0) {
        if (!g.Has(GameFn::CInGameIdler_EndGame) || !g.Has(GameVar::g_bContinue))
            return log::Error("autotest: exit to menu not available; no autotest");
        g_endGame  = reinterpret_cast<EndGameFn>(g.Get(GameFn::CInGameIdler_EndGame));
        g_continue = g.As<bool>(GameVar::g_bContinue);
    }
    if (g_saveAs) {
        if (!g.Has(GameFn::EU4SaveGameHelper_HandleLocalSave))
            return log::Error("autotest: cannot save; no autotest");
        g_localSave = reinterpret_cast<LocalSaveFn>(g.Get(GameFn::EU4SaveGameHelper_HandleLocalSave));
    }

    if (g_scenario)
        SetScenario(*g_scenario, g);
    if (g_console) {
        if (!g.Has(GameFn::CConsoleCmdManager_Execute) || !g.Has(GameVar::CConsoleCmdManager_pInstance))
            return log::Error("autotest: cannot run console commands; no autotest");
        g_consoleExecute = reinterpret_cast<ConsoleExecuteFn>(g.Get(GameFn::CConsoleCmdManager_Execute));
        g_consoleManager = g.As<void*>(GameVar::CConsoleCmdManager_pInstance);
    }

    auto* hooks = new HookSet(); // kept for the life of the process
    hooks->Add(g.Get(GameFn::CInGameIdler_Idle), &IdleDetour, &g_idle, "CInGameIdler::Idle");
    if (!hooks->Ok() || !hooks->Install())
        return log::Error("autotest: hook not installed; no autotest");
    log::Info("autotest: requested: {} days at speed 5, timeout {} s{}{}",
              g_days,
              g_timeout,
              g_menuAfter > 0 ? ", exit to menu and continue after " + std::to_string(g_menuAfter) + " days" : "",
              g_saveAs ? ", then save as " + *g_saveAs : "");
}

} // namespace eu4cp::autotest
