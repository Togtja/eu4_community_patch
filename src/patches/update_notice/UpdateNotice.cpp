// update_notice: a yes/no dialog in the main menu when a newer version of the patch is out.
//
// Start() has compared this version with the one the companion mod names (core/CompanionMod.h). The dialog is the game's
// own (NDialog::ShowConfirm), opened once the main menu has run for two seconds, so not while the game goes straight on
// into a save (-continuelastsave) or is still fading in. Yes opens the web page that shows how to update. Each version is
// told once: which was told is kept beside the mod's own note.

#include <chrono>
#include <string>

#include "core/CompanionMod.h"
#include "core/Log.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::update_notice {
namespace {

using Clock      = std::chrono::steady_clock;
using IdleFn     = void (*)(void* frontEnd, bool arg);
using LocalizeFn = void (*)(game::GameString* out, const char* key, const void* pairs, int count);
using ConfirmFn  = void* (*)(const game::GameName& title,
                             const game::GameName& text,
                             bool,
                             const game::GameCallback& yes,
                             const game::GameCallback& no);

constexpr char kHowToUpdate[] = "https://github.com/Togtja/eu4_community_patch#install";

IdleFn g_idle          = nullptr;
LocalizeFn g_localize  = nullptr;
ConfirmFn g_confirm    = nullptr;
const bool* g_continue = nullptr; // the menu is about to continue a save
bool g_done            = false;
bool g_inMenu          = false;
constinit Clock::time_point g_menuSince{};
std::filesystem::path* g_dataDir = nullptr; // heap: no dynamic initialisers in this library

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

void Tell() {
    const std::string& version = companion::NewerVersion();
    std::string text = Text("EU4CP_UPDATE_TEXT",
                            "Version {NEW} of the Community Patch is out. You have version {OLD}.\n\nTo update, run the "
                            "installer again. Open the page that shows how?");
    Replace(text, "{NEW}", version);
    Replace(text, "{OLD}", EU4CP_VERSION);
    const std::string title = Text("EU4CP_UPDATE_TITLE", "Community Patch update");
    const game::GameCallback yes(&OpenPage), no(&Nothing);
    g_confirm(game::GameName(title), game::GameName(text), true, yes, no);
    companion::RememberTold(*g_dataDir, version);
    log::Info("update_notice: told about version {}", version);
}

void IdleDetour(void* frontEnd, bool arg) {
    g_idle(frontEnd, arg);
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
    Tell();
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
    g_continue = g.As<bool>(GameVar::g_bContinue);
    ctx.hooks.Add(g.Get(GameFn::CFrontEnd_Idle), &IdleDetour, &g_idle, "CFrontEnd::Idle");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::update_notice
