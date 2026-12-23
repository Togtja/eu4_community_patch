// update_notice: tells in the main menu that a newer version of the patch is out, and installs it.
//
// Start() has compared this version with the one the companion mod names (core/CompanionMod.h). The main menu's icon
// (settings_menu) then looks different; clicking it opens the game's own yes/no dialog (NDialog::ShowConfirm). If the
// mod carries the update (core/Update.h), Yes installs it and a second dialog offers to restart the game; else Yes opens
// the web page that shows how to update. Nothing opens by itself.

#include <string>
#include <utility>

#include "core/CompanionMod.h"
#include "core/Log.h"
#include "core/Update.h"
#include "game/Dialog.h"
#include "patches/Patches.h"
#include "patches/update_notice/UpdateNotice.h"
#include "platform/Platform.h"

namespace eu4cp::update_notice {
namespace {

using IdleFn = void (*)(void* frontEnd, bool arg);

constexpr char kHowToUpdate[] = "https://github.com/Togtja/eu4_community_patch#install";

IdleFn g_idle  = nullptr;
bool g_ready   = false; // installed, so there is something to tell
bool g_updated = false; // the new version is in place and starts with the next start of the game

// The next dialog. One is not opened from within another's button: that one is still closing.
enum class Question { Nothing, Update, Restart, Failed };
Question g_ask = Question::Nothing;

std::string Text(const char* key, const char* fallback) {
    return game::dialog::Text(key, fallback, {{"{NEW}", companion::NewerVersion()}, {"{OLD}", EU4CP_VERSION}});
}

void OpenPage() {
    log::Info("update_notice: opening {}", kHowToUpdate);
    if (!platform::OpenWebPage(kHowToUpdate))
        log::Warn("update_notice: the web browser could not be opened");
}

void InstallUpdate() {
    std::string error;
    const auto target   = platform::ModuleDirectory();
    const auto& package = update::Available();
    if (package && update::Install(*package, target, error)) {
        log::Info("update_notice: version {} installed in {}", companion::NewerVersion(), target.string());
        g_updated = true;
        g_ask     = Question::Restart;
    }
    else {
        log::Error("update_notice: the update was not installed: {}", error);
        g_ask = Question::Failed;
    }
}

void Show(const char* key, const char* fallback, void (*yesAction)()) {
    game::dialog::Ask(Text("EU4CP_UPDATE_TITLE", "Community Patch update"), Text(key, fallback), yesAction);
}

void OpenDialog(Question ask) {
    const bool carried = update::Available().has_value();
    switch (ask) {
        case Question::Nothing: return;
        case Question::Update:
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
            return;
        case Question::Restart:
            return Show("EU4CP_UPDATE_DONE_TEXT",
                        "Version {NEW} of the Community Patch is installed. It takes effect the next time the game starts.\n\n"
                        "Restart the game now?",
                        &game::dialog::RestartGame);
        case Question::Failed:
            return Show("EU4CP_UPDATE_FAILED_TEXT",
                        "Version {NEW} could not be installed; you still have version {OLD}. The reason is in eu4cp.log.\n\nOpen "
                        "the page that shows how to install it yourself?",
                        &OpenPage);
    }
}

void IdleDetour(void* frontEnd, bool arg) {
    g_idle(frontEnd, arg);
    OpenDialog(std::exchange(g_ask, Question::Nothing));
}

} // namespace

bool Pending() {
    return g_ready;
}

std::string Tooltip() {
    return g_updated ? Text("EU4CP_UPDATED_TIP", "Version {NEW} starts with the next start of the game.") :
                       Text("EU4CP_UPDATE_TIP", "Version {NEW} of the Community Patch is out; you have {OLD}.");
}

void Ask() {
    g_ask = g_updated ? Question::Restart : Question::Update;
}

bool Install(PatchContext& ctx) {
    if (companion::NewerVersion().empty())
        return true; // nothing to tell: the game stays untouched
    if (!game::dialog::Bind(ctx.game))
        return false;
    g_ready = ctx.hooks.Add(ctx.game.Get(GameFn::CFrontEnd_Idle), &IdleDetour, &g_idle, "CFrontEnd::Idle");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::update_notice
