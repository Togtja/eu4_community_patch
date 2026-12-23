// Draws an SVG picture as a TGA file, a format the game reads.
#pragma once

#include <string>
#include <string_view>

namespace eu4cp {

// A square picture, size x size pixels with transparency. Empty if the SVG cannot be read. Text is not drawn.
std::string SvgToTga(std::string_view svg, int size);

} // namespace eu4cp
