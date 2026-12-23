#include "core/Picture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace eu4cp {
namespace {

unsigned Byte(std::string_view file, size_t at) {
    return at < file.size() ? static_cast<unsigned char>(file[at]) : 0;
}
unsigned Word(std::string_view file, size_t at) {
    return Byte(file, at) | Byte(file, at + 1) << 8;
}
uint32_t Long(std::string_view file, size_t at) {
    return Word(file, at) | Word(file, at + 2) << 16;
}

Pixel FromBytes(unsigned r, unsigned g, unsigned b, unsigned a) {
    const float alpha = static_cast<float>(a) / 255.0F;
    return {static_cast<float>(r) / 255.0F * alpha,
            static_cast<float>(g) / 255.0F * alpha,
            static_cast<float>(b) / 255.0F * alpha,
            alpha};
}

bool GoodSize(unsigned w, unsigned h) {
    // Mods have strips of icons far wider than any screen.
    constexpr int kLongest = 32768;
    return w > 0 && h > 0 && w <= kLongest && h <= kLongest && int64_t{w} * h <= int64_t{kLargestSide} * kLargestSide;
}

// 32-bit TGA, plain (type 2) or run-length encoded (type 10).
std::optional<Picture> ReadTga(std::string_view file) {
    const unsigned type = Byte(file, 2);
    const unsigned w = Word(file, 12), h = Word(file, 14);
    if (file.size() < 18 || (type != 2 && type != 10) || Byte(file, 16) != 32 || !GoodSize(w, h))
        return std::nullopt;
    Picture p(static_cast<int>(w), static_cast<int>(h));
    const bool topDown = (Byte(file, 17) & 0x20) != 0;
    size_t at          = 18 + Byte(file, 0);
    size_t repeat = 0, literal = 0;
    for (size_t i = 0; i < p.pixels.size(); ++i) {
        if (type == 10 && repeat == 0 && literal == 0) {
            const unsigned packet                     = Byte(file, at++);
            ((packet & 0x80) != 0 ? repeat : literal) = (packet & 0x7f) + 1;
        }
        if (at + 4 > file.size())
            return std::nullopt;
        const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
        p.At(x, topDown ? y : p.height - 1 - y) =
            FromBytes(Byte(file, at + 2), Byte(file, at + 1), Byte(file, at), Byte(file, at + 3));
        if (repeat > 0) {
            if (--repeat == 0)
                at += 4;
        }
        else {
            at += 4;
            if (literal > 0)
                --literal;
        }
    }
    return p;
}

// One 4x4 block of colours (DXT1, and the second half of DXT3 and DXT5). `oneBit`: DXT1's transparent fourth colour.
std::array<std::array<unsigned, 4>, 16> DxtColours(std::string_view file, size_t at, bool oneBit) {
    const unsigned c0 = Word(file, at), c1 = Word(file, at + 2);
    const auto split = [](unsigned c) {
        return std::array<unsigned, 4>{(c >> 11 & 31) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31, 255};
    };
    std::array<std::array<unsigned, 4>, 4> colour{split(c0), split(c1)};
    for (size_t i = 0; i < 3; ++i) {
        const unsigned a = colour[0][i], b = colour[1][i];
        const bool four = c0 > c1 || !oneBit;
        colour[2][i]    = four ? (2 * a + b) / 3 : (a + b) / 2;
        colour[3][i]    = four ? (a + 2 * b) / 3 : 0;
    }
    colour[2][3]        = 255;
    colour[3][3]        = c0 > c1 || !oneBit ? 255 : 0;
    const uint32_t bits = Long(file, at + 4);
    std::array<std::array<unsigned, 4>, 16> block{};
    for (size_t i = 0; i < 16; ++i)
        block[i] = colour[bits >> (2 * i) & 3];
    return block;
}

// The alphas of a DXT5 block.
std::array<unsigned, 16> Dxt5Alphas(std::string_view file, size_t at) {
    const unsigned a0 = Byte(file, at), a1 = Byte(file, at + 1);
    std::array<unsigned, 8> alpha{a0, a1};
    for (unsigned i = 1; i < 7; ++i) {
        if (a0 > a1)
            alpha[i + 1] = ((7 - i) * a0 + i * a1) / 7;
        else
            alpha[i + 1] = i < 5 ? ((5 - i) * a0 + i * a1) / 5 : i == 5 ? 0U : 255U;
    }
    const uint64_t bits = Long(file, at + 2) | static_cast<uint64_t>(Word(file, at + 6)) << 32;
    std::array<unsigned, 16> block{};
    for (size_t i = 0; i < 16; ++i)
        block[i] = alpha[bits >> (3 * i) & 7];
    return block;
}

// Rows of plain pixels from `at`, blue first unless `redFirst`.
std::optional<Picture> ReadPlain(std::string_view file, size_t at, uint32_t w, uint32_t h, size_t bytes, bool redFirst) {
    Picture p(static_cast<int>(w), static_cast<int>(h));
    if (file.size() < at + p.pixels.size() * bytes)
        return std::nullopt;
    for (Pixel& pixel : p.pixels) {
        const unsigned first = Byte(file, at), green = Byte(file, at + 1), third = Byte(file, at + 2);
        const unsigned alpha = bytes == 4 ? Byte(file, at + 3) : 255;
        pixel                = redFirst ? FromBytes(first, green, third, alpha) : FromBytes(third, green, first, alpha);
        at += bytes;
    }
    return p;
}

// 24- or 32-bit DDS, or DXT1, DXT3 or DXT5; the largest picture only.
std::optional<Picture> ReadDds(std::string_view file) {
    constexpr size_t kHeader = 128;
    const uint32_t w = Long(file, 16), h = Long(file, 12);
    if (file.size() < kHeader || !GoodSize(w, h))
        return std::nullopt;
    if ((Long(file, 80) & 4) == 0) {
        // Blue, green, red, alpha, as the game's fonts are.
        const uint32_t bits = Long(file, 88);
        if ((bits != 24 && bits != 32) || Long(file, 92) != 0xff0000)
            return std::nullopt;
        return ReadPlain(file, kHeader, w, h, bits / 8, false);
    }
    const std::string_view kind = file.substr(84, 4);
    if (kind == "DX10") {
        constexpr size_t kLongHeader = 148;
        const uint32_t format        = Long(file, kHeader); // DXGI_FORMAT
        const bool rgba              = format == 28 || format == 29;
        if (!rgba && format != 87 && format != 91)
            return std::nullopt;
        return ReadPlain(file, kLongHeader, w, h, 4, rgba);
    }
    if (kind != "DXT1" && kind != "DXT3" && kind != "DXT5")
        return std::nullopt;
    Picture p(static_cast<int>(w), static_cast<int>(h));
    const size_t size = kind == "DXT1" ? 8 : 16;
    size_t at         = kHeader;
    for (int by = 0; by < p.height; by += 4) {
        for (int bx = 0; bx < p.width; bx += 4, at += size) {
            if (at + size > file.size())
                return std::nullopt;
            auto block = DxtColours(file, at + size - 8, kind == "DXT1");
            if (kind == "DXT3") {
                for (size_t i = 0; i < 16; ++i)
                    block[i][3] = (Byte(file, at + i / 2) >> (i % 2 * 4) & 15) * 17;
            }
            else if (kind == "DXT5") {
                const auto alphas = Dxt5Alphas(file, at);
                for (size_t i = 0; i < 16; ++i)
                    block[i][3] = alphas[i];
            }
            for (int i = 0; i < 16; ++i) {
                const int x = bx + i % 4, y = by + i / 4;
                const auto& c = block[static_cast<size_t>(i)];
                if (x < p.width && y < p.height)
                    p.At(x, y) = FromBytes(c[0], c[1], c[2], c[3]);
            }
        }
    }
    return p;
}

} // namespace

std::optional<Picture> ReadPicture(std::string_view file) {
    return file.starts_with("DDS ") ? ReadDds(file) : ReadTga(file);
}

int PictureHeight(std::string_view file) {
    const bool dds       = file.starts_with("DDS ");
    const uint32_t width = dds ? Long(file, 16) : Word(file, 12), height = dds ? Long(file, 12) : Word(file, 14);
    return GoodSize(width, height) ? static_cast<int>(height) : 0;
}

std::string WriteTga(const Picture& p) {
    std::string out(18, '\0');
    const auto put = [&out](size_t at, int v) {
        out[at]     = static_cast<char>(v & 0xff);
        out[at + 1] = static_cast<char>(v >> 8 & 0xff);
    };
    out[2] = 2;
    put(12, p.width);
    put(14, p.height);
    out[16] = 32;
    out[17] = 0x28; // 8 bits of alpha, the first row at the top
    out.reserve(18 + p.pixels.size() * 4);
    const auto byte = [](float v) {
        return static_cast<char>(std::lround(std::clamp(v, 0.0F, 1.0F) * 255.0F));
    };
    for (const Pixel& c : p.pixels) {
        const float a = c[3];
        for (const size_t i : {2, 1, 0})
            out += byte(a > 0.0F ? c[i] / a : 0.0F);
        out += byte(a);
    }
    return out;
}

} // namespace eu4cp
