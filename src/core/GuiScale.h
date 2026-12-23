// The size the game's interface should have on a screen.
#pragma once

#include <algorithm>
#include <string_view>

namespace eu4cp {

// The GUI scale, in thousandths as the game keeps it and in its steps of 0.1, at which the interface has at least the
// room it was drawn for (1920x1080): 1300 at 2560x1440, 2000 at 3840x2160, 1000 at 1920x1080 and below.
// `enlarged`: how much larger a mod has made the interface already, in the same unit.
constexpr int SuggestedGuiScale(int width, int height, int enlarged = 1000) {
    const int wanted = std::max(std::min(width * 10 / 1920, height * 10 / 1080) * 100, 1000);
    return std::max(wanted * 10 / enlarged * 100, 1000);
}

// How much larger a mod's version of the game's standard button is, in thousandths, from the start of its .dds file: 1000
// if it is not larger both ways. A mod that enlarges the whole interface enlarges this too, other mods leave it alone.
inline constexpr const char* kStandardButton = "gfx/interface/button_type_1.dds";
constexpr int ButtonEnlargement(std::string_view dds) {
    constexpr int kWidth = 149, kHeight = 31; // of the game's own
    if (dds.size() < 20 || !dds.starts_with("DDS "))
        return 1000;
    const auto number = [dds](size_t at) {
        return static_cast<unsigned char>(dds[at]) + 256 * static_cast<unsigned char>(dds[at + 1]);
    };
    const auto tenths = [](int size, int normal) {
        return (size * 10 + normal / 2) / normal;
    };
    return std::clamp(std::min(tenths(number(16), kWidth), tenths(number(12), kHeight)), 10, 40) * 100;
}

} // namespace eu4cp
