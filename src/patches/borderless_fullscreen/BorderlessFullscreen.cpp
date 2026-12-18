// borderless_fullscreen: the borderless window made as SDL's "fullscreen desktop" window.
//
// With borderless=yes in settings.txt, CApplication::CreateApplicationWindow makes a window the size of the desktop
// with SDL_WINDOW_BORDERLESS only. The window manager is not told the window is fullscreen, so on KDE (and other
// desktops with panels) the taskbar stays in front of the game. SDL_WINDOW_FULLSCREEN_DESKTOP keeps the desktop's
// video mode (no mode change, as borderless) and marks the window fullscreen. The game uses that mode itself, in
// CApplication::HandleToggleFullscreen. The patch adds it in SDL's own SDL_CreateWindow (the _REAL implementation:
// the exported SDL_CreateWindow goes through SDL's function table, which SDL fills at its first call).
//
// A fullscreen window is minimised by this SDL when it loses focus (alt-tab, a click on another screen), unless the
// hint SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS is 0; a borderless window never was. So the patch sets that hint, at override
// priority, for the window it makes fullscreen.

#include <cstdint>

#include "core/Log.h"
#include "patches/Patches.h"

namespace eu4cp::borderless_fullscreen {
namespace {

constexpr uint32_t kFullscreen        = 0x1;    // SDL_WINDOW_FULLSCREEN
constexpr uint32_t kBorderless        = 0x10;   // SDL_WINDOW_BORDERLESS
constexpr uint32_t kFullscreenDesktop = 0x1001; // SDL_WINDOW_FULLSCREEN_DESKTOP

using CreateWindowFn          = void* (*)(const char* title, int x, int y, int w, int h, uint32_t flags);
CreateWindowFn g_createWindow = nullptr;
using SetHintFn               = int (*)(const char* name, const char* value, int priority);
SetHintFn g_setHint           = nullptr;
constexpr int kHintOverride   = 2; // SDL_HINT_OVERRIDE

void* CreateWindowDetour(const char* title, int x, int y, int w, int h, uint32_t flags) {
    if ((flags & kBorderless) && !(flags & kFullscreen)) {
        flags |= kFullscreenDesktop;
        g_setHint("SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS", "0", kHintOverride);
        log::Info("borderless_fullscreen: the {}x{} borderless window is made as a fullscreen desktop window", w, h);
    }
    return g_createWindow(title, x, y, w, h, flags);
}

} // namespace

bool Install(PatchContext& ctx) {
    g_setHint = reinterpret_cast<SetHintFn>(ctx.game.Get(GameFn::SDL_SetHintWithPriority_REAL));
    ctx.hooks.Add(ctx.game.Get(GameFn::SDL_CreateWindow_REAL), &CreateWindowDetour, &g_createWindow, "SDL_CreateWindow");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::borderless_fullscreen
