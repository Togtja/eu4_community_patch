// Enlarges a bitmap font of the game: an AngelCode BMFont text file (.fnt) and its picture.
#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace eu4cp {

struct FontFiles {
    std::string fnt;
    std::string tga;
};

// The same font with letters `times` as large, their edges sharp. `picture` is a TGA or DDS file. Every size in the
// new .fnt is `times` the old one, except `base` (the game places icons in text by it, without the font's scale).
// The error says what cannot be read.
std::expected<FontFiles, std::string> EnlargeFont(std::string_view fnt, std::string_view picture, int times);

// A typeface the patch brings along (fonts/README.md).
struct Typeface {
    std::string_view key;  // in eu4cp.ini
    std::string_view name; // for the player
    std::span<const unsigned char> medium;
    std::span<const unsigned char> bold;
};
std::span<const Typeface> Typefaces();

// The same font with its letters drawn anew, `times` as large, in another typeface: as wide as the old ones on
// average, on the same baseline, in the old colour and with a soft shadow if the old ones have one. Only for the
// typefaces the game's own text uses (a mod's other typeface stays), and only for the letters whose old picture shows
// that letter (a mod's other alphabet stays); the rest is enlarged as above. The error says why a font stays as it is.
std::expected<FontFiles, std::string>
RedrawFont(std::string_view fnt, std::string_view picture, int times, const Typeface& typeface);

// The line height in a .fnt file; 0 if it has none.
int FontLineHeight(std::string_view fnt);

} // namespace eu4cp
