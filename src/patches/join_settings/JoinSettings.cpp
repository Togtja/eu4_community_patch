// join_settings: says why a multiplayer game could not be joined when it is about this patch, and offers to fix it.
//
// The joining player's game gets the host's version, compares it with its own and, if they differ, keeps it
// (CSession::SetBadVersion) and says "The host has another version of the game!". The patch's part of that text is
// readable (session::Fingerprint), so the runtime compares the two there (Runtime.cpp, session::CompareVersions) and this
// patch asks the player, with the next frame of the menu, whether to take over the host's multiplayer settings.

#include <atomic>
#include <optional>
#include <string>
#include <vector>

#include "core/Log.h"
#include "core/Runtime.h"
#include "core/Session.h"
#include "core/SettingsCode.h"
#include "game/Dialog.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::join_settings {
namespace {

const std::atomic<bool>* g_on = nullptr; // PatchContext::on
bool On() {
    return g_on->load(std::memory_order_relaxed);
}

using IdleFn                      = void (*)(void* frontEnd, bool arg);
IdleFn g_idle                     = nullptr;
std::vector<SettingValue>* g_take = nullptr; // what Yes saves; heap: no dynamic initialisers in this library

constexpr char kHowToInstall[] = "https://github.com/Togtja/eu4_community_patch#install";

// They count from the next session on, so the player only has to join again.
void TakeOver() {
    if (SaveSettings(*g_take))
        log::Info("join_settings: the host's settings are taken over; the player can join again");
    else
        log::Error("join_settings: the settings were not saved; nothing is changed");
}
void OpenPage() {
    if (!platform::OpenWebPage(kHowToInstall))
        log::Warn("join_settings: the web browser could not be opened");
}

void Explain(const session::Refusal& r) {
    using game::dialog::Text;
    const std::string title = Text("EU4CP_JOIN_TITLE", "Community Patch: not the same settings");
    log::Info("join_settings: refused; the host has {} {}, this player {} {}",
              r.hostVersion.empty() ? "no multiplayer switches" : r.hostVersion,
              r.hostCode,
              r.ownVersion.empty() ? "no multiplayer switches" : r.ownVersion,
              r.ownCode);
    if (!r.hostVersion.empty() && r.hostVersion != EU4CP_VERSION)
        return game::dialog::Ask(title,
                                 Text("EU4CP_JOIN_VERSION_TEXT",
                                      "The host has version {HOST} of the Community Patch, you have {OWN}. Both need the same "
                                      "one.\n\nOpen the page that shows how to install it?",
                                      {{"{HOST}", r.hostVersion}, {"{OWN}", EU4CP_VERSION}}),
                                 &OpenPage);
    if (r.hostCode.empty()) { // only the main switch: the others stay as the player had them
        *g_take = {{"multiplayer", "enabled", "0"}};
        return game::dialog::Ask(title,
                                 Text("EU4CP_JOIN_WITHOUT_TEXT",
                                      "The host plays without the Community Patch's multiplayer switches, and you have them on "
                                      "({OWN}).\n\nTurn them off? You can then join again.",
                                      {{"{OWN}", r.ownCode}}),
                                 &TakeOver);
    }
    const auto settings = code::ParseMultiplayer(r.hostCode);
    if (!settings)
        return log::Warn("join_settings: the host's code {} is not one this version knows", r.hostCode);
    *g_take = *settings;
    game::dialog::Ask(
        title,
        Text("EU4CP_JOIN_SETTINGS_TEXT",
             "The host plays with other multiplayer settings of the Community Patch.\n\nHost: {HOST}\nYou: {OWN}\n\n"
             "Use the host's settings? You can then join again.",
             {{"{HOST}", r.hostCode}, {"{OWN}", r.ownCode.empty() ? Text("EU4CP_JOIN_OFF", "off") : r.ownCode}}),
        &TakeOver);
}

void IdleDetour(void* frontEnd, bool arg) {
    g_idle(frontEnd, arg);
    if (const auto refusal = session::TakeRefusal(); refusal && On()) // taken in any case: an old one must not wait
        Explain(*refusal);
}

} // namespace

bool Install(PatchContext& ctx) {
    g_on = ctx.on;
    if (!game::dialog::Bind(ctx.game))
        return false;
    g_take = new std::vector<SettingValue>();
    return ctx.hooks.Add(ctx.game.Get(GameFn::CFrontEnd_Idle), &IdleDetour, &g_idle, "CFrontEnd::Idle");
}

} // namespace eu4cp::join_settings
