#include "core/FontSheet.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <vector>

namespace eu4cp {
namespace {

// ---- pictures ----------------------------------------------------------------------------------------------------

// Red, green, blue, alpha from 0 to 1, the colours multiplied by alpha (so that transparent pixels, whatever their
// colour, do not bleed into the letters).
using Pixel = std::array<float, 4>;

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

constexpr int kLargestSide = 4096;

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
    return w > 0 && h > 0 && w <= kLargestSide && h <= kLargestSide;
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

// 32-bit DDS, or DXT1, DXT3 or DXT5; the largest picture only.
std::optional<Picture> ReadDds(std::string_view file) {
    constexpr size_t kHeader = 128;
    const uint32_t w = Long(file, 16), h = Long(file, 12);
    if (file.size() < kHeader || !GoodSize(w, h))
        return std::nullopt;
    Picture p(static_cast<int>(w), static_cast<int>(h));
    if ((Long(file, 80) & 4) == 0) {
        // Blue, green, red, alpha, as the game's fonts are.
        if (Long(file, 88) != 32 || Long(file, 92) != 0xff0000 || file.size() < kHeader + p.pixels.size() * 4)
            return std::nullopt;
        for (size_t i = 0; i < p.pixels.size(); ++i) {
            const size_t at = kHeader + i * 4;
            p.pixels[i]     = FromBytes(Byte(file, at + 2), Byte(file, at + 1), Byte(file, at), Byte(file, at + 3));
        }
        return p;
    }
    const std::string_view kind = file.substr(84, 4);
    if (kind != "DXT1" && kind != "DXT3" && kind != "DXT5")
        return std::nullopt;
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

// ---- letters -----------------------------------------------------------------------------------------------------

struct Letter {
    int id = 0, x = 0, y = 0, width = 0, height = 0, xOffset = 0, yOffset = 0, xAdvance = 0;
};

// Catmull-Rom: goes through the source's pixels.
float Weight(float x) {
    x = std::abs(x);
    if (x < 1.0F)
        return (1.5F * x - 2.5F) * x * x + 1.0F;
    if (x < 2.0F)
        return ((-0.5F * x + 2.5F) * x - 4.0F) * x + 2.0F;
    return 0.0F;
}

// How steep an edge becomes: 1 leaves it as wide as a pixel of the source.
constexpr float kSteepness = 1.6F;

// The empty pixels of the source kept around a letter, for the part of its edge that lies outside its own pixels.
constexpr int kMargin = 1;

int LargerWidth(const Letter& l, int times) {
    return l.width > 0 && l.height > 0 ? (l.width + 2 * kMargin) * times : 0;
}
int LargerHeight(const Letter& l, int times) {
    return l.width > 0 && l.height > 0 ? (l.height + 2 * kMargin) * times : 0;
}

// Draws a letter `times` as large at (toX, toY). A letter's anti-aliased edge says where its outline crosses each
// pixel, so the smoothly enlarged picture is made steeper around the middle between the darkest and the lightest
// pixel nearby. Taking them from the neighbourhood, and not 0 and 1, keeps thin strokes, which are never solid.
void DrawLarger(const Picture& from, const Letter& l, int times, Picture& to, int toX, int toY) {
    const auto source = [&](int x, int y) {
        return x < 0 || y < 0 || x >= l.width || y >= l.height ? Pixel{} : from.At(l.x + x, l.y + y);
    };
    const auto scale = static_cast<float>(times);
    for (int y = 0; y < LargerHeight(l, times); ++y) {
        for (int x = 0; x < LargerWidth(l, times); ++x) {
            const float sx = (static_cast<float>(x) + 0.5F) / scale - 0.5F - kMargin;
            const float sy = (static_cast<float>(y) + 0.5F) / scale - 0.5F - kMargin;
            const int ix = static_cast<int>(std::floor(sx)), iy = static_cast<int>(std::floor(sy));
            Pixel sum{};
            float low = 1.0F, high = 0.0F;
            for (int j = iy - 1; j <= iy + 2; ++j) {
                for (int i = ix - 1; i <= ix + 2; ++i) {
                    const float dx = sx - static_cast<float>(i), dy = sy - static_cast<float>(j);
                    const Pixel c      = source(i, j);
                    const float weight = Weight(dx) * Weight(dy);
                    for (size_t k = 0; k < 4; ++k)
                        sum[k] += weight * c[k];
                    if (dx * dx + dy * dy < 2.3F) {
                        low  = std::min(low, c[3]);
                        high = std::max(high, c[3]);
                    }
                }
            }
            const float alpha = std::clamp(sum[3], 0.0F, 1.0F);
            float sharp       = std::clamp(alpha, low, high);
            if (high - low > 0.001F) {
                const float t = std::clamp(((alpha - low) / (high - low) - 0.5F) * kSteepness + 0.5F, 0.0F, 1.0F);
                sharp         = low + (high - low) * t * t * (3.0F - 2.0F * t);
            }
            Pixel& out = to.At(toX + x, toY + y);
            for (size_t k = 0; k < 3; ++k)
                out[k] = alpha > 0.0F ? std::clamp(sum[k] / alpha, 0.0F, 1.0F) * sharp : 0.0F;
            out[3] = sharp;
        }
    }
}

// ---- the .fnt file -----------------------------------------------------------------------------------------------

// The number after `key=` in a line; nothing if it has none.
std::optional<int> Value(std::string_view line, std::string_view key) {
    for (size_t at = line.find(key); at != std::string_view::npos; at = line.find(key, at + 1)) {
        if (at == 0 || line[at - 1] != ' ' || line.substr(at + key.size(), 1) != "=")
            continue;
        const char* begin = line.data() + at + key.size() + 1;
        int value         = 0;
        if (std::from_chars(begin, line.data() + line.size(), value).ec == std::errc())
            return value;
        return std::nullopt;
    }
    return std::nullopt;
}

template<class Fn>
void ForEachLine(std::string_view text, const Fn& fn) {
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        fn(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
}

// Places the letters in rows, with one empty pixel between them; the picture's size, or nothing if it gets too large.
std::optional<std::pair<int, int>>
Place(const std::vector<Letter>& letters, int times, std::vector<std::pair<int, int>>& places) {
    for (int width = 256, height = 256; width <= kLargestSide; (width > height ? height : width) *= 2) {
        places.clear();
        int x = 1, y = 1, row = 0;
        for (const Letter& l : letters) {
            const int w = LargerWidth(l, times) + 1, h = LargerHeight(l, times) + 1;
            if (x + w > width) {
                x = 1;
                y += row;
                row = 0;
            }
            if (x + w > width || y + h > height)
                break;
            places.emplace_back(x, y);
            x += w;
            row = std::max(row, h);
        }
        if (places.size() == letters.size())
            return std::pair{width, height};
    }
    return std::nullopt;
}

} // namespace

int FontLineHeight(std::string_view fnt) {
    int height = 0;
    ForEachLine(fnt, [&](std::string_view line) {
        if (line.starts_with("common "))
            height = Value(line, "lineHeight").value_or(0);
    });
    return height;
}

std::expected<FontFiles, std::string> EnlargeFont(std::string_view fnt, std::string_view picture, int times) {
    const auto from = picture.starts_with("DDS ") ? ReadDds(picture) : ReadTga(picture);
    if (!from)
        return std::unexpected("its picture is in a format the patch does not read");
    int lineHeight = 0, base = 0;
    std::vector<Letter> letters;
    std::string kernings;
    std::string bad;
    ForEachLine(fnt, [&](std::string_view line) {
        if (line.starts_with("common ")) {
            lineHeight = Value(line, "lineHeight").value_or(0);
            base       = Value(line, "base").value_or(0);
        }
        else if (line.starts_with("char ")) {
            const auto value = [&](std::string_view key) {
                return Value(line, key).value_or(0);
            };
            const Letter l{value("id"),
                           value("x"),
                           value("y"),
                           value("width"),
                           value("height"),
                           value("xoffset"),
                           value("yoffset"),
                           value("xadvance")};
            if (l.x < 0 || l.y < 0 || l.width < 0 || l.height < 0 || l.x + l.width > from->width || l.y + l.height > from->height)
                bad = std::format("its letter {} is outside the picture", l.id);
            letters.push_back(l);
        }
        else if (line.starts_with("kerning ")) {
            const auto first = Value(line, "first"), second = Value(line, "second"), amount = Value(line, "amount");
            if (first && second && amount)
                kernings += std::format("kerning first={} second={} amount={}\n", *first, *second, *amount * times);
        }
    });
    if (!bad.empty())
        return std::unexpected(bad);
    if (lineHeight <= 0 || letters.empty())
        return std::unexpected("its .fnt file has no letters");

    std::vector<std::pair<int, int>> places;
    const auto size = Place(letters, times, places);
    if (!size)
        return std::unexpected("the larger letters do not fit in one picture");
    Picture to(size->first, size->second);
    std::string out = std::format("info face=\"enlarged\" size={}\n"
                                  "common lineHeight={} base={} scaleW={} scaleH={} pages=1\n",
                                  lineHeight * times,
                                  lineHeight * times,
                                  base,
                                  to.width,
                                  to.height);
    for (size_t i = 0; i < letters.size(); ++i) {
        const Letter& l   = letters[i];
        const auto [x, y] = places[i];
        DrawLarger(*from, l, times, to, x, y);
        out += std::format("char id={} x={} y={} width={} height={} xoffset={} yoffset={} xadvance={} page=0\n",
                           l.id,
                           x,
                           y,
                           LargerWidth(l, times),
                           LargerHeight(l, times),
                           (l.xOffset - kMargin) * times,
                           (l.yOffset - kMargin) * times,
                           l.xAdvance * times);
    }
    return FontFiles{out + kernings, WriteTga(to)};
}

} // namespace eu4cp
