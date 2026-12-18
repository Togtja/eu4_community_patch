// menu_intro: the main menu's intro played faster.
//
// After start-up the main menu runs an intro driven by three NFrontend defines (common/defines.lua): TIME_FROZEN
// (the camera holds still; CFrontEnd::ShowBackground), GUI_START_MOVE_TIME (the menu panels start sliding in -
// CFrontEnd::Idle / UpdateStuff; this is when CFrontEndState::Show runs) and FADE_IN_DONE_TIME (the fade-in ends;
// CFrontEnd::Idle). Nothing else reads them (the other NFrontend timings are loaded but unused). With the game's
// 1.0 / 1.4 / 2.2 s the menu is usable ~1.5 s after loading is done.
//
// The patch multiplies the three by [menu_intro] scale each time NDefines::LoadDefines has set them: same sequence,
// shorter. scale = 0 turns the intro off. TIME_FROZEN (a cap: timer = min(timer, it)) and GUI_START_MOVE_TIME
// (compared: timer > it) work at 0; FADE_IN_DONE_TIME is a divisor in CFrontEnd::Idle ((it - timer) / it), so it is
// never set below kMinFade. Only memory changes: defines.lua, and so the checksum, are untouched; the game's rules never read
// these.

#include <algorithm>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::menu_intro {
namespace {

using LoadFn             = void (*)(const char* file, bool arg);
LoadFn g_load            = nullptr;
double g_scale           = 0.0;
constexpr float kMinFade = 0.001f; // seconds; FADE_IN_DONE_TIME is divided by

struct Define {
    float* value;
    const char* name;
    float minimum;
    float written; // what the patch last stored; a different value means the game has just loaded it again
};
Define g_defines[3] = {};

void LoadDetour(const char* file, bool arg) {
    g_load(file, arg);
    for (Define& d : g_defines) {
        if (!d.value || *d.value == d.written)
            continue;
        const float before = *d.value;
        d.written = *d.value = std::max(d.minimum, float(before * g_scale));
        log::Info("menu_intro: {} {:.2f} s -> {:.2f} s", d.name, before, d.written);
    }
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("menu_intro",
                   "scale",
                   "0",
                   "intro length: 0 = no intro, 1 = the game's full intro, in between = a shorter one");
}

bool Install(PatchContext& ctx) {
    g_scale       = std::clamp(ctx.config.GetDouble("menu_intro", "scale"), 0.0, 1.0);
    const auto& g = ctx.game;
    g_defines[0]  = {g.As<float>(GameVar::NFrontend_TIME_FROZEN), "TIME_FROZEN", 0.0f, -1.0f};
    g_defines[1]  = {g.As<float>(GameVar::NFrontend_GUI_START_MOVE_TIME), "GUI_START_MOVE_TIME", 0.0f, -1.0f};
    g_defines[2]  = {g.As<float>(GameVar::NFrontend_FADE_IN_DONE_TIME), "FADE_IN_DONE_TIME", kMinFade, -1.0f};
    ctx.hooks.Add(g.Get(GameFn::NDefines_LoadDefines), &LoadDetour, &g_load, "NDefines::LoadDefines");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::menu_intro
