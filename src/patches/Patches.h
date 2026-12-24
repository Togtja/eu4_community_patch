#pragma once
// Patch registry. Every patch is one PatchDef in Patches.cpp; its code lives in its own folder, src/patches/<key>/
// with a short README.md, and only uses core/ and game/ (never platform/<os>/).

#include <atomic>
#include <filesystem>
#include <span>

#include "core/Config.h"
#include "core/Hook.h"
#include "core/Session.h"
#include "game/GameBinding.h"

namespace eu4cp {

// How a patch relates to the simulation; decides when it may run in multiplayer (see PLAN.md).
enum class PatchClass {
    Diagnostic, // observes only (measurement)
    Local,      // same game results as vanilla; allowed in MP
    Simulation, // changes game results or their timing; MP only when every peer runs the same setting
};

const char* PatchClassName(PatchClass cls);

struct PatchContext {
    const GameBinding& game;
    const Config& config;
    HookSet& hooks;                // add hooks here; the runtime installs them after Install() returns true
    std::filesystem::path dataDir; // where the patch may write its own files (platform::DataDirectory())
    std::filesystem::path gameDir; // the game's install folder (read-only)
    // Simulation patches: their detours must act only while gate->active (see core/Session.h); null for the other
    // classes.
    const session::Gate* gate = nullptr;
    // Patches with `live`: their detours must do what the game does while this is false (see On()); never null. True
    // during install(); the setting's value follows before the hooks go in.
    const std::atomic<bool>* on = nullptr;
};

struct PatchDef {
    const char* key         = nullptr;       // setting name (id: [patches] key) and log name
    const char* topic       = "performance"; // the eu4cp.ini section it is written in (see DeclareSettings in Runtime.cpp)
    const char* description = nullptr;       // ini comment
    PatchClass cls          = PatchClass::Local;
    bool defaultOn          = false;
    // A bug fix (Simulation class): written under [fixes]; defaultOn applies to its single-player switch and to its
    // multiplayer.<patch> switch (which acts only with multiplayer = 1, where every player has the same settings).
    bool bugFix = false;
    // Can be switched while the game runs (PatchContext::on): installed at every start, on or off. Simulation patches
    // always can (their gate). The others work only while the game starts, or change something once: they are installed
    // if they are on at the start, and a change waits for the next one.
    bool live = false;
    std::span<const GameFn> needs;          // game functions that must resolve, else the patch stays off
    std::span<const GameVar> needsVars;     // game variables that must resolve, else the patch stays off
    std::span<const GameField> needsFields; // field offsets that must be known, else the patch stays off
    // Another patch's key (earlier in AllPatches()): turned on with this one, whatever its own setting; if it is not
    // installed, this one stays off too.
    const char* needsPatch          = nullptr;
    void (*declareOptions)(Config&) = nullptr; // optional: options declared in section `key`, written as key.option
    bool (*install)(PatchContext&)  = nullptr;
    void (*switched)(bool on)       = nullptr; // optional, live patches: called with every value of `on`, main thread
    void (*report)()                = nullptr; // optional: log a summary (called at the main menu, see ReportInstalledPatches)
};

// Whether a changed setting acts at once (a multiplayer.* switch: from the next multiplayer game).
bool ActsAtOnce(const PatchDef& p);

// Logs the summary of every installed patch that is on and has one. Called by measure when the main menu is first shown.
void ReportInstalledPatches();

namespace autotest {
// Installs the self-driving benchmark when <dataDir>/autotest.ini exists (see Autotest.cpp); deletes that file.
void InstallIfRequested(const GameBinding& game, const std::filesystem::path& dataDir);
} // namespace autotest

std::span<const PatchDef> AllPatches();

// --- patch entry points ---
namespace save_compress {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace save_compress
namespace save_numbers {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace save_numbers
namespace measure {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Switched(bool on);
} // namespace measure
namespace modifiers_fast {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace modifiers_fast
namespace frame_interval {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Switched(bool on);
void Report();
} // namespace frame_interval
namespace music_parallel {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace music_parallel
namespace trigger_ranks {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace trigger_ranks
namespace diplomacy_change_monthly {
bool Install(PatchContext& ctx);
void Report();
} // namespace diplomacy_change_monthly
namespace monthly_skip_dead_tags {
bool Install(PatchContext& ctx);
void Report();
} // namespace monthly_skip_dead_tags
namespace estates_monthly_validity {
bool Install(PatchContext& ctx);
void Report();
} // namespace estates_monthly_validity
namespace fix_support_independence_crash {
bool Install(PatchContext& ctx);
void Report();
} // namespace fix_support_independence_crash
namespace fix_reset_leaks {
bool Install(PatchContext& ctx);
void Report();
} // namespace fix_reset_leaks
namespace fix_subject_modifier_leak {
bool Install(PatchContext& ctx);
void Report();
} // namespace fix_subject_modifier_leak
namespace tradition_refresh {
bool Install(PatchContext& ctx);
void Report();
} // namespace tradition_refresh
namespace join_settings {
bool Install(PatchContext& ctx);
} // namespace join_settings

namespace sharp_text {
bool Install(PatchContext& ctx);
void Report();
} // namespace sharp_text
namespace sharp_pictures {
bool Install(PatchContext& ctx);
} // namespace sharp_pictures
namespace ui_scale {
bool Install(PatchContext& ctx);
} // namespace ui_scale
namespace tall_windows {
bool Install(PatchContext& ctx);
} // namespace tall_windows
namespace update_notice {
bool Install(PatchContext& ctx);
} // namespace update_notice
namespace choose_font {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
} // namespace choose_font
namespace choose_screen {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
} // namespace choose_screen
namespace settings_menu {
bool Install(PatchContext& ctx);
void Report();
} // namespace settings_menu

namespace menu_no_restart {
bool Install(PatchContext& ctx);
void Switched(bool on);
} // namespace menu_no_restart
namespace borderless_fullscreen {
bool Install(PatchContext& ctx);
} // namespace borderless_fullscreen
namespace menu_intro {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
} // namespace menu_intro
namespace zip_libdeflate {
void DeclareOptions(Config& config);
bool Install(PatchContext& ctx);
void Report();
} // namespace zip_libdeflate

} // namespace eu4cp
