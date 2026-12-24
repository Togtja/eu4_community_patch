// choose_screen: the game's window on the screen the player chose.
//
// CApplication::CreateApplicationWindow always asks SDL for screen 0, the desktop's main one: for its size, which a
// borderless window takes (SDL_GetDesktopDisplayMode), and as the place of any window (SDL_CreateWindow at
// SDL_WINDOWPOS_CENTERED, which can name a screen). The patch puts the chosen screen in both. The list of resolutions in
// the video settings follows by itself: the game asks for those of the screen its window is on.
//
// The choice is a row in the game's own video settings, above the GUI scale: a CSettingsItem, like the game's rows, with a
// type the game does not know, so its own Store and Load leave it alone. The patch stores it itself, in eu4cp.ini.
//
// The hooks are on SDL's implementations (_REAL): the exported functions go through SDL's function table, which SDL
// fills at its first call.

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/Runtime.h"
#include "game/Dialog.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "patches/settings_menu/Restart.h"

namespace eu4cp::choose_screen {
namespace {

using game::GameName;
using game::GameString;

constexpr int kCentred = 0x2FFF0000; // SDL_WINDOWPOS_CENTERED, on screen 0; the low bits are the screen

struct DisplayMode { // SDL_DisplayMode
    uint32_t format;
    int width, height;
    int refreshRate;
    void* driverData;
};

using DesktopModeFn         = int (*)(int screen, DisplayMode* mode);
using CreateWindowFn        = void* (*)(const char* title, int x, int y, int w, int h, uint32_t flags);
using CountFn               = int (*)();
using NameFn                = const char* (*)(int screen);
DesktopModeFn g_desktopMode = nullptr;
CreateWindowFn g_create     = nullptr;
CountFn g_count             = nullptr;
NameFn g_name               = nullptr;

int g_wanted  = 1; // from 1; what eu4cp.ini has
int g_current = 1;
// Install runs before globals that need a constructor are made.
constinit std::vector<std::string> g_screens; // their names

// The game's text has its own signs, so only plain ones: 'DP-4 27"', as SDL calls a screen on Linux, is "DP-4 27 in".
std::string Plain(const char* name) {
    std::string plain;
    for (; name != nullptr && *name != '\0' && plain.size() < 40; ++name) {
        const char c = *name;
        if (c == '"')
            plain += " in";
        else if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ' || c == '-' || c == '_' ||
                 c == '.')
            plain += c;
    }
    return plain;
}

// The chosen screen as SDL counts, from 0; the main one if the chosen one is not connected.
int Chosen() {
    if (g_screens.empty()) {
        const int count = g_count();
        for (int i = 0; i < count; ++i) {
            DisplayMode mode{};
            if (g_desktopMode(i, &mode) != 0)
                break; // the numbers have to stay SDL's
            g_screens.push_back(Plain(g_name(i)));
            log::Info("choose_screen: screen {}: {} {}x{}", i + 1, g_screens.back(), mode.width, mode.height);
        }
        g_current = g_wanted <= static_cast<int>(g_screens.size()) ? g_wanted : 1;
        if (g_current != g_wanted)
            log::Info("choose_screen: screen {} is not connected; the main one is used", g_wanted);
        else if (g_current != 1)
            log::Info("choose_screen: the game opens on screen {}", g_current);
    }
    return g_current - 1;
}

int DesktopModeDetour(int screen, DisplayMode* mode) {
    return g_desktopMode(screen == 0 ? Chosen() : screen, mode);
}

void* CreateDetour(const char* title, int x, int y, int w, int h, uint32_t flags) {
    if (x == kCentred && y == kCentred)
        x = y = kCentred | Chosen();
    return g_create(title, x, y, w, h, flags);
}

// ---- the row in the video settings ---------------------------------------------------------------------------------

constexpr int kRowType = 0x45344350; // none of the game's (0 to 15)

struct {
    int32_t window, vGetWindow, vGetListbox, vAddItem, itemSize, itemWindow, value, type, tooltipHandler, vTryGetTextBox;
} f;

using ScreenFn           = void (*)(void* settingsScreen);
using ItemCtorFn         = void (*)(void* item, int type, const void* values, int current); // const CArray<CString>&
using ItemFn             = void (*)(void* item);
using TooltipFn          = bool (*)(const void* handler, void* object, GameString* tooltip);
using ChangeStringFn     = void (*)(void* textBox, const GameName& text, bool);
ScreenFn g_setupVideo    = nullptr;
ScreenFn g_apply         = nullptr;
ItemCtorFn g_itemCtor    = nullptr;
ItemFn g_store           = nullptr;
TooltipFn g_tooltip      = nullptr;
ChangeStringFn g_setText = nullptr;
bool g_changed           = false; // since the last Apply, to another screen than the game is on

template<class T>
T& Field(void* object, int32_t offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
}
template<class Fn>
Fn Virtual(void* object, int32_t offset) {
    return Field<Fn>(Field<void*>(object, 0), offset);
}

// "2: DP-4". The value's place is narrow: a longer name is only in the tooltip.
std::string ShortName(size_t i) {
    const std::string word = g_screens[i].substr(0, g_screens[i].find(' '));
    return word.empty() || word.size() > 5 ? std::to_string(i + 1) : std::format("{}: {}", i + 1, word);
}

void AddRow(void* settingsScreen) {
    void* window = Field<void*>(settingsScreen, f.window);
    void* pane   = Virtual<void* (*)(void*, const GameName&, bool)>(
        window,
        f.vGetWindow)(window, GameName(std::string("menu_settings_VIDEO")), true);
    void* list =
        pane ? Virtual<void* (*)(void*, const GameName&)>(pane, f.vGetListbox)(pane, GameName(std::string("settings_listbox"))) :
               nullptr;
    if (!list)
        return log::Warn("choose_screen: the video settings have no list; no row there");
    std::vector<std::string> names; // GameName may point into them
    names.reserve(g_screens.size());
    for (size_t i = 0; i < g_screens.size(); ++i)
        names.push_back(ShortName(i));
    const std::vector<GameName> values(names.begin(), names.end());
    const GameName* array[3] = {values.data(), values.data() + values.size(), values.data() + values.size()};
    const int shown          = g_wanted <= static_cast<int>(values.size()) ? g_wanted : g_current;

    void* item = game::Allocate(static_cast<size_t>(f.itemSize));
    g_itemCtor(item, kRowType, static_cast<const void*>(array), shown - 1);
    void* itemWindow = Field<void*>(item, f.itemWindow);
    void* label      = nullptr;
    Virtual<bool (*)(void*, const char*, void**)>(itemWindow, f.vTryGetTextBox)(itemWindow, "settings_item_label", &label);
    const std::string text = game::dialog::Text("EU4CP_SCREEN", "Screen");
    if (label)
        g_setText(label, GameName(text), false);
    Virtual<void (*)(void*, void*, bool)>(list, f.vAddItem)(list, item, true);
    log::Info("choose_screen: row in the video settings, {} screens, on \"{}\"", values.size(), names[size_t(shown - 1)]);
}

// Before the game's rows, so that it is the first.
void SetupVideoDetour(void* settingsScreen) {
    if (g_screens.size() > 1)
        AddRow(settingsScreen);
    g_setupVideo(settingsScreen);
}

void StoreDetour(void* item) {
    const int shown = Field<int>(item, f.value), before = Field<int>(item, f.value + 4);
    g_store(item); // for our row it only remembers the value as stored
    // Only if it was changed: the saved one may just not be connected now.
    if (Field<int>(item, f.type) != kRowType || shown == before)
        return;
    g_wanted = shown + 1;
    if (!SaveSettings({{"choose_screen", "screen", std::to_string(g_wanted)}}))
        return;
    log::Info("choose_screen: screen {} from the next start of the game", g_wanted);
    g_changed = g_wanted != g_current;
}

void ApplyDetour(void* settingsScreen) {
    g_changed = false;
    g_apply(settingsScreen);
    if (std::exchange(g_changed, false))
        settings_menu::AskToRestart();
}

bool TooltipDetour(const void* handler, void* object, GameString* tooltip) {
    auto* item = static_cast<char*>(const_cast<void*>(handler)) - f.tooltipHandler;
    if (Field<int>(item, f.type) != kRowType)
        return g_tooltip(handler, object, tooltip);
    std::string text = game::dialog::Text("EU4CP_SCREEN_TIP", "The screen the game opens on, from its next start.");
    for (size_t i = 0; i < g_screens.size(); ++i)
        text += std::format("\n{}: {}", i + 1, g_screens[i]);
    tooltip->Assign(text);
    return true;
}

} // namespace

void DeclareOptions(Config& config) {
    config.Declare("choose_screen",
                   "screen",
                   "1",
                   "Chosen in the game's video settings. 1 = the main screen, as the unpatched game; 2, 3, ... = the others "
                   "(eu4cp.log lists them); the main one is used while the chosen one is not connected");
}

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    g_wanted      = static_cast<int>(std::clamp(ctx.config.GetInt("choose_screen", "screen"), 1L, 64L));
    g_count       = reinterpret_cast<CountFn>(g.Get(GameFn::SDL_GetNumVideoDisplays_REAL));
    g_name        = reinterpret_cast<NameFn>(g.Get(GameFn::SDL_GetDisplayName_REAL));
    f             = {g.Offset(GameField::CSettingsScreen_Window),
                     g.Offset(GameField::TWindow_vGetWindow),
                     g.Offset(GameField::TWindow_vGetListbox),
                     g.Offset(GameField::CListbox_vAddItem),
                     g.Offset(GameField::CSettingsItem_Size),
                     g.Offset(GameField::CSettingsItem_Window),
                     g.Offset(GameField::CSettingsItem_Value),
                     g.Offset(GameField::CSettingsItem_Type),
                     g.Offset(GameField::CSettingsItem_TooltipHandler),
                     g.Offset(GameField::TWindow_vTryGetInstantTextBox)};
    g_itemCtor    = reinterpret_cast<ItemCtorFn>(g.Get(GameFn::CSettingsItem_Ctor));
    g_setText     = reinterpret_cast<ChangeStringFn>(g.Get(GameFn::CInstantTextBox_ChangeString));
    if (!game::dialog::Bind(g))
        return false;
    ctx.hooks.Add(g.Get(GameFn::CSettingsScreen_SetupVideoPane),
                  &SetupVideoDetour,
                  &g_setupVideo,
                  "CSettingsScreen::SetupVideoPane");
    ctx.hooks.Add(g.Get(GameFn::CSettingsScreen_Apply), &ApplyDetour, &g_apply, "CSettingsScreen::Apply");
    ctx.hooks.Add(g.Get(GameFn::CSettingsItem_Store), &StoreDetour, &g_store, "CSettingsItem::Store");
    ctx.hooks.Add(g.Get(GameFn::CSettingsItem_GetToolTip), &TooltipDetour, &g_tooltip, "CSettingsItem::GetToolTip");
    ctx.hooks.Add(g.Get(GameFn::SDL_GetDesktopDisplayMode_REAL), &DesktopModeDetour, &g_desktopMode, "SDL_GetDesktopDisplayMode");
    ctx.hooks.Add(g.Get(GameFn::SDL_CreateWindow_REAL), &CreateDetour, &g_create, "SDL_CreateWindow");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::choose_screen
