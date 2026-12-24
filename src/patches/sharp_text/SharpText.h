// For choose_font: the fonts in another typeface while the game runs.
#pragma once

namespace eu4cp::sharp_text {

// Loads every font again in the typeface choose_font::Chosen() now names, and has the buttons draw their text again. On
// the main thread, not while a frame is drawn.
void SwitchTypeface();

} // namespace eu4cp::sharp_text
