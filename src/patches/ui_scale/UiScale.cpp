// ui_scale: the interface as large on a 2K or 4K screen as it is on a 1080p one.
//
// The game can scale its whole interface (settings.txt: game_ui_scale; "GUI Scale (TEST)" in the video settings), with
// any mod's interface too, but starts at 1.0 on every screen. This patch replaces a scale of 1.0 with the one that suits
// the resolution, and all of the game, its settings window included, then goes by it. It does so once the game has made
// its window: a borderless one takes the desktop's resolution, whatever settings.txt says. Nothing uses the scale before.
//
// The game saves the scale with its other settings, so the patch remembers which one it chose: that one still counts as
// automatic at the next start, for example with another resolution. Any other is the player's own choice and is kept.
// CGraphicsSettings::InitPostRead, where the game has read its settings, limits the scale to what the resolution allows
// (1.5 at 1920x1080), so what is left of the remembered one after that limit counts as automatic too.
//
// A mod can have made the interface larger already (Proper 2K UI does, by 1.2). The patch sees that by the size of its
// standard button and scales by that much less.
//
// Tooltips: above 1440 pixels of height the game puts them twice as far from the mouse pointer (tooltip_offset_big in
// frontend.gui instead of tooltip_offset_small), meant for an interface that isn't scaled. The scale enlarges that
// distance again, but not the pointer. So the patch lets the game take the small distance and divides it by the scale.

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <string>
#include <utility>

#include "core/CompanionMod.h"
#include "core/GuiScale.h"
#include "core/Log.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::ui_scale {
namespace {

constexpr int kUnscaled = 1000; // CFixedPoint: thousandths

struct {
    ptrdiff_t resolution, guiScale;
} f;

using InitPostReadFn          = void (*)(void* settings);
InitPostReadFn g_initPostRead = nullptr;
// CWindowId by value: in rax on Linux, through a hidden pointer, the first argument, on Windows. Both are passed on.
using CreateWindowFn          = void* (*)(void* first, void* second);
CreateWindowFn g_createWindow = nullptr;
void* g_settings              = nullptr; // read, and the scale not chosen yet
bool g_automatic              = false;
// The scale the patch chose last. A std::string: Install runs before globals that need a constructor are made.
constinit std::string g_file;
int g_scale = kUnscaled; // in use, whoever chose it

// CVector2<int> by value: in rax on Linux, through a hidden pointer after `this` on Windows.
#ifdef _WIN32
using TooltipPositionFn = void* (*)(const void* controller, void* result, const void* mouse);
#else
using TooltipPositionFn = uint64_t (*)(const void* controller, const void* mouse);
#endif
TooltipPositionFn g_tooltipPosition = nullptr;
int* g_tooltipOffset                = nullptr; // x, y
int* g_bigOffsetAbove               = nullptr;
bool g_offsetScaled                 = false;

int Remembered() {
    int scale = 0;
    std::ifstream(std::filesystem::path(g_file)) >> scale;
    return scale;
}

int EnlargedByMods() {
    int most = kUnscaled;
    for (const auto& folder : companion::EnabledFolders(platform::GameUserDirectory(), platform::CommandLine())) {
        std::array<char, 20> start{};
        std::ifstream in(folder / kStandardButton, std::ios::binary);
        if (in.read(start.data(), start.size()))
            most = std::max(most, ButtonEnlargement({start.data(), start.size()}));
    }
    return most;
}

template<typename... Args>
auto TooltipPositionDetour(Args... args) {
    if (g_scale > kUnscaled && !g_offsetScaled) {
        *g_bigOffsetAbove = std::numeric_limits<int>::max();
        g_tooltipPosition(args...); // the first call fills in the distance
        for (int* v : {g_tooltipOffset, g_tooltipOffset + 1})
            *v = *v * kUnscaled / g_scale;
        g_offsetScaled = true;
    }
    return g_tooltipPosition(args...);
}

int& GuiScale(void* settings) {
    return *reinterpret_cast<int*>(static_cast<char*>(settings) + f.guiScale);
}

// The scale as the game limits it for the resolution.
int Limited(void* settings, int scale) {
    int& current    = GuiScale(settings);
    const int saved = std::exchange(current, scale);
    g_initPostRead(settings);
    return std::exchange(current, saved);
}

void InitPostReadDetour(void* settings) {
    g_initPostRead(settings);
    const int scale      = GuiScale(settings);
    const int remembered = Remembered();
    g_automatic          = scale == kUnscaled || (remembered > 0 && scale == Limited(settings, remembered));
    g_settings           = settings;
}

void ChooseScale(void* settings) {
    const auto* size = reinterpret_cast<const int*>(static_cast<char*>(settings) + f.resolution);
    int& scale       = GuiScale(settings);
    if (!g_automatic) {
        scale = Limited(settings, scale);
        log::Info("ui_scale: GUI scale {:.1f} from the video settings is kept", scale / 1000.0);
        return;
    }
    const int enlarged = EnlargedByMods();
    scale              = Limited(settings, SuggestedGuiScale(size[0], size[1], enlarged));
    log::Info("ui_scale: GUI scale {:.1f} for {}x{}{}",
              scale / 1000.0,
              size[0],
              size[1],
              enlarged > kUnscaled ? std::format(" and a mod's interface that is {:.1f} times as large", enlarged / 1000.0) : "");
    if (scale != Remembered() && !(std::ofstream(std::filesystem::path(g_file)) << scale << '\n'))
        log::Warn("ui_scale: cannot write {}", g_file);
}

void* CreateWindowDetour(void* first, void* second) {
    void* window = g_createWindow(first, second);
    if (void* settings = std::exchange(g_settings, nullptr)) {
        ChooseScale(settings);
        g_scale = GuiScale(settings);
    }
    return window;
}

} // namespace

bool Install(PatchContext& ctx) {
    f      = {ctx.game.Offset(GameField::CGraphicsSettings_Resolution), ctx.game.Offset(GameField::CGraphicsSettings_GuiScale)};
    g_file = (ctx.dataDir / "ui_scale.txt").string();
    ctx.hooks.Add(ctx.game.Get(GameFn::CGraphicsSettings_InitPostRead),
                  &InitPostReadDetour,
                  &g_initPostRead,
                  "CGraphicsSettings::InitPostRead");
    ctx.hooks.Add(ctx.game.Get(GameFn::CApplication_CreateApplicationWindow),
                  &CreateWindowDetour,
                  &g_createWindow,
                  "CApplication::CreateApplicationWindow");
    g_tooltipOffset  = ctx.game.As<int>(GameVar::CTooltipViewController_Offset);
    g_bigOffsetAbove = ctx.game.As<int>(GameVar::CTooltipViewController_BigOffsetAbove);
    ctx.hooks.Add(ctx.game.Get(GameFn::CTooltipViewController_GetAdjustedTooltipPosition),
                  static_cast<TooltipPositionFn>(&TooltipPositionDetour),
                  &g_tooltipPosition,
                  "CTooltipViewController::GetAdjustedTooltipPosition");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::ui_scale
