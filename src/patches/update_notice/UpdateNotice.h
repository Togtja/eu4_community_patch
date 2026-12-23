#pragma once
// A newer version of the patch, for the icon in the main menu (settings_menu/MenuEntries.h).

#include <string>

namespace eu4cp::update_notice {

bool Pending();        // whether there is one to tell about, or one that waits for a restart
std::string Tooltip(); // what the icon says about it
void Ask();            // opens the dialog that installs it (or the page that shows how), with the next frame

} // namespace eu4cp::update_notice
