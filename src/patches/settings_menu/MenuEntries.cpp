// The entries are interface types of the patch's own, made and attached (CFixedWindow::AttachObject) to the game's menu
// windows, so no interface file of the game or of a mod is replaced; they show and hide with those windows. They must
// be attached before the window is shown: showing it shows what is attached to it.
//
// Main menu: on the version box, which nearly every interface mod leaves where it is. In-game menu: its rows fill the
// frame, so they move a little closer together to make room for one more under Game Options. Their places are read from
// the menu itself, so this also fits menus that mods have scaled.

#include "patches/settings_menu/MenuEntries.h"

#include <cstring>
#include <fstream>
#include <vector>

#include "core/CompanionMod.h"
#include "core/Log.h"
#include "core/Svg.h"
#include "game/Gui.h"
#include "patches/update_notice/UpdateNotice.h"

namespace eu4cp::settings_menu::entries {
namespace {

using ShowFn         = void (*)(void* frontEndState);
using AttachObjectFn = void (*)(void* window, const game::GameName& name, void* object);
using LocalizeFn     = void (*)(game::GameString* out, const char* key, const void* pairs, int count);
struct Point { // CVector2<int>: passed in a register on both systems
    int32_t x, y;
};
using MoveToFn  = void (*)(void* button, Point to);
using ObserveFn = void (*)(void* observable, void* observer);

const char* const kPanel      = "mainmenu_panel_bottom";
const char* const kIcon       = "eu4cp_menu_icon";
const char* const kUpdateIcon = "eu4cp_update_icon";
const char* const kButton     = "eu4cp_settings_button";
const char* const kRow        = "eu4cp_settings_row";

constexpr int kIconSize = 36;
// clang-format off
constexpr char kIconPicture[] = {
#include "eu4cp_menu_icon.inc"
};
constexpr char kUpdatePicture[] = {
#include "eu4cp_update_icon.inc"
};
// clang-format on

ShowFn g_show                 = nullptr;
AttachObjectFn g_attachObject = nullptr;
LocalizeFn g_localize         = nullptr;
void (*g_openSettings)()      = nullptr;
int32_t g_tooltipHandler, g_observable, g_vAttachObserver, g_position, g_vMoveTo;
bool g_failed = false; // the main menu has no place for the entries

template<class Fn>
Fn Virtual(void* object, int32_t offset) {
    return *reinterpret_cast<Fn*>(*static_cast<char**>(object) + offset);
}
char* At(void* object, int32_t offset) {
    return static_cast<char*>(object) + offset;
}

// ---- tooltip and clicks (a CTooltipHandler and a CButtonObserver, as in SettingsMenu.cpp) -----------------------------

bool GetTooltip(const void*, void*, void* tooltip) {
    if (!tooltip)
        return false;
    std::string text;
    if (update_notice::Pending())
        text = update_notice::Tooltip();
    else {
        game::GameString localised{};
        g_localize(&localised, "EU4CP_MENU_ICON_TIP", nullptr, 0);
        text = localised.Text();
        localised.Free();
        if (text == "EU4CP_MENU_ICON_TIP") // no translation for this language
            text = "Community Patch {VERSION}";
        if (const auto at = text.find("{VERSION}"); at != std::string::npos)
            text.replace(at, std::strlen("{VERSION}"), EU4CP_VERSION);
    }
    game::GameString result{};
    result.Assign(text);
    static_cast<game::GameString*>(tooltip)->MoveFrom(result);
    return true;
}
bool False(const void*) {
    return false;
}
void* const kHandlerVtable[] = {
    reinterpret_cast<void*>(&GetTooltip),
    reinterpret_cast<void*>(&False),
    reinterpret_cast<void*>(&False),
    reinterpret_cast<void*>(&False),
};
struct TooltipHandler {
    void* const* vtable;
} g_handler{kHandlerVtable};

// A CButtonObserver (the game's class has no data members) that calls a function when its button is clicked.
struct ClickObserver {
    void* const* vtable;
    void (*clicked)();
};
void ObsClick(void* self) {
    static_cast<ClickObserver*>(self)->clicked();
}
intptr_t ObsNothing(void*, void*, void*, void*) {
    return 0;
}
void* ObsDestroy(void* self, unsigned) { // the observer is static: never deleted
    return self;
}

#ifdef _WIN32
// MSVC: one destructor slot, then each name's overloads together, in an order this does not depend on: every
// OnClick calls the function (called again for the same click, it does nothing new).
void* const kObserverVtable[] = {
    reinterpret_cast<void*>(&ObsDestroy), // 0x00 scalar deleting destructor
    reinterpret_cast<void*>(&ObsClick),   // 0x08 OnClick (the three overloads)
    reinterpret_cast<void*>(&ObsClick),   // 0x10
    reinterpret_cast<void*>(&ObsClick),   // 0x18
    reinterpret_cast<void*>(&ObsNothing), // 0x20 OnDrag
    reinterpret_cast<void*>(&ObsNothing), // 0x28 OnDown (two)
    reinterpret_cast<void*>(&ObsNothing),
    reinterpret_cast<void*>(&ObsNothing), // 0x38 OnUp (two)
    reinterpret_cast<void*>(&ObsNothing),
    reinterpret_cast<void*>(&ObsNothing), // 0x48 OnOver (two)
    reinterpret_cast<void*>(&ObsNothing),
    reinterpret_cast<void*>(&ObsNothing), // 0x58 OnDblClick (two)
    reinterpret_cast<void*>(&ObsNothing),
    reinterpret_cast<void*>(&ObsNothing), // 0x68 OnRightClick(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x70 OnLeave(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x78 OnWheel (two)
    reinterpret_cast<void*>(&ObsNothing),
};
#else
void* const kObserverVtable[] = {
    reinterpret_cast<void*>(&ObsNothing), // 0x00 ~CButtonObserver
    reinterpret_cast<void*>(&ObsDestroy), // 0x08 deleting destructor
    reinterpret_cast<void*>(&ObsClick),   // 0x10 OnClick()
    reinterpret_cast<void*>(&ObsNothing), // 0x18 OnDrag(CGuiObject*, const CPoint&, const CPoint&)
    reinterpret_cast<void*>(&ObsNothing), // 0x20 OnDown()
    reinterpret_cast<void*>(&ObsNothing), // 0x28 OnUp()
    reinterpret_cast<void*>(&ObsNothing), // 0x30 OnOver()
    reinterpret_cast<void*>(&ObsNothing), // 0x38 OnDblClick()
    reinterpret_cast<void*>(&ObsNothing), // 0x40 OnClick(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x48 OnClick(SClickParameters&)
    reinterpret_cast<void*>(&ObsNothing), // 0x50 OnRightClick(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x58 OnDblClick(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x60 OnDown(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x68 OnOver(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x70 OnUp(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x78 OnLeave(CGuiObject*)
    reinterpret_cast<void*>(&ObsNothing), // 0x80 OnWheel(int)
    reinterpret_cast<void*>(&ObsNothing), // 0x88 OnWheel(CGuiObject*, int)
};
#endif
void OpenSettings() {
    g_openSettings();
}
void AskAboutUpdate() {
    update_notice::Ask();
}
ClickObserver g_settingsClick{kObserverVtable, &OpenSettings}, g_updateClick{kObserverVtable, &AskAboutUpdate};

// A button of the patch's type `name`, attached to the window under that name; null if it could not be made.
void* AddButton(void* window, const char* name, ClickObserver& click) {
    void* button = game::gui::Make(name);
    if (!button)
        return nullptr;
    void* observable = At(button, g_observable);
    Virtual<ObserveFn>(observable, g_vAttachObserver)(observable, &click);
    g_attachObject(window, game::GameName(std::string(name)), button);
    return button;
}

// ---- main menu -------------------------------------------------------------------------------------------------------

void AddToMainMenu() {
    void* panel = g_failed ? nullptr : game::gui::Find(kPanel);
    if (g_failed || (panel && game::gui::Attached(panel, kButton)))
        return;
    const bool update = update_notice::Pending();
    void* icon   = panel ? AddButton(panel, update ? kUpdateIcon : kIcon, update ? g_updateClick : g_settingsClick) : nullptr;
    void* button = icon ? AddButton(panel, kButton, g_settingsClick) : nullptr;
    if (!button) {
        g_failed = true;
        return log::Warn("settings_menu: nothing added to the main menu ({} not found)", panel ? "the patch's types" : kPanel);
    }
    *reinterpret_cast<void**>(At(icon, g_tooltipHandler)) = &g_handler;
    log::Info("settings_menu: icon and button added to the main menu{}",
              update ? "; the icon says version " + companion::NewerVersion() + " is out" : std::string());
}

void ShowDetour(void* frontEndState) {
    AddToMainMenu();
    g_show(frontEndState);
}

// ---- in-game menu ------------------------------------------------------------------------------------------------------

Point& Position(void* button) {
    return *reinterpret_cast<Point*>(At(button, g_position));
}
void MoveTo(void* button, Point to) {
    Virtual<MoveToFn>(button, g_vMoveTo)(button, to);
}

} // namespace

void AddToGameMenu() {
    void* panel   = game::gui::Find("menu_panel");
    void* options = panel ? game::gui::Find("menu_options_button") : nullptr;
    if (!options || game::gui::Attached(panel, kRow))
        return;
    void* row = AddButton(panel, kRow, g_settingsClick);
    if (!row)
        return log::Warn("settings_menu: nothing added to the in-game menu ({} could not be made)", kRow);

    // The rows from top to bottom, with the patch's own after Game Options. Only buttons of the same class are moved.
    std::vector<void*> rows;
    bool ordered = true;
    for (const char* name : {"menu_load_button",
                             "menu_save_button",
                             "menu_options_button",
                             "menu_message_button",
                             "menu_ai_prefs_button",
                             "menu_stats_button",
                             "privacy_policy_button",
                             "menu_resign_button",
                             "menu_quit_button",
                             "menu_close_button"}) {
        void* button = game::gui::Find(name);
        if (!button)
            continue;
        ordered = ordered && *static_cast<void**>(button) == *static_cast<void**>(row) &&
                  (rows.empty() || Position(button).y > Position(rows.back()).y);
        rows.push_back(button);
        if (button == options) {
            Position(row) = Position(options); // the next one is compared with it
            rows.push_back(row);
        }
    }
    const int top = Position(rows.front()).y, bottom = Position(rows.back()).y;
    if (!ordered || rows.size() < 4) { // a menu laid out differently: below everything, nothing moves
        MoveTo(row, {Position(options).x, bottom + 35});
        return log::Info("settings_menu: row added below the in-game menu (its layout is not the usual one)");
    }
    const int gap  = (bottom - top) / int(rows.size() - 2); // between two rows as they were
    const int from = top - gap / 6, to = bottom + gap / 6;  // the frame has this much room to spare
    for (size_t i = 0; i < rows.size(); ++i)
        MoveTo(rows[i], {Position(rows[i]).x, from + int(i) * (to - from) / int(rows.size() - 1)});
    log::Info("settings_menu: row added to the in-game menu");
}

std::string GuiTypes() {
    // Around the version text's centre, which is elsewhere on low screens (frontend.gui, version_label).
    const auto button = [](const char* name, const char* sprite, int x, int y, const char* more) {
        const auto place = [y](int at) {
            return "position = { x = " + std::to_string(at) + " y = " + std::to_string(y) + " }";
        };
        return std::string("\tguiButtonType = {\n\t\tname = \"") + name + "\"\n\t\tquadTextureSprite = \"" + sprite + "\"\n\t\t" +
               place(x) + "\n\t\tif_resolution = {\n\t\t\tmax_height = 1079\n\t\t\t" + place(x + 44) + "\n\t\t}\n" + more +
               "\t\tclicksound = click\n\t}\n";
    };
    const char* const text = "\t\tbuttonText = \"EU4CP_SETTINGS\"\n\t\tbuttonFont = \"vic_18\"\n";
    return button(kIcon, "GFX_eu4cp_menu_icon", -17, -14, "") + button(kUpdateIcon, "GFX_eu4cp_update_icon", -17, -14, "") +
           button(kButton, "button_type_8", 19, -12, text) + "\tguiButtonType = {\n\t\tname = \"" + kRow +
           "\"\n\t\tquadTextureSprite = \"button_type_8\"\n\t\tposition = { x = 86 y = 150 }\n" + text +
           "\t\tclicksound = click\n\t}\n";
}

bool WriteFiles(const std::filesystem::path& ui) {
    const auto write = [&ui](const std::string& file, const std::string& data) {
        std::error_code ec;
        std::filesystem::create_directories((ui / file).parent_path(), ec);
        std::ofstream out(ui / file, std::ios::binary | std::ios::trunc);
        return !data.empty() && out && out.write(data.data(), std::streamsize(data.size())) && out.flush();
    };
    std::string sprites = "spriteTypes = {\n";
    for (const char* name : {kIcon, kUpdateIcon})
        sprites += std::string("\tspriteType = {\n\t\tname = \"GFX_") + name + "\"\n\t\ttexturefile = \"gfx//interface//" + name +
                   ".tga\"\n\t\tnoOfFrames = 1\n\t}\n";
    sprites += "}\n";
    return write("interface/eu4cp.gfx", sprites) &&
           write("gfx/interface/eu4cp_menu_icon.tga", SvgToTga({kIconPicture, sizeof kIconPicture}, kIconSize)) &&
           write("gfx/interface/eu4cp_update_icon.tga", SvgToTga({kUpdatePicture, sizeof kUpdatePicture}, kIconSize));
}

bool Install(PatchContext& ctx, void (*openSettings)()) {
    const GameBinding& g = ctx.game;
    if (!game::gui::Bind(g) || !game::gui::BindMake(g))
        return false;
    g_openSettings    = openSettings;
    g_attachObject    = reinterpret_cast<AttachObjectFn>(g.Get(GameFn::CFixedWindow_AttachObject));
    g_localize        = reinterpret_cast<LocalizeFn>(g.Get(GameFn::PdxLocalizeAndReplace));
    g_tooltipHandler  = g.Offset(GameField::CGuiObject_TooltipHandler);
    g_observable      = g.Offset(GameField::TButton_Observable);
    g_vAttachObserver = g.Offset(GameField::CButtonObservable_vAttach);
    g_position        = g.Offset(GameField::CButtonStandard_Position);
    g_vMoveTo         = g.Offset(GameField::CButtonStandard_vMoveTo);
    return ctx.hooks.Add(g.Get(GameFn::CFrontEndState_Show), &ShowDetour, &g_show, "CFrontEndState::Show");
}

} // namespace eu4cp::settings_menu::entries
