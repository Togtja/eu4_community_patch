// Pictures of the game's interface: reads its TGA and DDS files, writes TGA ones.
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace eu4cp {

// Red, green, blue, alpha from 0 to 1, the colours multiplied by alpha (so that transparent pixels, whatever their
// colour, do not bleed into their neighbours).
using Pixel = std::array<float, 4>;

inline constexpr int kLargestSide = 4096; // of a picture

struct Picture {
    int width  = 0;
    int height = 0;
    std::vector<Pixel> pixels;
    Picture() = default;
    Picture(int w, int h) : width(w), height(h), pixels(static_cast<size_t>(w) * static_cast<size_t>(h)) {}
    Pixel& At(int x, int y) { return pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)]; }
    const Pixel& At(int x, int y) const {
        return pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
    }
};

// A TGA (32-bit) or DDS file (24- or 32-bit, DXT1, DXT3 or DXT5; its largest picture). Nothing if it is in another format.
std::optional<Picture> ReadPicture(std::string_view file);
// Its height without reading the rest; 0 if it is no such file.
int PictureHeight(std::string_view file);
std::string WriteTga(const Picture& p);

} // namespace eu4cp
