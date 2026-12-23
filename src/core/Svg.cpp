#include "core/Svg.h"

#include <nanosvg.h>
#include <nanosvgrast.h>

#include <algorithm>
#include <memory>
#include <utility>

namespace eu4cp {

std::string SvgToTga(std::string_view svg, int size) {
    std::string text(svg); // nsvgParse writes into it
    const std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", 96), &nsvgDelete);
    const std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rasterizer(nsvgCreateRasterizer(),
                                                                                      &nsvgDeleteRasterizer);
    if (!image || !rasterizer || !image->shapes || image->width <= 0 || image->height <= 0 || size <= 0 || size > 4096)
        return {};

    // Uncompressed, 32 bits a pixel (8 of them transparency), first row at the top.
    std::string tga(18, '\0');
    tga[2]  = 2;
    tga[12] = tga[14] = char(size & 0xff);
    tga[13] = tga[15] = char(size >> 8);
    tga[16]           = 32;
    tga[17]           = 0x28;
    const size_t head = tga.size();
    tga.resize(head + size_t(size) * size_t(size) * 4);
    nsvgRasterize(rasterizer.get(),
                  image.get(),
                  0,
                  0,
                  float(size) / std::max(image->width, image->height),
                  reinterpret_cast<unsigned char*>(tga.data() + head),
                  size,
                  size,
                  size * 4);
    for (size_t i = head; i < tga.size(); i += 4)
        std::swap(tga[i], tga[i + 2]); // red and blue are the other way round in a TGA
    return tga;
}

} // namespace eu4cp
