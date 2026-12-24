// choose_font: the typeface of the interface's text, chosen in the game's own accessibility settings.
//
// sharp_text replaces the fonts as the game loads them; this patch says in which typeface it draws them (RedrawFont).
//
// The row in the settings is added to the text of interface/settings.gui, a mod's or the game's, once the game has
// mounted its DLCs and mods (MountGameVFS): made like the row for visual alerts (core/GuiLayout.h). Each typeface's name
// has a text box of its own, in a font of that typeface, and only the chosen one's has text. Those fonts are the
// row's font under another path, "gfx/fonts/vic_18@fira_sans", which sharp_text asks about here.
// The game's own accessibility pane does not know the row: the patch attaches to its arrows, and stores the choice itself
// when the settings are applied.

#include "patches/choose_font/ChooseFont.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/GuiLayout.h"
#include "core/Log.h"
#include "core/Runtime.h"
#include "game/Dialog.h"
#include "game/GameFiles.h"
#include "game/GameTypes.h"
#include "game/Gui.h"
#include "patches/Patches.h"
#include "patches/sharp_text/SharpText.h"

namespace eu4cp::choose_font {
namespace {

using game::GameName;

constexpr const char* kRow     = "eu4cp_font"; // its elements: WithAccessibilityRow
constexpr const char* kLeft    = "next_eu4cp_font";
constexpr const char* kRight   = "prev_eu4cp_font";
constexpr const char* kGame    = "game"; // in eu4cp.ini: the game's own typeface
constexpr const char* kDefault = "noto_serif";

#ifdef _WIN32
constexpr bool kSixRows = true;
#else
constexpr bool kSixRows = false; // the game hides those for speech
#endif

using SetupFn      = void (*)(void* pane, void* window);
using ScreenFn     = void (*)(void* settingsScreen);
using MountFn      = void (*)(void* dlcManager, const void* path, bool);
using GetButtonFn  = void* (*)(const void* window, const char* name);
using GetTextBoxFn = bool (*)(void* window, const char* name, void** textBox);
using SetTextFn    = void (*)(void* textBox, const GameName& text, bool);

SetupFn g_setup         = nullptr;
ScreenFn g_apply        = nullptr;
MountFn g_mountGameVfs  = nullptr;
GetButtonFn g_getButton = nullptr;
SetTextFn g_setText     = nullptr;
int32_t g_vGetTextBox   = 0;

constinit std::string g_folder; // Install runs before globals that need a constructor are made

// As the row counts: 0 is the game's own, then Typefaces().
size_t g_running = 0; // the fonts now loaded, and what is stored
size_t g_shown   = 0; // in the open settings
void* g_window   = nullptr;

size_t Count() {
    return Typefaces().size() + 1;
}
const Typeface* TypefaceOf(size_t choice) {
    return choice == 0 ? nullptr : &Typefaces()[choice - 1];
}
std::string KeyOf(size_t choice) {
    return choice == 0 ? kGame : std::string(TypefaceOf(choice)->key);
}
size_t ChoiceOf(std::string_view key) {
    for (size_t i = 0; i < Count(); ++i)
        if (KeyOf(i) == key)
            return i;
    return Count();
}
std::string NameOf(size_t choice) {
    return choice == 0 ? game::dialog::Text("EU4CP_FONT_GAME", "Original") : std::string(TypefaceOf(choice)->name);
}

// ---- the row ---------------------------------------------------------------------------------------------------------

void Show() {
    for (size_t i = 0; i < Count(); ++i) {
        const std::string name = std::string(kRow) + "_value_" + std::to_string(i);
        void* box              = nullptr;
        (*reinterpret_cast<GetTextBoxFn*>(*static_cast<char**>(g_window) + g_vGetTextBox))(g_window, name.c_str(), &box);
        const std::string text = i == g_shown ? NameOf(i) : std::string{};
        if (box)
            g_setText(box, GameName(text), false);
    }
}
void Previous() {
    g_shown = (g_shown + Count() - 1) % Count();
    Show();
}
void Next() {
    g_shown = (g_shown + 1) % Count();
    Show();
}
std::string TooltipText() {
    return game::dialog::Text("EU4CP_FONT_TIP", "The font of the game's text.");
}
constinit game::gui::Tooltip g_tooltip{&TooltipText};
constinit game::gui::ClickObserver g_left{&Previous}, g_right{&Next};

void SetupDetour(void* pane, void* window) {
    g_setup(pane, window);
    void* left  = g_getButton(window, kLeft);
    void* right = g_getButton(window, kRight);
    if (!left || !right)
        return;
    game::gui::OnClick(left, g_left);
    game::gui::OnClick(right, g_right);
    game::gui::SetTooltip(left, g_tooltip);
    game::gui::SetTooltip(right, g_tooltip);
    g_window = window;
    g_shown  = g_running;
    Show();
}

void ApplyDetour(void* settingsScreen) {
    g_apply(settingsScreen);
    if (g_shown == g_running)
        return;
    const std::string key = KeyOf(g_shown);
    if (!SaveSettings({{"choose_font", "font", key}}))
        return;
    g_running = g_shown;
    log::Info("choose_font: {}", key);
    // Here, as the game's own Apply sets a new resolution: nothing is being drawn.
    sharp_text::SwitchTypeface();
}

// Why the font at this path cannot be drawn in another typeface; empty if it can.
std::string KeepsLetters(const std::string& path) {
    std::string picture = files::Read(path + ".dds");
    if (picture.empty())
        picture = files::Read(path + ".tga");
    const auto drawn = RedrawFont(files::Read(path + ".fnt"), picture, 1, Typefaces().front());
    return drawn ? std::string{} : drawn.error();
}

// The definitions of the fonts the names are shown in; empty if the game's cannot be found, or is a mod's own that stays
// as it is: a choice would change nothing.
std::string SampleFonts(const std::string& font, std::vector<std::string>& names) {
    std::string used;
    std::string definitions;
    for (const std::string& file : files::Names("interface")) {
        if (!file.ends_with(".gfx"))
            continue;
        const std::string gfx  = files::Read("interface/" + file);
        const std::string path = FontPath(gfx, font);
        if (path.empty())
            continue;
        names.clear();
        definitions.clear(); // a later file's definition counts
        used = path;
        for (size_t i = 0; i < Count(); ++i) {
            names.push_back(std::string(kRow) + "_" + KeyOf(i));
            definitions += "\t" + RenamedFont(gfx, font, names.back(), path + "@" + KeyOf(i)) + "\n";
        }
    }
    if (definitions.empty())
        return {};
    if (const std::string why = KeepsLetters(used); !why.empty()) {
        log::Info("choose_font: the game's text keeps its font: {}", why);
        return {};
    }
    return "bitmapfonts = {\n" + definitions + "}\n";
}

bool WriteRow(const std::filesystem::path& folder) {
    bool written = false;
    for (const std::string& file : files::Names("interface")) {
        if (!file.ends_with(".gui"))
            continue;
        const std::string gui  = files::Read("interface/" + file);
        const std::string font = AccessibilityFont(gui);
        if (font.empty())
            continue;
        AccessibilityRow row{.name = kRow, .label = "EU4CP_FONT", .fonts = {}, .makeRoom = kSixRows};
        const std::string fonts   = SampleFonts(font, row.fonts);
        const std::string changed = fonts.empty() ? fonts : WithAccessibilityRow(gui, row);
        written                   = !changed.empty() && files::Write(folder / "interface/eu4cp_font.gfx", fonts) &&
                                    files::Write(folder / "interface" / file, changed);
    }
    return written;
}

void MountGameVfsDetour(void* dlcManager, const void* path, bool arg) {
    g_mountGameVfs(dlcManager, path, arg);
    std::error_code ec;
    std::filesystem::remove_all(g_folder, ec); // another mod's settings
    if (WriteRow(g_folder) && files::Mount(g_folder, true))
        log::Info("choose_font: row added to the accessibility settings");
    else
        log::Info("choose_font: no row in the accessibility settings");
}

} // namespace

const Typeface* Chosen() {
    return TypefaceOf(g_running);
}

std::optional<Sample> SampleOf(const std::string& path) {
    const size_t at = path.rfind('@');
    if (at == std::string::npos)
        return std::nullopt;
    const size_t choice = ChoiceOf(std::string_view(path).substr(at + 1));
    if (choice == Count())
        return std::nullopt;
    return Sample{.path = path.substr(0, at), .typeface = TypefaceOf(choice)};
}

void DeclareOptions(Config& config) {
    std::string keys = kGame;
    for (const Typeface& t : Typefaces())
        keys += ", " + std::string(t.key);
    config.Declare("choose_font",
                   "font",
                   kDefault,
                   "Chosen in the game's accessibility settings. One of: " + keys + " (game = as the unpatched game)");
}

bool Install(PatchContext& ctx) {
    const auto& g         = ctx.game;
    const std::string key = ctx.config.GetString("choose_font", "font");
    g_running             = ChoiceOf(key);
    if (g_running == Count()) {
        log::Warn("choose_font: there is no font \"{}\"; {} is used", key, kDefault);
        g_running = ChoiceOf(kDefault);
    }
    g_shown       = g_running;
    g_folder      = (ctx.dataDir / "choose_font").string();
    g_getButton   = reinterpret_cast<GetButtonFn>(g.Get(GameFn::CFixedWindow_GetButton));
    g_setText     = reinterpret_cast<SetTextFn>(g.Get(GameFn::CInstantTextBox_ChangeString));
    g_vGetTextBox = g.Offset(GameField::TWindow_vTryGetInstantTextBox);
    files::Init(g);
    if (!game::dialog::Bind(g) || !game::gui::BindClicks(g) || !game::gui::BindTooltips(g))
        return false;
    ctx.hooks.Add(g.Get(GameFn::MountGameVFS), &MountGameVfsDetour, &g_mountGameVfs, "MountGameVFS");
    ctx.hooks.Add(g.Get(GameFn::CAccessibilitySettingsPane_Setup), &SetupDetour, &g_setup, "CAccessibilitySettingsPane::Setup");
    ctx.hooks.Add(g.Get(GameFn::CSettingsScreen_Apply), &ApplyDetour, &g_apply, "CSettingsScreen::Apply");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::choose_font
