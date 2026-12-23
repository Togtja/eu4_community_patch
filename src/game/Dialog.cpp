#include "game/Dialog.h"

#include "core/Log.h"
#include "game/GameTypes.h"

namespace eu4cp::game::dialog {
namespace {

using LocalizeFn = void (*)(GameString* out, const char* key, const void* pairs, int count);
using RestartFn  = void (*)(void* app, const void* arguments); // const CArray<CString>&
using ConfirmFn  = void* (*)(const GameName& title, const GameName& text, bool, const GameCallback& yes, const GameCallback& no);

LocalizeFn g_localize = nullptr;
ConfirmFn g_confirm   = nullptr;
RestartFn g_restart   = nullptr;

constexpr GameFn kNeeds[] = {
    GameFn::NDialog_ShowConfirm,
    GameFn::CApplication_Restart,
    GameFn::PdxLocalizeAndReplace,
#ifdef _WIN32 // the game's strings are freed on the game's heap
    GameFn::Game_OperatorNewArray,
    GameFn::Game_OperatorDeleteSized,
#else
    GameFn::CApplication_AccessInstance,
#endif
};
#ifdef _WIN32 // CApplication::AccessInstance is inlined there
constexpr GameVar kNeedsVars[] = {GameVar::CApplication_pInstance};
void** g_appPointer            = nullptr;
void* Application() {
    return *g_appPointer;
}
#else
using AppFn = void* (*)();
AppFn g_app = nullptr;
void* Application() {
    return g_app();
}
#endif

void Nothing() {}

} // namespace

std::span<const GameFn> Needs() {
    return kNeeds;
}
std::span<const GameVar> NeedsVars() {
#ifdef _WIN32
    return kNeedsVars;
#else
    return {};
#endif
}

bool Bind(const GameBinding& g) {
    for (const GameFn fn : Needs())
        if (!g.Has(fn))
            return false;
    for (const GameVar var : NeedsVars())
        if (!g.Has(var))
            return false;
    g_localize = reinterpret_cast<LocalizeFn>(g.Get(GameFn::PdxLocalizeAndReplace));
    g_confirm  = reinterpret_cast<ConfirmFn>(g.Get(GameFn::NDialog_ShowConfirm));
    g_restart  = reinterpret_cast<RestartFn>(g.Get(GameFn::CApplication_Restart));
#ifdef _WIN32
    g_appPointer = g.As<void*>(GameVar::CApplication_pInstance);
#else
    g_app = reinterpret_cast<AppFn>(g.Get(GameFn::CApplication_AccessInstance));
#endif
    return BindHeap(g);
}

std::string Text(const char* key, const char* fallback, const Values& values) {
    GameString localised{};
    g_localize(&localised, key, nullptr, 0);
    std::string text = localised.Text();
    localised.Free();
    if (text == key)
        text = fallback;
    for (const auto& [name, value] : values)
        for (size_t at = 0; (at = text.find(name, at)) != std::string::npos; at += value.size())
            text.replace(at, std::string(name).size(), value);
    return text;
}

void Ask(const std::string& title, const std::string& text, void (*yes)()) {
    const GameCallback accept(yes), decline(&Nothing);
    g_confirm(GameName(title), GameName(text), true, accept, decline);
}

void RestartGame() {
    const GameName argument(std::string("-skiplauncher"));               // short: held in the string itself on Windows
    const GameName* list[3] = {&argument, &argument + 1, &argument + 1}; // a vector of one CString: begin, end, capacity
    log::Info("eu4cp: restarting the game");
    if (void* app = Application())
        g_restart(app, list);
}

} // namespace eu4cp::game::dialog
