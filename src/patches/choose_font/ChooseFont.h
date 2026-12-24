// Which typeface sharp_text draws the fonts it replaces in.
#pragma once

#include <optional>
#include <string>

#include "core/FontSheet.h"

namespace eu4cp::choose_font {

// Null: the game's own.
const Typeface* Chosen();

// The fonts the names in the settings row are shown in: one of the game's, each in another typeface (null: the game's).
struct Sample {
    std::string path; // of the game's font
    const Typeface* typeface = nullptr;
};
std::optional<Sample> SampleOf(const std::string& path);

} // namespace eu4cp::choose_font
