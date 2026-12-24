// settings_menu: the patch's settings in the game's settings screen.
//
// UI files: at start-up the patch writes interface/eu4cp.gui and localisation/eu4cp_l_english.yml into
// <data folder>/ui, made from the patch list (so the window always matches eu4cp.ini), and mounts that folder into
// the game's file system right after the game's own folder (the last step of VFSInit), at the lowest priority, so it
// can never replace a game file. The game's checksum covers only the folders in checksum_manifest.txt (common, events,
// missions, decisions, history, map); interface/ and localisation/ are not among them. When its checksum task is
// done the game compares the data checksum with the unmodded game's (CEU4Application::UpdateChecksumIfNeeded) and
// passes the result to CAchievementsManager::SetValidated; that result is logged, so every run shows it. (Checked:
// with the UI folder mounted it matches; a file planted in the folder's common/ makes it not match.)
//
// The window: a CEU3Dialog of the type eu4cp_settings_dialog, the game's own dialog (it pauses, draws and closes
// itself), opened from the game's menus (MenuEntries.h). It belongs to the idler that runs (main menu or game), which
// is taken from the settings screen each of them sets up at its start (CSettingsScreen::SetupGamePane). Its checkboxes
// are set from eu4cp.ini, and its Save button writes them back (SaveSettings), which also switches every patch that can
// change while the game runs. The others are marked with a * and say in their tooltip that they wait for the next start;
// when one of them was changed, the game's yes/no dialog offers to restart now.
//
// Under the switches are two text fields with the settings as codes to share (core/SettingsCode.h). While the window is
// open every frame compares them with the checkboxes (SyncCodes): a click changes the codes, and a whole code entered
// or pasted into a field changes the checkboxes.

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "core/CompanionMod.h"
#include "core/Config.h"
#include "core/Log.h"
#include "core/Runtime.h"
#include "core/Session.h"
#include "core/SettingsCode.h"
#include "game/Dialog.h"
#include "game/GameTypes.h"
#include "game/Gui.h"
#include "patches/Patches.h"
#include "patches/settings_menu/MenuEntries.h"
#include "patches/settings_menu/Restart.h"
#include "platform/Platform.h"

namespace eu4cp::settings_menu {
namespace {

using game::GameCallback;
using game::GameName;
using game::GameString;

template<class Fn>
Fn Virtual(void* object, int32_t offset) {
    return *reinterpret_cast<Fn*>(*static_cast<char**>(object) + offset);
}
char* At(void* object, int32_t offset) {
    return static_cast<char*>(object) + offset;
}

using VFSInitFn     = bool (*)(const char* a, const char* b, bool c);
using ValidatedFn   = void (*)(void* manager, bool valid);
using MountFn       = int (*)(const char* dir, const char* mountPoint, int append);
using LocalizeFn    = void (*)(GameString* out, const char* key, const void* pairs, int count);
using SetupPaneFn   = void (*)(void* screen);
using GetCheckboxFn = void* (*)(void* window, const GameName& name);
using ActivateFn    = void (*)(void* checkbox, void* mouse);
using DialogCtorFn =
    void (*)(void* dialog, void* idler, const GameName& name, const GameCallback& accept, const GameCallback& decline);
using AddUpdateableFn = void (*)(void* idler, void* updateable);
using GetEditBoxFn    = void* (*)(void* window, const char* name);
using SetStringFn     = void (*)(void* textBuffer, const GameName& text);
using RedrawFn        = void (*)(void* editBox);
using MoveToHomeFn    = void (*)(void* textBuffer);
using SelectToEndFn   = void (*)(void* textBuffer, bool);
using IdleFn          = void (*)(void* idler, bool arg);
struct Fields {
    int32_t screenIdler, dialogWindow, dialogSize, vGetName, vTryGetTextBox, tooltipHandler, checkboxState, editBuffer,
        bufferText, editFocus, selecting;
} f;

VFSInitFn g_vfsInit             = nullptr;
ValidatedFn g_validated         = nullptr;
SetupPaneFn g_setupPane         = nullptr;
MountFn g_mount                 = nullptr;
LocalizeFn g_localize           = nullptr;
GetCheckboxFn g_getCheckbox     = nullptr;
ActivateFn g_activate           = nullptr;
DialogCtorFn g_dialogCtor       = nullptr;
AddUpdateableFn g_addUpdateable = nullptr;
GetEditBoxFn g_getEditBox       = nullptr;
SetStringFn g_setString         = nullptr;
RedrawFn g_redrawEditBox        = nullptr;
MoveToHomeFn g_moveToHome       = nullptr;
SelectToEndFn g_selectToEnd     = nullptr;
IdleFn g_frontIdle = nullptr, g_gameIdle = nullptr;

// CCheckBox::SetCheckedWithoutNotify and IsDown, as the game has them (inlined on Windows): the state, then the
// sprite for it.
void SetChecked(void* checkbox, bool checked) {
    *reinterpret_cast<int32_t*>(At(checkbox, f.checkboxState)) = checked ? 1 : 0;
    g_activate(checkbox, nullptr);
}
bool IsDown(void* checkbox) {
    return *reinterpret_cast<const int32_t*>(At(checkbox, f.checkboxState)) == 1;
}
void* GetCheckbox(void* window, const std::string& name) {
    return g_getCheckbox(window, GameName(name));
}

std::string g_uiDir;
bool g_mounted = false;
int g_valid    = -1; // last SetValidated value; -1 before the checksum is done

// ---- the window's contents, from the patch list ----------------------------------------------------------------

// Text is shown through localisation keys (localisation/eu4cp_l_<language>.yml): EU4CP_HEAD_<topic> for a
// heading, EU4CP_NAME_<id> / EU4CP_TIP_<id> for a switch, where <id> is the patch key (multiplayer_enabled for the
// multiplayer mode switch).
struct Row {
    std::string heading;      // non-empty: a section heading row (its topic) instead of a setting
    std::string id;           // the switch's localisation id
    std::string section, key; // the setting (single-player / always switch)
    bool hasMulti = false;    // also a multiplayer.<key> switch
};
std::vector<Row> g_left, g_right; // right: the interface's, and those that change the game; left: the rest

// The switches that change the game (fixes, gameplay) have a multiplayer switch too, and headings of their own.
bool ChangesGame(const PatchDef& p) {
    return p.bugFix || p.cls == PatchClass::Simulation;
}

void AddTopic(std::vector<Row>& rows, const char* topic) {
    bool any = false;
    for (const PatchDef& p : AllPatches()) {
        if (ChangesGame(p) || std::strcmp(p.topic, topic) != 0)
            continue;
        if (!any)
            rows.push_back({.heading = topic});
        any = true;
        rows.push_back({.id = p.key, .section = "patches", .key = p.key});
    }
}

void BuildRows() {
    for (const char* topic : {"performance", "startup", "saves", "memory", "diagnostics"})
        AddTopic(g_left, topic);
    AddTopic(g_right, "interface");
    g_right.push_back({.heading = "multiplayer"});
    g_right.push_back({.id = "multiplayer_enabled", .section = "multiplayer", .key = "enabled"});
    for (bool fixes : {true, false}) {
        bool any = false;
        for (const PatchDef& p : AllPatches()) {
            if (!ChangesGame(p) || p.bugFix != fixes)
                continue;
            if (!any)
                g_right.push_back({.heading = fixes ? "fixes" : "gameplay"});
            any = true;
            g_right.push_back({.id = p.key, .section = "patches", .key = p.key, .hasMulti = p.cls == PatchClass::Simulation});
        }
    }
}

// The checkbox of a setting: section "patches", or "multiplayer" for its switch there.
std::string CheckboxName(const std::string& section, const std::string& key) {
    return "eu4cp_" + section + "_" + key;
}
std::string CheckboxName(const Row& row, bool multi) {
    return CheckboxName(multi ? "multiplayer" : row.section, row.key);
}

// Element name -> tooltip key (see SetTooltipHandlers). Made on first use: Install runs
// from the library's initialiser, possibly before this file's globals with a non-constant constructor exist.
std::map<std::string, std::string>& Tips() {
    static std::map<std::string, std::string> tips;
    return tips;
}
// The elements of settings that act from the next start of the game (ActsAtOnce); their tooltip says so.
std::set<std::string>& NextStart() {
    static std::set<std::string> names;
    return names;
}

constexpr int kRowStep = 28, kTop = 110, kWidth = 820;
// GFX_message_band (the title band) is 530 px wide; centred in the window.
constexpr int kBandWidth = 530, kBandX = (kWidth - kBandWidth) / 2;
constexpr int kLeftLabel = 50, kLeftBox = 330, kRightLabel = 430, kRightBox = 700, kRightMultiBox = 760;

void Text(std::string& out,
          const std::string& name,
          int x,
          int y,
          int width,
          const std::string& text,
          const char* font = "vic_18") {
    out += "\t\tinstantTextBoxType = {\n\t\t\tname = \"" + name + "\"\n\t\t\tposition = { x = " + std::to_string(x) +
           " y = " + std::to_string(y) + " }\n\t\t\tfont = \"" + font +
           "\"\n\t\t\tborderSize = { x = 0 y = 0 }\n\t\t\tmaxWidth = " + std::to_string(width) +
           "\n\t\t\tmaxHeight = 20\n\t\t\tfixedsize = yes\n\t\t\tformat = left\n\t\t\ttext = \"" + text + "\"\n\t\t}\n";
}

// No tooltip in the type: a type with tooltip text makes the game skip the object's tooltip handler (see
// SetTooltipHandlers), which is what shows the patch's tooltips.
void Checkbox(std::string& out, const std::string& name, int x, int y) {
    out += "\t\tcheckboxType = {\n\t\t\tname = \"" + name + "\"\n\t\t\tposition = { x = " + std::to_string(x) +
           " y = " + std::to_string(y) + " }\n\t\t\tquadTextureSprite = \"GFX_checkbox_gold_24\"\n\t\t}\n";
}

const char* const kDialog            = "eu4cp_settings_dialog"; // also in MakeGui
constexpr const char* kMultiField    = "eu4cp_code_multi";
constexpr const char* kSettingsField = "eu4cp_code_settings";

// The frame picture is 317 x 33.
constexpr int kCodeStep = 38, kCodeX = 330, kCodeWidth = 300;

void CodeField(std::string& out, const char* name, const std::string& key, int y) {
    const std::string label = std::string("eu4cp_row_") + name;
    Text(out, label, kLeftLabel, y + 8, kCodeX - kLeftLabel - 10, key);
    Tips()[label] = key + "_TIP";
    // As in the game's own dialogs: the frame is a picture of its own, and the field inside it has no border (with one,
    // the line of text does not fit and nothing is drawn).
    const auto at = [](int px, int py) {
        return "position = { x = " + std::to_string(px) + " y = " + std::to_string(py) + " }";
    };
    out += std::string("\t\ticonType = {\n\t\t\tname = \"") + name +
           "_bg\"\n\t\t\tspriteType = \"GFX_popup_edittextbox_bg\"\n\t\t\t" + at(kCodeX, y) + "\n\t\t}\n";
    out += std::string("\t\teditBoxType = {\n\t\t\tname = \"") + name + "\"\n\t\t\t" + at(kCodeX + 8, y + 9) +
           "\n\t\t\tfont = \"vic_18\"\n\t\t\tborderSize = { x = 0 y = 0 }\n\t\t\tsize = { x = " + std::to_string(kCodeWidth) +
           " y = 20 }\n\t\t\ttext = \"\"\n\t\t}\n";
}

bool WaitsForStart(const Row& row) {
    return std::ranges::any_of(AllPatches(), [&](const PatchDef& p) { return row.key == p.key && !ActsAtOnce(p); });
}

std::string MakeGui() {
    const size_t rows = std::max(g_left.size(), g_right.size());
    const int codesY  = kTop + int(rows) * kRowStep + 12;
    const int height  = codesY + 2 * kCodeStep + 110;
    std::string g = "# Written by the EU4 Community Patch at start-up (settings_menu); changes here are overwritten.\n"
                    "guiTypes = {\n" +
                    entries::GuiTypes() +
                    "\teu3dialogtype = {\n\t\tname = \"eu4cp_settings_dialog\"\n\t\tbackGround = \"Background\"\n"
                    "\t\tposition = { x = " +
                    std::to_string(-kWidth / 2) + " y = " + std::to_string(-height / 2) +
                    " }\n"
                    "\t\tsize = { x = " +
                    std::to_string(kWidth) + " y = " + std::to_string(height) +
                    " }\n"
                    "\t\torientation = \"CENTER\"\n\t\tmoveable = 1\n\t\tdontRender = \"\"\n\t\thorizontalBorder = \"\"\n"
                    "\t\tverticalBorder = \"\"\n\t\tfullScreen = no\n"
                    "\t\tguiButtonType = {\n\t\t\tname = \"Background\"\n\t\t\tquadTextureSprite = \"SandboxFloaterBackground\"\n"
                    "\t\t}\n"
                    "\t\ticonType = {\n\t\t\tname = \"message_band\"\n\t\t\tspriteType = \"GFX_message_band\"\n"
                    "\t\t\tposition = { x = " +
                    std::to_string(kBandX) + " y = 14 }\n\t\t}\n";
    // On the title band, centred on it as in the game's own dialogs.
    g += "\t\tinstantTextBoxType = {\n\t\t\tname = \"Title\"\n\t\t\tposition = { x = " + std::to_string(kBandX) +
         " y = 36 }\n"
         "\t\t\tfont = \"vic_22\"\n\t\t\tborderSize = { x = 0 y = 0 }\n\t\t\tmaxWidth = " +
         std::to_string(kBandWidth) +
         "\n\t\t\tmaxHeight = 24\n\t\t\tfixedsize = yes\n\t\t\tformat = centre\n\t\t\ttext = \"EU4CP_SETTINGS_TITLE\"\n\t\t}\n";
    // The columns' titles stand in the row before the first setting with both.
    const auto firstMulti = std::ranges::find_if(g_right, &Row::hasMulti);
    const int columnsY    = kTop + (static_cast<int>(firstMulti - g_right.begin()) - 1) * kRowStep + 4;
    Text(g, "eu4cp_head_single", kRightBox - 20, columnsY, 70, "EU4CP_COLUMN_SINGLE");
    Text(g, "eu4cp_head_multi", kRightMultiBox - 10, columnsY, 70, "EU4CP_COLUMN_MULTI");
    Tips()["eu4cp_head_single"] = "EU4CP_COLUMN_SINGLE_TIP";
    Tips()["eu4cp_head_multi"]  = "EU4CP_COLUMN_MULTI_TIP";
    for (int side = 0; side < 2; ++side) {
        const auto& rows = side == 0 ? g_left : g_right;
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& r         = rows[i];
            const int y          = kTop + int(i) * kRowStep;
            const int labelX     = side == 0 ? kLeftLabel : kRightLabel;
            const std::string id = "eu4cp_row_" + std::to_string(side) + "_" + std::to_string(i);
            if (!r.heading.empty()) {
                Text(g, id, labelX - 10, y + 4, 320, "EU4CP_HEAD_" + r.heading, "vic_22");
                continue;
            }
            const std::string tip = "EU4CP_TIP_" + r.id;
            Text(g, id, labelX, y + 4, (side == 0 ? kLeftBox : kRightBox) - labelX - 10, "EU4CP_NAME_" + r.id);
            Tips()[id]                     = tip;
            Tips()[CheckboxName(r, false)] = tip;
            if (r.hasMulti)
                Tips()[CheckboxName(r, true)] = tip;
            Checkbox(g, CheckboxName(r, false), side == 0 ? kLeftBox : kRightBox, y);
            if (r.hasMulti)
                Checkbox(g, CheckboxName(r, true), kRightMultiBox, y);
            if (WaitsForStart(r)) {
                NextStart().insert({id, CheckboxName(r, false)});
                Text(g,
                     "eu4cp_star_" + std::to_string(side) + "_" + std::to_string(i),
                     (side == 0 ? kLeftBox : kRightBox) - 14,
                     y + 4,
                     12,
                     "*");
            }
        }
    }
    CodeField(g, kSettingsField, "EU4CP_CODE_SETTINGS", codesY);
    CodeField(g, kMultiField, "EU4CP_CODE_MULTI", codesY + kCodeStep);
    Text(g,
         "eu4cp_note",
         60,
         height - 92,
         kWidth - 120,
         companion::NewerVersion().empty() ? "EU4CP_SETTINGS_NOTE" : "EU4CP_SETTINGS_NOTE_OUTDATED");
    const int buttonY = height - 60;
    g += "\t\tguiButtonType = {\n\t\t\tname = \"AgreeButton\"\n\t\t\tposition = { x = " + std::to_string(kWidth / 2 - 170) +
         " y = " + std::to_string(buttonY) +
         " }\n\t\t\tquadTextureSprite = \"largefloaterbutton\"\n"
         "\t\t\tbuttonText = \"EU4CP_SAVE\"\n\t\t\tbuttonFont = \"vic_18\"\n\t\t\tclicksound = ok_click\n\t\t}\n";
    g += "\t\tguiButtonType = {\n\t\t\tname = \"DeclineButton\"\n\t\t\tposition = { x = " + std::to_string(kWidth / 2 + 20) +
         " y = " + std::to_string(buttonY) +
         " }\n\t\t\tquadTextureSprite = \"largefloaterbutton\"\n"
         "\t\t\tbuttonText = \"CANCEL\"\n\t\t\tbuttonFont = \"vic_18\"\n\t\t\tshortcut = \"ESCAPE\"\n"
         "\t\t\tclicksound = back_click\n\t\t}\n";
    g += "\t}\n}\n";
    return g;
}

bool WriteFile(const std::filesystem::path& file, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    return out && (out << text) && out.flush();
}

// The translations (localisation/eu4cp_l_<language>.yml in the source, copied next to the library by the build)
// are copied into the mounted folder at every start; other files there (a translation being tried) are left alone.
void InstallTranslations(const std::filesystem::path& target) {
    const auto source = platform::ModuleDirectory() / "eu4cp_localisation";
    std::error_code ec;
    std::filesystem::create_directories(target, ec);
    int copied = 0;
    for (const auto& entry : std::filesystem::directory_iterator(source, ec)) {
        const auto name = entry.path().filename().string();
        if (!name.starts_with("eu4cp_l_") || entry.path().extension() != ".yml")
            continue;
        std::error_code copyError;
        std::filesystem::copy_file(entry.path(), target / name, std::filesystem::copy_options::overwrite_existing, copyError);
        if (copyError)
            log::Warn("settings_menu: cannot copy {}: {}", name, copyError.message());
        else
            ++copied;
    }
    if (copied == 0)
        log::Warn("settings_menu: no translations in {}; the window shows its text keys", source.string());
    else
        log::Info("settings_menu: {} translation file(s) installed", copied);
}

// ---- the dialog --------------------------------------------------------------------------------------------------

void* g_idler  = nullptr; // the settings screen's CEU3Idler
void* g_dialog = nullptr; // the open dialog, or null

// The values in eu4cp.ini as this process read them (copied at start-up: the Config lives only during start-up),
// or as last saved from the window.
std::vector<SettingValue> g_values;
std::string ValueOf(const std::string& section, const std::string& key) {
    for (const SettingValue& v : g_values)
        if (v.section == section && v.key == key)
            return v.value;
    return "0";
}
void Remember(const SettingValue& value) {
    for (SettingValue& v : g_values)
        if (v.section == value.section && v.key == value.key) {
            v.value = value.value;
            return;
        }
    g_values.push_back(value);
}

template<class Each>
void ForEachCheckbox(Each each) {
    for (const auto* rows : {&g_left, &g_right})
        for (const Row& r : *rows) {
            if (!r.heading.empty())
                continue;
            each(CheckboxName(r, false), r.section, r.key);
            if (r.hasMulti)
                each(CheckboxName(r, true), std::string("multiplayer"), r.key);
        }
}

void* DialogWindow() {
    return g_dialog ? *reinterpret_cast<void**>(At(g_dialog, f.dialogWindow)) : nullptr;
}

// ---- the codes ---------------------------------------------------------------------------------------------------

struct CodeText {
    const char* name                                                         = nullptr;
    std::string (*make)(const code::IsOn& on)                                = nullptr;
    std::optional<std::vector<SettingValue>> (*parse)(std::string_view text) = nullptr;
    std::string code; // of the checkboxes, as last written into the field or entered there
    std::string text; // in the field
    bool focus    = false;
    bool selected = false; // the text, in the last frame
};
CodeText g_codes[] = {{kSettingsField, &code::Everything, &code::ParseEverything, {}, {}},
                      {kMultiField, &code::Multiplayer, &code::ParseMultiplayer, {}, {}}};

void SetText(CodeText& c, void* box, const std::string& text) {
    g_setString(At(box, f.editBuffer), GameName(text));
    g_redrawEditBox(box);
    c.text = text;
}

// A player's code sets the checkboxes.
void TakeCode(CodeText& c, void* window, void* box) {
    char* buffer      = static_cast<char*>(At(box, f.editBuffer));
    std::string typed = reinterpret_cast<const GameString*>(buffer + f.bufferText)->Text();
    if (typed == c.text)
        return;
    // The game adds pasted text to the selected one instead of replacing it, as typing does.
    if (c.selected && typed.starts_with(c.text))
        SetText(c, box, typed = typed.substr(c.text.size()));
    c.text              = typed;
    const auto settings = c.parse(typed);
    if (!settings)
        return; // not a whole code yet
    for (const SettingValue& v : *settings)
        if (void* checkbox = GetCheckbox(window, CheckboxName(v.section, v.key)))
            SetChecked(checkbox, v.value == "1");
    log::Info("settings_menu: code {} entered", typed);
    c.code = typed; // written again if the patch writes it in another way
}

// Clicking a field selects the whole code, as a browser's address bar does: Ctrl+C copies it, and typing or pasting
// replaces it. The game's fields select only with Shift and the arrow keys. Leaving it with something that is not a
// code puts the current one back.
void FollowFocus(CodeText& c, void* box) {
    const bool focus = *reinterpret_cast<bool*>(At(box, f.editFocus));
    if (focus && !c.focus) {
        g_moveToHome(At(box, f.editBuffer));
        g_selectToEnd(At(box, f.editBuffer), true);
        g_redrawEditBox(box);
    }
    if (!focus && c.focus && c.text != c.code)
        SetText(c, box, c.code);
    c.focus    = focus;
    c.selected = focus && *reinterpret_cast<const bool*>(static_cast<char*>(At(box, f.editBuffer)) + f.selecting);
}

void SyncCodes(bool first) {
    void* window = DialogWindow();
    if (!window)
        return;
    const auto on = [window](const std::string& section, const std::string& key) {
        void* box = GetCheckbox(window, CheckboxName(section, key));
        return box ? IsDown(box) : code::OnlyElsewhere(key);
    };
    if (!first)
        for (CodeText& c : g_codes)
            if (void* box = g_getEditBox(window, c.name))
                TakeCode(c, window, box);
    for (CodeText& c : g_codes) {
        void* box = g_getEditBox(window, c.name);
        if (!box)
            continue;
        if (const std::string now = c.make(on); first || now != c.code) {
            c.code = now;
            SetText(c, box, now);
        }
        FollowFocus(c, box);
    }
}

// Set by AskToRestart.
bool g_askRestart = false;

void AskRestartNow(bool inGame) {
    if (session::Current() == session::Kind::Multi)
        return log::Info("settings_menu: a restart is needed; not asked in a multiplayer game");
    log::Info("settings_menu: asks whether to restart the game now");
    std::string text = game::dialog::Text("EU4CP_RESTART_TEXT",
                                          "What you changed takes effect the next time the game starts.\n\nRestart it now?");
    if (inGame)
        text += "\n\n" + game::dialog::Text("EU4CP_RESTART_UNSAVED", "Progress you have not saved is lost.");
    game::dialog::Ask(game::dialog::Text("EU4CP_RESTART_TITLE", "Restart the game?"), text, &game::dialog::RestartGame);
}

void EveryFrame(bool inGame) {
    if (std::exchange(g_askRestart, false))
        AskRestartNow(inGame);
    if (!g_dialog)
        return;
    if (game::gui::Find(kDialog))
        SyncCodes(false);
    else
        g_dialog = nullptr; // the game removed it with everything else (a game was started or left)
}
void FrontIdleDetour(void* idler, bool arg) {
    g_frontIdle(idler, arg);
    EveryFrame(false);
}
void GameIdleDetour(void* idler, bool arg) {
    g_gameIdle(idler, arg);
    EveryFrame(true);
}

void OnSave() {
    void* window = DialogWindow();
    std::vector<SettingValue> values;
    if (window)
        ForEachCheckbox([&](const std::string& name, const std::string& section, const std::string& key) {
            if (void* box = GetCheckbox(window, name))
                values.push_back({section, key, IsDown(box) ? "1" : "0"});
        });
    g_dialog = nullptr;
    if (values.empty()) {
        log::Warn("settings_menu: no checkbox found; nothing saved");
        return;
    }
    if (!SaveSettings(values))
        return;
    for (const SettingValue& v : values)
        Remember(v);
    if (RestartWanted())
        AskToRestart();
}

void OnCancel() {
    g_dialog = nullptr;
}

// Tooltips. When the mouse rests on a gui object, CTooltipViewController::ShowTooltipAt asks the object's tooltip
// handler (CGuiObject +0x58, via the virtual GetTooltipHandler) to fill a CToolTip: handler->vtable[0](handler,
// object, CToolTip*) -> bool. Objects made from a gui file have none, and the dialog never sets one, so the patch
// sets its own handler on its labels and checkboxes: it looks the object's name up in Tips() and puts the localised
// text in the CToolTip (its text is the CString at +0).
using NameFn          = const GameString* (*)(void* object);
using TryGetTextBoxFn = bool (*)(void* window, const char* name, void** box);

bool HandlerGetTooltip(const void*, void* object, void* tooltip) {
    if (!object || !tooltip)
        return false;
    const GameString* name = Virtual<NameFn>(object, f.vGetName)(object);
    if (!name)
        return false;
    const auto it = Tips().find(name->Text());
    if (it == Tips().end())
        return false;
    auto* text = static_cast<GameString*>(tooltip);
    GameString localised{};
    g_localize(&localised, it->second.c_str(), nullptr, 0);
    if (NextStart().contains(it->first)) {
        GameString more{};
        g_localize(&more, "EU4CP_NEXT_START", nullptr, 0);
        localised.Assign(localised.Text() + "\n" + more.Text());
        more.Free();
    }
    text->MoveFrom(localised);
    return true;
}
bool HandlerFalse(const void*) {
    return false;
}

void* const kHandlerVtable[] = {
    reinterpret_cast<void*>(&HandlerGetTooltip), // 0x00 GetTooltip(CGuiObject*, CToolTip&)
    reinterpret_cast<void*>(&HandlerFalse),      // further slots, if any are ever called: do nothing
    reinterpret_cast<void*>(&HandlerFalse),
    reinterpret_cast<void*>(&HandlerFalse),
};
struct TooltipHandler {
    void* const* vtable;
} g_handler{kHandlerVtable};

int SetTooltipHandlers(void* window) {
    int set = 0;
    for (const auto& [name, key] : Tips()) {
        void* object = nullptr;
        if (name.starts_with("eu4cp_row_") || name.starts_with("eu4cp_head_"))
            Virtual<TryGetTextBoxFn>(window, f.vTryGetTextBox)(window, name.c_str(), &object);
        else
            object = GetCheckbox(window, name);
        if (!object)
            continue;
        *reinterpret_cast<void**>(At(object, f.tooltipHandler)) = &g_handler;
        ++set;
    }
    return set;
}

void OpenDialog() {
    if (g_dialog || !g_idler)
        return;
    void* dialog = game::Allocate(size_t(f.dialogSize)); // deleted by the game: made on its heap
    if (!dialog)
        return;
    const std::string name = kDialog;
    const GameCallback accept(&OnSave), decline(&OnCancel);
    g_dialogCtor(dialog, g_idler, GameName(name), accept, decline);
    g_dialog     = dialog;
    void* window = DialogWindow();
    if (!window) {
        log::Error("settings_menu: the dialog window was not created (eu4cp_settings_dialog missing?)");
    }
    else {
        int found = 0, missing = 0;
        ForEachCheckbox([&](const std::string& boxName, const std::string& section, const std::string& key) {
            void* box = GetCheckbox(window, boxName);
            if (!box) {
                ++missing;
                return;
            }
            ++found;
            SetChecked(box, ValueOf(section, key) == "1");
        });
        SyncCodes(true);
        const int tips = SetTooltipHandlers(window);
        log::Info("settings_menu: settings window opened ({} switches{}, {} of {} tooltips)",
                  found,
                  missing ? ", " + std::to_string(missing) + " missing" : std::string(),
                  tips,
                  Tips().size());
        log::Info("settings_menu: codes: all {}, multiplayer {}", g_codes[0].code, g_codes[1].code);
    }
    g_addUpdateable(g_idler, dialog);
}

// ---- hooks ---------------------------------------------------------------------------------------------------------

void SetupPaneDetour(void* screen) {
    g_setupPane(screen);
    g_idler = *reinterpret_cast<void**>(At(screen, f.screenIdler));
    entries::AddToGameMenu();
}

bool VFSInitDetour(const char* a, const char* b, bool c) {
    const bool result = g_vfsInit(a, b, c);
    // The game sets its file system up again (and so mounts its base folder again) during start-up; every time,
    // the UI folder is added after it.
    static int s_calls = 0;
    ++s_calls;
    g_mounted = g_mount(g_uiDir.c_str(), nullptr, 1) != 0;
    if (!g_mounted)
        log::Error("settings_menu: cannot mount UI folder {}", g_uiDir);
    else if (s_calls == 1)
        log::Info("settings_menu: UI folder {} mounted", g_uiDir);
    return result;
}

void ValidatedDetour(void* manager, bool valid) {
    g_validated(manager, valid);
    g_valid = valid;
    log::Info("settings_menu: game checksum {} the unmodded game's ({})",
              valid ? "matches" : "does NOT match",
              valid ? "ironman achievements available" : "achievements disabled");
}

} // namespace

void AskToRestart() {
    g_askRestart = true;
}

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    f             = {g.Offset(GameField::CSettingsScreen_Idler),
                     g.Offset(GameField::CEU3Dialog_Window),
                     g.Offset(GameField::CEU3Dialog_Size),
                     g.Offset(GameField::CGuiObject_vGetName),
                     g.Offset(GameField::TWindow_vTryGetInstantTextBox),
                     g.Offset(GameField::CGuiObject_TooltipHandler),
                     g.Offset(GameField::CCheckBox_State),
                     g.Offset(GameField::CEditBox_TextBuffer),
                     g.Offset(GameField::CTextBuffer_Text),
                     g.Offset(GameField::CEditBox_HasFocus),
                     g.Offset(GameField::CTextBuffer_SelectionMode)};
    BuildRows();
    ForEachCheckbox([&](const std::string&, const std::string& section, const std::string& key) {
        g_values.push_back({section, key, ctx.config.GetString(section, key)});
    });
    const auto ui = ctx.dataDir / "ui";
    g_uiDir       = ui.string();
    if (!WriteFile(ui / "interface" / "eu4cp.gui", MakeGui()) || !entries::WriteFiles(ui)) {
        log::Error("settings_menu: cannot write the UI files in {}", g_uiDir);
        return false;
    }
    InstallTranslations(ui / "localisation");

    g_mount       = reinterpret_cast<MountFn>(g.Get(GameFn::PHYSFS_mount));
    g_localize    = reinterpret_cast<LocalizeFn>(g.Get(GameFn::PdxLocalizeAndReplace));
    g_getCheckbox = reinterpret_cast<GetCheckboxFn>(g.Get(GameFn::CFixedWindow_GetCheckbox));
    g_activate    = reinterpret_cast<ActivateFn>(g.Get(GameFn::CCheckBox_ActivateCurrentState));
    if (!game::BindHeap(g) || !game::dialog::Bind(g))
        return false;
    g_dialogCtor    = reinterpret_cast<DialogCtorFn>(g.Get(GameFn::CEU3Dialog_Ctor));
    g_addUpdateable = reinterpret_cast<AddUpdateableFn>(g.Get(GameFn::CEU3Idler_AddUpdateable));
    g_getEditBox    = reinterpret_cast<GetEditBoxFn>(g.Get(GameFn::CFixedWindow_GetEditBox));
    g_setString     = reinterpret_cast<SetStringFn>(g.Get(GameFn::CTextBuffer_SetString));
    g_redrawEditBox = reinterpret_cast<RedrawFn>(g.Get(GameFn::CEditBox_UpdateEditSprite));
    g_moveToHome    = reinterpret_cast<MoveToHomeFn>(g.Get(GameFn::CTextBuffer_MoveToHome));
    g_selectToEnd   = reinterpret_cast<SelectToEndFn>(g.Get(GameFn::CTextBuffer_SelectToEnd));
    ctx.hooks.Add(g.Get(GameFn::CFrontEnd_Idle), &FrontIdleDetour, &g_frontIdle, "CFrontEnd::Idle");
    ctx.hooks.Add(g.Get(GameFn::CInGameIdler_Idle), &GameIdleDetour, &g_gameIdle, "CInGameIdler::Idle");
    ctx.hooks.Add(g.Get(GameFn::VFSInit), &VFSInitDetour, &g_vfsInit, "VFSInit");
    ctx.hooks.Add(g.Get(GameFn::CAchievementsManager_SetValidated),
                  &ValidatedDetour,
                  &g_validated,
                  "CAchievementsManager::SetValidated");
    ctx.hooks.Add(g.Get(GameFn::CSettingsScreen_SetupGamePane), &SetupPaneDetour, &g_setupPane, "CSettingsScreen::SetupGamePane");
    return entries::Install(ctx, &OpenDialog) && ctx.hooks.Ok();
}

void Report() {
    GameString text{};
    g_localize(&text, "EU4CP_SETTINGS", nullptr, 0);
    log::Info("settings_menu: UI folder {}; localisation EU4CP_SETTINGS = \"{}\"; checksum {}",
              g_mounted ? "mounted" : "NOT mounted",
              text.Text(),
              g_valid < 0 ? "not checked yet" :
              g_valid     ? "matches the unmodded game" :
                            "DOES NOT MATCH");
    text.Free();
}

} // namespace eu4cp::settings_menu
