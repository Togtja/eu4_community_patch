#pragma once
// The game's widgets: finding them by name and making them from the types in interface files.

#include <string>

#include "game/GameBinding.h"
#include "game/GameTypes.h"

namespace eu4cp::game::gui {

// What the functions below need; false if something is missing.
bool Bind(const GameBinding& game);

// CGui's list of every widget, windows included: its CGuiObject parts, [Begin, End). Null before the interface exists.
void* const* Begin();
void* const* End();
const GameString* NameOf(const void* part); // a widget's name, or null

// The object a CGuiObject part belongs to (in a window the part does not come first), or null for null.
void* WholeObject(void* part);

// The first widget of that name that is not being deleted, as CGui::FindObject finds it (inlined on Windows), or null.
void* Find(const std::string& name);

// The widget of that name that was added to a window with CFixedWindow::AttachObject, or null.
void* Attached(void* window, const std::string& name);

// A new widget of a type from an interface file, as CGui::CreateButtonStandard makes one, or null if there is no such
// type. It is in CGui's list, so the game updates it (a button lights up under the mouse) and deletes it with its window,
// but it belongs to no window yet (CFixedWindow::AttachObject). Needs BindMake.
bool BindMake(const GameBinding& game);
void* Make(const std::string& type);

} // namespace eu4cp::game::gui
