#pragma once
// The game's own yes/no dialog (NDialog::ShowConfirm), its texts, and its restart, for patches that ask the player.

#include <span>
#include <string>
#include <utility>

#include "game/GameBinding.h"

namespace eu4cp::game::dialog {

// What the functions below need, for a patch's `needs` lists.
std::span<const GameFn> Needs();
std::span<const GameVar> NeedsVars();
bool Bind(const GameBinding& game);

// The text of a localisation key with every "{NAME}" replaced; `fallback` if the patch's texts are not loaded.
using Values = std::initializer_list<std::pair<const char*, std::string>>;
std::string Text(const char* key, const char* fallback, const Values& values = {});

// Ok calls `yes`, Cancel does nothing. Not from within another dialog's button: that one is still closing.
void Ask(const std::string& title, const std::string& text, void (*yes)());

// As the game restarts itself from its menu: with the arguments it was started with (a user folder), without the launcher.
void RestartGame();

} // namespace eu4cp::game::dialog
