// The question whether to restart the game now, after a change that acts from its next start only.
#pragma once

namespace eu4cp::settings_menu {

// Asks at the next frame, when the window whose button was clicked has closed. Not in a multiplayer game, and not
// without the settings_menu patch.
void AskToRestart();

} // namespace eu4cp::settings_menu
