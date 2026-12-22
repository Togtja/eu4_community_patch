// update_notice: a yes/no dialog in the main menu when a newer version of the patch is out.
//
// Start() has compared this version with the one the companion mod names (core/CompanionMod.h). The dialog is the game's
// own (NDialog::ShowConfirm), opened once the main menu has run for two seconds, so not while the game goes straight on
// into a save (-continuelastsave) or is still fading in. If the mod carries the update (core/Update.h), Yes installs it
// and a second dialog offers to restart the game; else Yes opens the web page that shows how to update. Each version is
// asked about once: which was is kept beside the mod's own note.

#include <chrono>
#include <string>
#include <utility>

#include "core/CompanionMod.h"
#include "core/Log.h"
#include "core/Update.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::update_notice {
namespace {

using Clock      = std::chrono::steady_clock;
using IdleFn     = void (*)(void* frontEnd, bool arg);
using LocalizeFn = void (*)(game::GameString* out, const char* key, const void* pairs, int count);
using AppFn      = void* (*)();
using RestartFn  = void (*)(void* app, const void* arguments); // const CArray<CString>&
using ConfirmFn  = void* (*)(const game::GameName& title,
                             const game::GameName& text,
                             bool,
                             const game::GameCallback& yes,
                             const game::GameCallback& no);

constexpr char kHowToUpdate[] = "https://github.com/Togtja/eu4_community_patch#install";

IdleFn g_idle          = nullptr;
LocalizeFn g_localize  = nullptr;
ConfirmFn g_confirm    = nullptr;
RestartFn g_restart    = nullptr;
const bool* g_continue = nullptr; // the menu is about to continue a save
bool g_done            = false;
bool g_inMenu          = false;
constinit Clock::time_point g_menuSince{};
std::filesystem::path* g_dataDir = nullptr; // heap: no dynamic initialisers in this library
#ifdef _WIN32
void** g_appPointer = nullptr; // CApplication::AccessInstance is inlined there
#else
AppFn g_app = nullptr;
#endif

// The next dialog. One is not opened from within another's button: that one is still closing.
enum class Ask { Nothing, Update, Restart, Failed };
Ask g_ask = Ask::Nothing;

// The text of a localisation key; `fallback` if the patch's texts are not loaded (settings_menu is off).
std::string Text(const char* key, const char* fallback) {
    game::GameString text{};
    g_localize(&text, key, nullptr, 0);
    std::string result(text.Text());
    text.Free();
    return result == key ? fallback : result;
}

void Replace(std::string& text, const std::string& from, const std::string& to) {
    if (const auto at = text.find(from); at != std::string::npos)
        text.replace(at, from.size(), to);
}

void OpenPage() {
    log::Info("update_notice: opening {}", kHowToUpdate);
    if (!platform::OpenWebPage(kHowToUpdate))
        log::Warn("update_notice: the web browser could not be opened");
}
void Nothing() {}

void InstallUpdate() {
    std::string error;
    const auto target   = platform::ModuleDirectory();
    const auto& package = update::Available();
    if (package && update::Install(*package, target, error)) {
        log::Info("update_notice: version {} installed in {}", companion::NewerVersion(), target.string());
        g_ask = Ask::Restart;
    }
    else {
        log::Error("update_notice: the update was not installed: {}", error);
        g_ask = Ask::Failed;
    }
}

// As the game itself restarts from its menu: it keeps the arguments it was started with (a user folder) and adds these.
void RestartGame() {
    const game::GameName argument(std::string("-skiplauncher"));               // short: held in the string itself on Windows
    const game::GameName* list[3] = {&argument, &argument + 1, &argument + 1}; // a vector of one CString: begin, end, capacity
#ifdef _WIN32
    void* app = *g_appPointer;
#else
    void* app = g_app();
#endif
    log::Info("update_notice: restarting the game");
    if (app)
        g_restart(app, list);
}

void Show(const char* key, const char* fallback, void (*yesAction)()) {
    std::string text = Text(key, fallback);
    Replace(text, "{NEW}", companion::NewerVersion());
    Replace(text, "{OLD}", EU4CP_VERSION);
    const std::string title = Text("EU4CP_UPDATE_TITLE", "Community Patch update");
    const game::GameCallback yes(yesAction), no(&Nothing);
    g_confirm(game::GameName(title), game::GameName(text), true, yes, no);
}

void OpenDialog(Ask ask) {
    const bool carried = update::Available().has_value();
    switch (ask) {
        case Ask::Nothing: return;
        case Ask::Update:
            if (carried)
                Show(
                    "EU4CP_UPDATE_INSTALL_TEXT",
                    "Version {NEW} of the Community Patch is out. You have version {OLD}.\n\nThe Community Patch mod has brought "
                    "it along. Install it now?",
                    &InstallUpdate);
            else
                Show(
                    "EU4CP_UPDATE_TEXT",
                    "Version {NEW} of the Community Patch is out. You have version {OLD}.\n\nTo update, run the installer again. "
                    "Open the page that shows how?",
                    &OpenPage);
            companion::RememberTold(*g_dataDir, companion::NewerVersion());
            log::Info("update_notice: told about version {}{}",
                      companion::NewerVersion(),
                      carried ? "; it can be installed" : "");
            return;
        case Ask::Restart:
            return Show("EU4CP_UPDATE_DONE_TEXT",
                        "Version {NEW} of the Community Patch is installed. It takes effect the next time the game starts.\n\n"
                        "Restart the game now?",
                        &RestartGame);
        case Ask::Failed:
            return Show("EU4CP_UPDATE_FAILED_TEXT",
                        "Version {NEW} could not be installed; you still have version {OLD}. The reason is in eu4cp.log.\n\nOpen "
                        "the page that shows how to install it yourself?",
                        &OpenPage);
    }
}

void IdleDetour(void* frontEnd, bool arg) {
    g_idle(frontEnd, arg);
    OpenDialog(std::exchange(g_ask, Ask::Nothing));
    if (g_done)
        return;
    if (*g_continue) {
        g_inMenu = false;
        return;
    }
    if (!g_inMenu) {
        g_inMenu    = true;
        g_menuSince = Clock::now();
    }
    if (Clock::now() - g_menuSince < std::chrono::seconds(2))
        return;
    g_done = true;
    g_ask  = Ask::Update; // with the next frame
}

} // namespace

bool Install(PatchContext& ctx) {
    const std::string& version = companion::NewerVersion();
    if (version.empty() || companion::ToldVersion(ctx.dataDir) == version)
        return true; // nothing to tell: the game stays untouched
    const GameBinding& g = ctx.game;
    if (!game::BindHeap(g))
        return false;
    g_dataDir  = new std::filesystem::path(ctx.dataDir);
    g_localize = reinterpret_cast<LocalizeFn>(g.Get(GameFn::PdxLocalizeAndReplace));
    g_confirm  = reinterpret_cast<ConfirmFn>(g.Get(GameFn::NDialog_ShowConfirm));
    g_restart  = reinterpret_cast<RestartFn>(g.Get(GameFn::CApplication_Restart));
    g_continue = g.As<bool>(GameVar::g_bContinue);
#ifdef _WIN32
    g_appPointer = g.As<void*>(GameVar::CApplication_pInstance);
#else
    g_app = reinterpret_cast<AppFn>(g.Get(GameFn::CApplication_AccessInstance));
#endif
    ctx.hooks.Add(g.Get(GameFn::CFrontEnd_Idle), &IdleDetour, &g_idle, "CFrontEnd::Idle");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::update_notice
