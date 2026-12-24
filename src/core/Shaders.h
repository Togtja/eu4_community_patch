// Interface shaders (gfx/FX/*.shader) that draw pictures cleanly at another size than their own.
#pragma once

#include <string>
#include <string_view>

namespace eu4cp {

// The shader with each picture sampled smoothly and then sharpened by its neighbours on the screen, where the game takes
// the nearest pixel, which doubles some rows and not others when the interface is scaled. At a picture's own size smooth
// sampling is exact, but the sharpening is not: not for an unscaled interface. Empty if the shader samples no picture.
std::string WithSharpPictures(std::string_view shader);

// The shader with its pictures sampled smoothly, and nothing else changed. Empty if they are already.
std::string WithSmoothPictures(std::string_view shader);

} // namespace eu4cp
