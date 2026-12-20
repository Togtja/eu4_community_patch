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
// The button: after CSettingsScreen::SetupGamePane has filled the Game tab, a "Community Patch" button (the gui
// type eu4cp_settings_button) is made the way CGui::CreateButtonStandard makes one and attached to the tab
// (CFixedWindow::AttachObject), once per tab window. Its click opens a CEU3Dialog of the type eu4cp_settings_dialog,
// the game's own dialog (it pauses, draws and closes itself); its checkboxes are set from eu4cp.ini, and its Save
// button writes them back (SaveSettings). The patches read their switches at start-up, so changes apply the next
// time the game starts; the window says so.

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

#include "core/Config.h"
#include "core/Log.h"
#include "core/Runtime.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

namespace eu4cp::settings_menu {
namespace {

using GameDeleteFn        = void (*)(void* block, size_t size);
using GameNewFn           = void* (*)(size_t size);
GameDeleteFn g_gameDelete = nullptr; // Windows: the game's operator delete(void*, size_t)
GameNewFn g_gameNew       = nullptr; // Windows: the game's operator new[](size_t)

#ifdef _WIN32
// The game's CString is an MSVC std::string: a 16-byte buffer or a pointer, then size and capacity (15: the buffer).
// A string the game made is freed as MSVC frees it: operator delete(block, capacity + 1), where a block of 4 KB or
// more starts at the address stored just before the text and is 0x27 bytes longer (its alignment).
struct GameString {
    union {
        char inline_[16];
        char* ptr;
    };
    size_t size;
    size_t capacity;
    const char* Data() const { return capacity > 15 ? ptr : inline_; }
    std::string Text() const { return std::string(Data(), size); }
    void Free() {
        if (capacity <= 15)
            return;
        size_t bytes = capacity + 1;
        void* block  = ptr;
        if (bytes >= 0x1000) {
            block = reinterpret_cast<void**>(ptr)[-1];
            bytes += 0x27;
        }
        g_gameDelete(block, bytes);
        capacity   = 15;
        size       = 0;
        inline_[0] = 0;
    }
    // Takes the other's text (MSVC strings hold no pointer to themselves, so the bytes move as they are).
    void MoveFrom(GameString& other) {
        Free();
        std::memcpy(static_cast<void*>(this), &other, sizeof(GameString));
        other.capacity   = 15;
        other.size       = 0;
        other.inline_[0] = 0;
    }
};
static_assert(sizeof(GameString) == 0x20);

// A CString for a game function that only reads it (a name): points at the text of a std::string that outlives the
// call, or holds a short one in its buffer.
struct GameName : GameString {
    explicit GameName(const std::string& text) {
        size = text.size();
        if (size <= 15) {
            std::memcpy(inline_, text.c_str(), size + 1);
            capacity = 15;
        }
        else {
            ptr      = const_cast<char*>(text.c_str());
            capacity = size;
        }
    }
};

// MSVC's std::function<void()>: 64 bytes, the implementation object (a _Func_base: _Copy, _Move, _Do_call,
// _Target_type, _Delete_this, _Get) in its storage, a pointer to it in the last 8 bytes. CEU3Dialog's constructor
// copies each callback with _Copy into its own storage and destroys its copies with _Delete_this(false).
struct CallbackImpl {
    const void* const* vtable;
    void (*fn)();
};
void* CallbackCopy(const CallbackImpl* self, void* where) {
    return new (where) CallbackImpl(*self);
}
void* CallbackMove(CallbackImpl* self, void* where) {
    return new (where) CallbackImpl(*self);
}
void CallbackCall(const CallbackImpl* self) {
    self->fn();
}
const void* CallbackType(const CallbackImpl*) { // the target's type_info: only std::function::target asks for it
    static const void* const none[4] = {};
    return none;
}
void CallbackDelete(CallbackImpl*, bool) {} // always in its owner's storage: nothing to free
const void* CallbackGet(const CallbackImpl* self) {
    return &self->fn;
}
const void* const kCallbackVtable[] = {reinterpret_cast<const void*>(&CallbackCopy),
                                       reinterpret_cast<const void*>(&CallbackMove),
                                       reinterpret_cast<const void*>(&CallbackCall),
                                       reinterpret_cast<const void*>(&CallbackType),
                                       reinterpret_cast<const void*>(&CallbackDelete),
                                       reinterpret_cast<const void*>(&CallbackGet)};
struct GameCallback {
    union {
        CallbackImpl local;
        void* storage[7];
    };
    const CallbackImpl* impl;
    explicit GameCallback(void (*fn)()) : local{kCallbackVtable, fn}, impl(&local) {}
};
static_assert(sizeof(GameCallback) == 0x40);
#else
// The game's CString is a libstdc++ std::string (pointer, size, then the inline buffer). Strings the game makes are
// freed with free() (its operator delete); strings passed to the game are only read by it.
struct GameString {
    char* data;
    size_t size;
    char inline_[16];
    std::string Text() const { return std::string(data, size); }
    void Free() {
        if (data != inline_)
            std::free(data);
    }
    // Takes the other's text: both are libstdc++ strings, allocated with malloc.
    void MoveFrom(GameString& other) {
        Free();
        if (other.data == other.inline_) {
            std::memcpy(inline_, other.inline_, sizeof(inline_));
            data = inline_;
        }
        else {
            data = other.data;
            std::memcpy(inline_, other.inline_, sizeof(size_t)); // the capacity
        }
        size             = other.size;
        other.data       = other.inline_;
        other.size       = 0;
        other.inline_[0] = 0;
    }
};
using GameName     = std::string; // the game's own type here
using GameCallback = std::function<void()>;
#endif

template<class Fn>
Fn Virtual(void* object, int32_t offset) {
    return *reinterpret_cast<Fn*>(*static_cast<char**>(object) + offset);
}
char* At(void* object, int32_t offset) {
    return static_cast<char*>(object) + offset;
}

using VFSInitFn      = bool (*)(const char* a, const char* b, bool c);
using ValidatedFn    = void (*)(void* manager, bool valid);
using MountFn        = int (*)(const char* dir, const char* mountPoint, int append);
using LocalizeFn     = void (*)(GameString* out, const char* key, const void* pairs, int count);
using SetupPaneFn    = void (*)(void* screen);
using AttachObjectFn = void (*)(void* window, const GameName& name, void* object);
using GetCheckboxFn  = void* (*)(void* window, const GameName& name);
using ActivateFn     = void (*)(void* checkbox, void* mouse);
using DialogCtorFn =
    void (*)(void* dialog, void* idler, const GameName& name, const GameCallback& accept, const GameCallback& decline);
using AddUpdateableFn = void (*)(void* idler, void* updateable);
using GetSubWindowFn  = void* (*)(void* window, const GameName& name, bool);
using TryGetButtonFn  = bool (*)(void* window, const char* name, void** button);
#ifdef _WIN32
using FindTypeFn = void* (*)(void* typeMap, const GameName& name);
#else
using FindTypeFn = void* (*)(void* typeMap, const char* name);
#endif
using InstantiateFn = void* (*)(void* type, void* graphics, void* gui, void* parent, void* arg);

struct Fields {
    int32_t screenIdler, screenWindow, vGetSubWindow, guiTypeMap, vFindType, guiGraphics, graphicsArg, vInstantiate,
        buttonObservable, vAttachObserver, dialogWindow, dialogSize, vTryGetButton, vGetName, vTryGetTextBox, tooltipHandler,
        checkboxState;
} f;

VFSInitFn g_vfsInit             = nullptr;
ValidatedFn g_validated         = nullptr;
SetupPaneFn g_setupPane         = nullptr;
MountFn g_mount                 = nullptr;
LocalizeFn g_localize           = nullptr;
AttachObjectFn g_attachObject   = nullptr;
GetCheckboxFn g_getCheckbox     = nullptr;
ActivateFn g_activate           = nullptr;
DialogCtorFn g_dialogCtor       = nullptr;
AddUpdateableFn g_addUpdateable = nullptr;
void** g_gui                    = nullptr; // &CGui::_pGui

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
std::vector<Row> g_left, g_right; // left: same results as vanilla; right: fixes, gameplay, multiplayer

// Right: the switches that change the game (fixes, gameplay), which have a multiplayer switch too; left: the rest,
// by topic.
bool RightSide(const PatchDef& p) {
    return p.bugFix || p.cls == PatchClass::Simulation;
}

void BuildRows() {
    for (const char* topic : {"performance", "startup", "saves", "memory", "interface", "diagnostics"}) {
        bool any = false;
        for (const PatchDef& p : AllPatches()) {
            if (RightSide(p) || std::strcmp(p.topic, topic) != 0)
                continue;
            if (!any)
                g_left.push_back({.heading = topic});
            any = true;
            g_left.push_back({.id = p.key, .section = "patches", .key = p.key});
        }
    }
    g_right.push_back({.heading = "multiplayer"});
    g_right.push_back({.id = "multiplayer_enabled", .section = "multiplayer", .key = "enabled"});
    for (bool fixes : {true, false}) {
        bool any = false;
        for (const PatchDef& p : AllPatches()) {
            if (!RightSide(p) || p.bugFix != fixes)
                continue;
            if (!any)
                g_right.push_back({.heading = fixes ? "fixes" : "gameplay"});
            any = true;
            g_right.push_back({.id = p.key, .section = "patches", .key = p.key, .hasMulti = p.cls == PatchClass::Simulation});
        }
    }
}

std::string CheckboxName(const Row& row, bool multi) {
    return std::string(multi ? "eu4cp_mp_" : "eu4cp_") + row.section + "_" + row.key;
}

// Element name -> tooltip key (see SetTooltipHandlers). Made on first use: Install runs
// from the library's initialiser, possibly before this file's globals with a non-constant constructor exist.
std::map<std::string, std::string>& Tips() {
    static std::map<std::string, std::string> tips;
    return tips;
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

std::string Button(const char* name, int x, int y) {
    return std::string("\tguiButtonType = {\n\t\tname = \"") + name + "\"\n\t\tposition = { x = " + std::to_string(x) +
           " y = " + std::to_string(y) +
           " }\n\t\tquadTextureSprite = \"GFX_standard_button_142_34_button\"\n\t\tbuttonText = \"EU4CP_SETTINGS\"\n"
           "\t\tbuttonFont = \"vic_18\"\n\t\tclicksound = click\n\t}\n";
}

std::string MakeGui() {
    const size_t rows = std::max(g_left.size(), g_right.size());
    const int height  = kTop + int(rows) * kRowStep + 110;
    std::string g = "# Written by the EU4 Community Patch at start-up (settings_menu); changes here are overwritten.\n"
                    "guiTypes = {\n" +
                    Button("eu4cp_settings_button", 224, 282)          // main menu: right of the checkboxes
                    + Button("eu4cp_settings_button_ingame", -90, 245) // in a game: under Rich presence (left column)
                    + "\n"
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
    Text(g, "eu4cp_head_single", kRightBox - 20, kTop - kRowStep, 70, "EU4CP_COLUMN_SINGLE");
    Text(g, "eu4cp_head_multi", kRightMultiBox - 10, kTop - kRowStep, 70, "EU4CP_COLUMN_MULTI");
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
        }
    }
    Text(g, "eu4cp_note", 60, height - 92, kWidth - 120, "EU4CP_SETTINGS_NOTE");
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
    if (SaveSettings(values))
        for (const SettingValue& v : values)
            Remember(v);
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
    // Deleted by the game: made on its heap (Linux: its operator delete is free()).
#ifdef _WIN32
    void* dialog = g_gameNew(size_t(f.dialogSize));
    if (dialog)
        std::memset(dialog, 0, size_t(f.dialogSize));
#else
    void* dialog = std::calloc(1, size_t(f.dialogSize));
#endif
    if (!dialog)
        return;
    const std::string name = "eu4cp_settings_dialog";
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
        const int tips = SetTooltipHandlers(window);
        log::Info("settings_menu: settings window opened ({} switches{}, {} of {} tooltips)",
                  found,
                  missing ? ", " + std::to_string(missing) + " missing" : std::string(),
                  tips,
                  Tips().size());
    }
    g_addUpdateable(g_idler, dialog);
}

// ---- the button's observer: a CButtonObserver (no data members) --------------------------------------------------

void ObsClick(void*) {
    OpenDialog();
}
intptr_t ObsNothing(void*, void*, void*, void*) {
    return 0;
}
void* ObsDestroy(void* self, unsigned) { // the observer is static: never deleted
    return self;
}

#ifdef _WIN32
// MSVC: one destructor slot, then each name's overloads together, in an order this does not depend on: every
// OnClick opens the window (OpenDialog does nothing while it is open).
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
struct Observer {
    void* const* vtable;
} g_observer{kObserverVtable};

// ---- hooks ---------------------------------------------------------------------------------------------------------

std::set<void*>& PanesWithButton() { // made on first use, as Tips()
    static std::set<void*> panes;
    return panes;
}

void SetupPaneDetour(void* screen) {
    g_setupPane(screen);
    g_idler      = *reinterpret_cast<void**>(At(screen, f.screenIdler));
    void* window = *reinterpret_cast<void**>(At(screen, f.screenWindow));
    void* gui    = g_gui ? *g_gui : nullptr;
    if (!window || !gui)
        return;
    const std::string paneName = "menu_settings_GAME";
    void* pane                 = Virtual<GetSubWindowFn>(window, f.vGetSubWindow)(window, GameName(paneName), true);
    if (!pane || PanesWithButton().contains(pane))
        return;

    // The in-game settings screen lays the Game tab out in two columns (it has the multiplayer switches such as
    // hide_chat); the main menu's has one.
    void* probe          = nullptr;
    const bool ingame    = Virtual<TryGetButtonFn>(pane, f.vTryGetButton)(pane, "hide_chat", &probe) && probe;
    const char* typeName = ingame ? "eu4cp_settings_button_ingame" : "eu4cp_settings_button";
    void* typeMap        = At(gui, f.guiTypeMap);
#ifdef _WIN32
    const std::string typeString = typeName;
    void* type                   = Virtual<FindTypeFn>(typeMap, f.vFindType)(typeMap, GameName(typeString));
#else
    void* type = Virtual<FindTypeFn>(typeMap, f.vFindType)(typeMap, typeName);
#endif
    if (!type) {
        log::Error("settings_menu: gui type {} not found; no button", typeName);
        PanesWithButton().insert(pane);
        return;
    }
    void* graphics = *reinterpret_cast<void**>(At(gui, f.guiGraphics));
    void* arg      = *reinterpret_cast<void**>(At(graphics, f.graphicsArg));
    void* button   = Virtual<InstantiateFn>(type, f.vInstantiate)(type, graphics, gui, nullptr, arg);
    if (!button) {
        log::Error("settings_menu: the button could not be made");
        PanesWithButton().insert(pane);
        return;
    }
    const std::string buttonName = "eu4cp_settings_button";
    g_attachObject(pane, GameName(buttonName), button);
    void* observable = At(button, f.buttonObservable);
    Virtual<void (*)(void*, void*)>(observable, f.vAttachObserver)(observable, &g_observer);
    PanesWithButton().insert(pane);
    log::Info("settings_menu: button added to the {} settings screen", ingame ? "in-game" : "main menu");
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

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    f             = {g.Offset(GameField::CSettingsScreen_Idler),
                     g.Offset(GameField::CSettingsScreen_Window),
                     g.Offset(GameField::TWindow_vGetSubWindow),
                     g.Offset(GameField::CGui_TypeMap),
                     g.Offset(GameField::CGuiTypeMap_vFind),
                     g.Offset(GameField::CGui_Graphics),
                     g.Offset(GameField::CGraphics_InstantiateArg),
                     g.Offset(GameField::CGuiType_vInstantiate),
                     g.Offset(GameField::TButton_Observable),
                     g.Offset(GameField::CButtonObservable_vAttach),
                     g.Offset(GameField::CEU3Dialog_Window),
                     g.Offset(GameField::CEU3Dialog_Size),
                     g.Offset(GameField::TWindow_vTryGetButton),
                     g.Offset(GameField::CGuiObject_vGetName),
                     g.Offset(GameField::TWindow_vTryGetInstantTextBox),
                     g.Offset(GameField::CGuiObject_TooltipHandler),
                     g.Offset(GameField::CCheckBox_State)};
    BuildRows();
    ForEachCheckbox([&](const std::string&, const std::string& section, const std::string& key) {
        g_values.push_back({section, key, ctx.config.GetString(section, key)});
    });
    const auto ui = ctx.dataDir / "ui";
    g_uiDir       = ui.string();
    if (!WriteFile(ui / "interface" / "eu4cp.gui", MakeGui())) {
        log::Error("settings_menu: cannot write the UI files in {}", g_uiDir);
        return false;
    }
    InstallTranslations(ui / "localisation");

    g_mount        = reinterpret_cast<MountFn>(g.Get(GameFn::PHYSFS_mount));
    g_localize     = reinterpret_cast<LocalizeFn>(g.Get(GameFn::PdxLocalizeAndReplace));
    g_attachObject = reinterpret_cast<AttachObjectFn>(g.Get(GameFn::CFixedWindow_AttachObject));
    g_getCheckbox  = reinterpret_cast<GetCheckboxFn>(g.Get(GameFn::CFixedWindow_GetCheckbox));
    g_activate     = reinterpret_cast<ActivateFn>(g.Get(GameFn::CCheckBox_ActivateCurrentState));
#ifdef _WIN32
    g_gameNew    = reinterpret_cast<GameNewFn>(g.Get(GameFn::Game_OperatorNewArray));
    g_gameDelete = reinterpret_cast<GameDeleteFn>(g.Get(GameFn::Game_OperatorDeleteSized));
#endif
    g_dialogCtor    = reinterpret_cast<DialogCtorFn>(g.Get(GameFn::CEU3Dialog_Ctor));
    g_addUpdateable = reinterpret_cast<AddUpdateableFn>(g.Get(GameFn::CEU3Idler_AddUpdateable));
    g_gui           = g.As<void*>(GameVar::CGui_pGui);
    ctx.hooks.Add(g.Get(GameFn::VFSInit), &VFSInitDetour, &g_vfsInit, "VFSInit");
    ctx.hooks.Add(g.Get(GameFn::CAchievementsManager_SetValidated),
                  &ValidatedDetour,
                  &g_validated,
                  "CAchievementsManager::SetValidated");
    ctx.hooks.Add(g.Get(GameFn::CSettingsScreen_SetupGamePane), &SetupPaneDetour, &g_setupPane, "CSettingsScreen::SetupGamePane");
    return ctx.hooks.Ok();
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
