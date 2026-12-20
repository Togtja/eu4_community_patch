// UI steps for the autotest: the game's own menus, driven through the game's own widget functions.
//
//   autotest.ini: ui = click mainmenu/multi_player_button; type host_window/edit eu4cp; wait 2; ...
//
// A path is either one name, looked up in CGui's list of objects (as CGui::FindObject does, inlined on Windows: the
// first one of that name not being deleted; the list holds every widget, not only windows), or a window found that way, then
// child windows (CFixedWindow::GetFixedWindow) and the widget last (CFixedWindow::GetButton / GetEditBox). Steps:
//   click PATH        the button (CFixedWindow::GetButton, else GetGuiObject for the other button kinds) pressed
//                     and released as by the mouse (CButton::PressDown, CButton::Release(true)):
//                     Release notifies the click to the button's observers, as a real click does; waits until the
//                     button exists and is not disabled
//   type PATH TEXT    the edit box's text set (its CTextBuffer::SetString); TEXT is the rest of the step
//   wait SECONDS      waits
//   file PATH         waits until the file PATH exists, up to 300 s (the host waits for its guest this way)
//   select NAME       waits until a game called NAME shows up in the server list and selects it, as a click on it does
//   online            waits until the game has connected to Paradox's multiplayer service (-nakamamp), plus 2 s:
//                     before that the Multiplayer button does nothing
//   dump [TEXT]       logs the names in CGui's object list (those containing TEXT), to find paths
// Each step is tried every frame until it succeeds; a step that cannot succeed within 60 s fails the run.

#include "patches/autotest/UiDriver.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/Log.h"
#include "game/GameTypes.h"

namespace eu4cp::autotest::ui {
namespace {

using Clock = std::chrono::steady_clock;

constexpr double kStepTimeout = 60.0;
constexpr double kFileTimeout = 300.0; // another game has to start and join first

struct Step {
    std::string verb, path, text;
    double seconds = 0;
};

struct Point {
    int x, y;
};

using game::GameName;
using game::GameString;

using GetFixedWindowFn = void* (*)(void* window, const GameName& name, bool);
using GetWidgetFn      = void* (*)(void* window, const char* name);
using GetGuiObjectFn   = void* (*)(const void* window, const GameName& name);
using VoidFn           = void (*)(void* self);
using ReleaseFn        = void (*)(void* button, bool click, const Point* at);
using IsDisabledFn     = bool (*)(const void* button);
using SetStringFn      = void (*)(void* buffer, const GameName& text);
using GetNameFn        = const GameString* (*)(const void* object);

struct Api {
    void** gui;
    GetFixedWindowFn getFixedWindow;
    GetWidgetFn getButton, getEditBox;
    GetGuiObjectFn getGuiObject;
    VoidFn pressDown;
    ReleaseFn release;
    IsDisabledFn isDisabled;
    SetStringFn setString;
    int32_t objects, textBuffer, vGetName, toBeKilled;
    int32_t vIsWindow, windowGuiObject; // Windows
    int32_t attachedObjects;            // -1: not known (Linux: GetGuiObject finds attached objects)
};

// Allocated in Configure (the library's start-up may run before this file's dynamic initialisers).
Api* g_api                 = nullptr;
std::vector<Step>* g_steps = nullptr;
std::string* g_failure     = nullptr;
size_t g_next              = 0;
std::atomic<bool> g_online{false};
bool g_selected   = false;
const char* g_why = ""; // why the current step could not run yet
constinit Clock::time_point g_onlineAt{};
bool g_stepStarted = false;
constinit Clock::time_point g_stepStart{};

double SinceStepStart() {
    return std::chrono::duration<double>(Clock::now() - g_stepStart).count();
}

std::string Trim(std::string s) {
    s.erase(0, s.find_first_not_of(" \t"));
    s.erase(s.find_last_not_of(" \t\r") + 1);
    return s;
}

std::vector<std::string> Split(const std::string& path) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size()) {
        const size_t end = std::min(path.find('/', start), path.size());
        parts.push_back(path.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

// The object a list entry is part of. The list holds each object's CGuiObject part, which in a window sits at +0x30.
// Linux: the offset to the top, just before the vtable's first slot (as dynamic_cast<void*> finds it). Windows (no RTTI
// in this build): a window's part is TWindow's CGuiObject base (every window class starts with TWindow), any other
// object starts with its CGuiObject.
void* WholeObject(void* part) {
    if (!part)
        return nullptr;
#ifdef _WIN32
    using IsWindowFn  = bool (*)(const void* object);
    const bool window = (*reinterpret_cast<IsWindowFn const*>(*static_cast<const char* const*>(part) + g_api->vIsWindow))(part);
    return window ? static_cast<char*>(part) - g_api->windowGuiObject : part;
#else
    const auto* vtable = *static_cast<const intptr_t* const*>(part);
    return static_cast<char*>(part) + vtable[-2];
#endif
}

// CGui's list of objects (begin, end) and an object's name.
void* const* ObjectsBegin(void* gui) {
    return *reinterpret_cast<void* const* const*>(static_cast<char*>(gui) + g_api->objects);
}
void* const* ObjectsEnd(void* gui) {
    return *reinterpret_cast<void* const* const*>(static_cast<char*>(gui) + g_api->objects + 8);
}
const GameString* NameOf(const void* part) {
    return (*reinterpret_cast<GetNameFn const*>(*static_cast<const char* const*>(part) + g_api->vGetName))(part);
}

void* Find(const std::string& name) {
    void* gui = *g_api->gui;
    if (!gui)
        return nullptr;
    for (auto* const* p = ObjectsBegin(gui); p < ObjectsEnd(gui); ++p) {
        const GameString* objectName = NameOf(*p);
        if (objectName && objectName->size == name.size() && std::memcmp(objectName->Data(), name.data(), name.size()) == 0 &&
            !*(static_cast<const char*>(*p) + g_api->toBeKilled))
            return WholeObject(*p);
    }
    return nullptr;
}

// The window that holds the path's last part, or null.
void* ParentWindow(const std::vector<std::string>& parts) {
    void* window = Find(parts[0]);
    for (size_t i = 1; window && i + 1 < parts.size(); ++i)
        window = g_api->getFixedWindow(window, GameName(parts[i]), false);
    return window;
}

// The widget a path names: by name alone for a one-part path, else through its parent window.
void* Widget(const std::vector<std::string>& parts, GetWidgetFn get) {
    if (parts.size() == 1)
        return Find(parts[0]);
    void* window = ParentWindow(parts);
    return window ? get(window, parts.back().c_str()) : nullptr;
}

// CFixedWindow::GetGuiObject is a virtual of the window's CGuiObject base: on Windows its `this` is that part.
void* GetGuiObject(void* window, const std::string& name) {
#ifdef _WIN32
    void* self = static_cast<char*>(window) + g_api->windowGuiObject;
#else
    void* self = window;
#endif
    return WholeObject(g_api->getGuiObject(self, GameName(name)));
}

// An object attached to the window (CFixedWindow::AttachObject, as settings_menu adds its button), by name: on
// Windows neither GetButton nor GetGuiObject looks there.
void* Attached(void* window, const std::string& name) {
    if (g_api->attachedObjects < 0)
        return nullptr;
    const char* list   = static_cast<const char*>(window) + g_api->attachedObjects;
    auto* const* begin = *reinterpret_cast<void* const* const*>(list);
    auto* const* end   = *reinterpret_cast<void* const* const*>(list + 8);
    for (auto* const* p = begin; p < end; ++p) {
        const GameString* objectName = *p ? NameOf(*p) : nullptr;
        if (objectName && objectName->Text() == name)
            return WholeObject(*p);
    }
    return nullptr;
}

void Dump(const std::string& filter) {
    void* gui = *g_api->gui;
    if (!gui)
        return log::Info("autotest: ui dump: no gui");
    auto* const* begin = ObjectsBegin(gui);
    auto* const* end   = ObjectsEnd(gui);
    std::string names;
    for (auto* const* p = begin; p < end; ++p) {
        const GameString* objectName = NameOf(*p);
        const std::string name       = objectName ? objectName->Text() : std::string();
        if (objectName && (filter.empty() || name.find(filter) != std::string::npos)) {
            char where[64];
            std::snprintf(where, sizeof where, "@%p vt %p", *p, *static_cast<void* const*>(*p));
            names += (names.empty() ? "" : ", ") + name + where;
        }
    }
    log::Info("autotest: ui dump{}: {} objects; {}", filter.empty() ? "" : " \"" + filter + "\"", end - begin, names);
}

// True when the step is done.
bool Run(const Step& s) {
    if (s.verb == "wait")
        return SinceStepStart() >= s.seconds;
    if (s.verb == "file") {
        g_why = "the file was not made";
        std::error_code ec;
        return std::filesystem::exists(s.path, ec);
    }
    if (s.verb == "select") {
        g_why = "no game of that name was listed";
        return g_selected;
    }
    if (s.verb == "online") {
        if (!g_online.load())
            return false;
        if (g_onlineAt == Clock::time_point{})
            g_onlineAt = Clock::now();
        return std::chrono::duration<double>(Clock::now() - g_onlineAt).count() >= 2.0;
    }
    if (s.verb == "dump") {
        Dump(s.text);
        return true;
    }
    const auto parts = Split(s.path);
    if (parts.size() > 1 && !ParentWindow(parts)) {
        g_why = "its window was not found";
        return false;
    }
    if (s.verb == "click") {
        void* button = Widget(parts, g_api->getButton);
        if (!button && parts.size() > 1) { // other button kinds (CButtonStandard, CMultiSpriteButton), attached ones
            void* window = ParentWindow(parts);
            button       = GetGuiObject(window, parts.back());
            if (!button)
                button = Attached(window, parts.back());
        }
        if (!button) {
            g_why = "the button was not found";
            return false;
        }
        if (g_api->isDisabled(button)) {
            g_why = "the button stayed disabled";
            return false;
        }
        const Point at{0, 0};
        g_api->pressDown(button);
        g_api->release(button, true, &at);
        return true;
    }
    if (s.verb == "type") {
        void* box = Widget(parts, g_api->getEditBox);
        if (!box) {
            g_why = "the edit box was not found";
            return false;
        }
        g_api->setString(static_cast<char*>(box) + g_api->textBuffer, GameName(s.text));
        return true;
    }
    return false;
}

} // namespace

bool Configure(const std::string& steps, const GameBinding& g) {
    for (GameFn fn : {GameFn::CFixedWindow_GetFixedWindow,
                      GameFn::CFixedWindow_GetButton,
                      GameFn::CFixedWindow_GetEditBox,
                      GameFn::CFixedWindow_GetGuiObject,
                      GameFn::CButton_PressDown,
                      GameFn::CButton_Release,
                      GameFn::CButton_IsDisabled,
                      GameFn::CTextBuffer_SetString})
        if (!g.Has(fn)) {
            log::Error("autotest: ui: {} not found; no ui steps", GameFnId(fn));
            return false;
        }
    if (!g.Has(GameVar::CGui_pGui) || !g.Has(GameField::CGui_Objects) || !g.Has(GameField::CEditBox_TextBuffer) ||
        !g.Has(GameField::CGuiObject_vGetName) || !g.Has(GameField::CGuiObject_ToBeKilled)
#ifdef _WIN32
        || !g.Has(GameField::CGuiObject_vIsWindow) || !g.Has(GameField::TWindow_GuiObject)
#endif
    ) {
        log::Error("autotest: ui: gui fields not known; no ui steps");
        return false;
    }
    g_api = new Api{
        g.As<void*>(GameVar::CGui_pGui),
        reinterpret_cast<GetFixedWindowFn>(g.Get(GameFn::CFixedWindow_GetFixedWindow)),
        reinterpret_cast<GetWidgetFn>(g.Get(GameFn::CFixedWindow_GetButton)),
        reinterpret_cast<GetWidgetFn>(g.Get(GameFn::CFixedWindow_GetEditBox)),
        reinterpret_cast<GetGuiObjectFn>(g.Get(GameFn::CFixedWindow_GetGuiObject)),
        reinterpret_cast<VoidFn>(g.Get(GameFn::CButton_PressDown)),
        reinterpret_cast<ReleaseFn>(g.Get(GameFn::CButton_Release)),
        reinterpret_cast<IsDisabledFn>(g.Get(GameFn::CButton_IsDisabled)),
        reinterpret_cast<SetStringFn>(g.Get(GameFn::CTextBuffer_SetString)),
        g.Offset(GameField::CGui_Objects),
        g.Offset(GameField::CEditBox_TextBuffer),
        g.Offset(GameField::CGuiObject_vGetName),
        g.Offset(GameField::CGuiObject_ToBeKilled),
#ifdef _WIN32
        g.Offset(GameField::CGuiObject_vIsWindow),
        g.Offset(GameField::TWindow_GuiObject),
#else
        0,
        0,
#endif
        g.Has(GameField::CFixedWindow_AttachedObjects) ? g.Offset(GameField::CFixedWindow_AttachedObjects) : -1,
    };
    g_steps      = new std::vector<Step>();
    g_failure    = new std::string();
    size_t start = 0;
    while (start <= steps.size()) {
        const size_t end      = std::min(steps.find(';', start), steps.size());
        const std::string one = Trim(steps.substr(start, end - start));
        start                 = end + 1;
        if (one.empty())
            continue;
        Step s;
        const size_t sp1       = std::min(one.find(' '), one.size());
        s.verb                 = one.substr(0, sp1);
        const std::string rest = Trim(one.substr(std::min(sp1 + 1, one.size())));
        if (s.verb == "wait") {
            s.seconds = std::strtod(rest.c_str(), nullptr);
        }
        else if (s.verb == "click" || s.verb == "file") {
            s.path = rest;
        }
        else if (s.verb == "type") {
            const size_t sp2 = std::min(rest.find(' '), rest.size());
            s.path           = rest.substr(0, sp2);
            s.text           = rest.substr(std::min(sp2 + 1, rest.size()));
        }
        else if (s.verb == "select" || s.verb == "dump") {
            s.text = rest;
        }
        else if (s.verb != "online") {
            log::Error("autotest: ui: unknown step \"{}\"; no ui steps", one);
            return false;
        }
        g_steps->push_back(s);
    }
    log::Info("autotest: ui: {} step(s)", g_steps->size());
    return true;
}

bool Configured() {
    return g_steps != nullptr;
}

void Tick() {
    if (!g_steps || g_next >= g_steps->size() || !g_failure->empty())
        return;
    const Step& s = (*g_steps)[g_next];
    if (!g_stepStarted) {
        g_stepStarted = true;
        g_stepStart   = Clock::now();
    }
    if (Run(s)) {
        log::Info("autotest: ui step {} done: {} {}{}", g_next + 1, s.verb, s.path, s.text.empty() ? "" : " " + s.text);
        ++g_next;
        g_stepStarted = false;
        return;
    }
    const double limit = s.verb == "file" ? kFileTimeout : kStepTimeout;
    if (SinceStepStart() > limit)
        *g_failure = "ui step " + std::to_string(g_next + 1) + " (" + s.verb + " " + s.path + ") not possible within " +
                     std::to_string(int(limit)) + " s: " + g_why;
}

std::string WantedServer() {
    if (!g_steps || g_next >= g_steps->size() || (*g_steps)[g_next].verb != "select")
        return {};
    return (*g_steps)[g_next].text;
}

void Selected() {
    g_selected = true;
}

void SetOnline() {
    g_online.store(true);
}

bool Done() {
    return g_steps && g_next >= g_steps->size();
}

const std::string& Failure() {
    static const std::string none;
    return g_failure ? *g_failure : none;
}

} // namespace eu4cp::autotest::ui
