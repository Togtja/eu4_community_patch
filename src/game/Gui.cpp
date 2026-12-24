#include "game/Gui.h"

#include <cstdint>
#include <cstring>

namespace eu4cp::game::gui {
namespace {

using GetNameFn = const GameString* (*)(const void* object);
#ifdef _WIN32
using FindTypeFn = void* (*)(void* typeMap, const GameName& name);
#else
using FindTypeFn = void* (*)(void* typeMap, const char* name);
#endif
using InstantiateFn = void* (*)(void* type, void* graphics, void* gui, void* parent, void* arg);
using AddObjectFn   = void (*)(void* gui, void* object);

void** g_gui = nullptr; // &CGui::_pGui
int32_t g_objects, g_vGetName, g_toBeKilled, g_attached;
#ifdef _WIN32
int32_t g_vIsWindow, g_windowGuiObject;
#endif
int32_t g_typeMap, g_vFindType, g_graphics, g_graphicsArg, g_vInstantiate;
AddObjectFn g_addObject = nullptr;

template<class Fn>
Fn Virtual(const void* object, int32_t offset) {
    return *reinterpret_cast<const Fn*>(*static_cast<const char* const*>(object) + offset);
}

void* const* ListEdge(int32_t offset) {
    void* gui = g_gui ? *g_gui : nullptr;
    return gui ? *reinterpret_cast<void* const* const*>(static_cast<char*>(gui) + g_objects + offset) : nullptr;
}

} // namespace

bool Bind(const GameBinding& g) {
    if (!g.Has(GameVar::CGui_pGui) || !g.Has(GameField::CGui_Objects) || !g.Has(GameField::CGuiObject_vGetName) ||
        !g.Has(GameField::CGuiObject_ToBeKilled) || !g.Has(GameField::CFixedWindow_AttachedObjects))
        return false;
#ifdef _WIN32
    if (!g.Has(GameField::CGuiObject_vIsWindow) || !g.Has(GameField::TWindow_GuiObject))
        return false;
    g_vIsWindow       = g.Offset(GameField::CGuiObject_vIsWindow);
    g_windowGuiObject = g.Offset(GameField::TWindow_GuiObject);
#endif
    g_gui        = g.As<void*>(GameVar::CGui_pGui);
    g_objects    = g.Offset(GameField::CGui_Objects);
    g_vGetName   = g.Offset(GameField::CGuiObject_vGetName);
    g_toBeKilled = g.Offset(GameField::CGuiObject_ToBeKilled);
    g_attached   = g.Offset(GameField::CFixedWindow_AttachedObjects);
    return true;
}

void* const* Begin() {
    return ListEdge(0);
}
void* const* End() {
    return ListEdge(8);
}

const GameString* NameOf(const void* part) {
    return Virtual<GetNameFn>(part, g_vGetName)(part);
}

// Linux: the offset to the top, just before the vtable's first slot (as dynamic_cast<void*> finds it). Windows (no RTTI
// in this build): a window's part is TWindow's CGuiObject base (every window class starts with TWindow), any other
// object starts with its CGuiObject.
void* WholeObject(void* part) {
    if (!part)
        return nullptr;
#ifdef _WIN32
    using IsWindowFn = bool (*)(const void* object);
    return Virtual<IsWindowFn>(part, g_vIsWindow)(part) ? static_cast<char*>(part) - g_windowGuiObject : part;
#else
    const auto* vtable = *static_cast<const intptr_t* const*>(part);
    return static_cast<char*>(part) + vtable[-2];
#endif
}

void* Find(const std::string& name) {
    for (auto* const* p = Begin(); p < End(); ++p) {
        const GameString* objectName = NameOf(*p);
        if (objectName && objectName->size == name.size() && std::memcmp(objectName->Data(), name.data(), name.size()) == 0 &&
            !*(static_cast<const char*>(*p) + g_toBeKilled))
            return WholeObject(*p);
    }
    return nullptr;
}

void* Attached(void* window, const std::string& name) {
    const char* list   = static_cast<const char*>(window) + g_attached; // a vector: begin, end
    auto* const* begin = *reinterpret_cast<void* const* const*>(list);
    auto* const* end   = *reinterpret_cast<void* const* const*>(list + 8);
    for (auto* const* p = begin; p < end; ++p) {
        const GameString* objectName = *p ? NameOf(*p) : nullptr;
        if (objectName && objectName->Text() == name)
            return WholeObject(*p);
    }
    return nullptr;
}

bool BindMake(const GameBinding& g) {
    if (!g.Has(GameFn::CGui_AddGuiObject) || !g.Has(GameVar::CGui_pGui) || !g.Has(GameField::CGui_TypeMap) ||
        !g.Has(GameField::CGuiTypeMap_vFind) || !g.Has(GameField::CGui_Graphics) || !g.Has(GameField::CGraphics_InstantiateArg) ||
        !g.Has(GameField::CGuiType_vInstantiate))
        return false;
    g_gui          = g.As<void*>(GameVar::CGui_pGui);
    g_typeMap      = g.Offset(GameField::CGui_TypeMap);
    g_vFindType    = g.Offset(GameField::CGuiTypeMap_vFind);
    g_graphics     = g.Offset(GameField::CGui_Graphics);
    g_graphicsArg  = g.Offset(GameField::CGraphics_InstantiateArg);
    g_vInstantiate = g.Offset(GameField::CGuiType_vInstantiate);
    g_addObject    = reinterpret_cast<AddObjectFn>(g.Get(GameFn::CGui_AddGuiObject));
    return true;
}

void* Make(const std::string& typeName) {
    char* gui = g_gui ? static_cast<char*>(*g_gui) : nullptr;
    if (!gui)
        return nullptr;
    void* typeMap = gui + g_typeMap;
#ifdef _WIN32
    void* type = Virtual<FindTypeFn>(typeMap, g_vFindType)(typeMap, GameName(typeName));
#else
    void* type = Virtual<FindTypeFn>(typeMap, g_vFindType)(typeMap, typeName.c_str());
#endif
    if (!type)
        return nullptr;
    char* graphics = *reinterpret_cast<char**>(gui + g_graphics);
    void* arg      = *reinterpret_cast<void**>(graphics + g_graphicsArg);
    void* object   = Virtual<InstantiateFn>(type, g_vInstantiate)(type, graphics, gui, nullptr, arg);
    if (object)
        g_addObject(gui, object);
    return object;
}

} // namespace eu4cp::game::gui
