// Enlarges a bitmap font of the game: an AngelCode BMFont text file (.fnt) and its picture.
#pragma once

#include <expected>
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

// The line height in a .fnt file; 0 if it has none.
int FontLineHeight(std::string_view fnt);

} // namespace eu4cp
