#pragma once
// The patch in the game's own menus. Main menu: an icon that shows the patch is running (another one when an update is
// out, see update_notice) and a button that opens the settings window. In a game: a row in the menu behind Escape.

#include <filesystem>
#include <string>

#include "patches/Patches.h"

namespace eu4cp::settings_menu::entries {

// Their types for the patch's interface file, and their pictures and sprites, written into the patch's UI folder.
std::string GuiTypes();
bool WriteFiles(const std::filesystem::path& ui);

// Adds the row to the in-game menu, if there is one and it has none yet.
void AddToGameMenu();

bool Install(PatchContext& ctx, void (*openSettings)());

} // namespace eu4cp::settings_menu::entries
