#include "core/FontSheet.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>
#include <vector>

#include <stb_truetype.h>

#include "core/Picture.h"

namespace eu4cp {
namespace {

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

// A letter of the new font: its sizes there, and what draws it.
struct Cell {
    int id = 0, width = 0, height = 0, xOffset = 0, yOffset = 0, xAdvance = 0;
    const Letter* old = nullptr; // enlarged from the old one; else drawn from the outline
    int outline       = 0;
};

// Places the letters in rows, with one empty pixel between them; the picture's size, or nothing if it gets too large.
std::optional<std::pair<int, int>> Place(const std::vector<Cell>& cells, std::vector<std::pair<int, int>>& places) {
    for (int width = 256, height = 256; width <= kLargestSide; (width > height ? height : width) *= 2) {
        places.clear();
        int x = 1, y = 1, row = 0;
        for (const Cell& c : cells) {
            const int w = c.width + 1, h = c.height + 1;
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
        if (places.size() == cells.size())
            return std::pair{width, height};
    }
    return std::nullopt;
}

struct Kerning {
    int first = 0, second = 0, amount = 0;
};

struct Font {
    Picture picture;
    std::string face;
    bool bold      = false;
    int lineHeight = 0, base = 0;
    std::vector<Letter> letters;
    std::vector<Kerning> kernings;
    const Letter* Find(int id) const {
        const auto it = std::ranges::find(letters, id, &Letter::id);
        return it == letters.end() ? nullptr : &*it;
    }
};

std::expected<Font, std::string> ReadFont(std::string_view fnt, std::string_view picture) {
    auto from = ReadPicture(picture);
    if (!from)
        return std::unexpected("its picture is in a format the patch does not read");
    Font font;
    font.picture = std::move(*from);
    std::string bad;
    ForEachLine(fnt, [&](std::string_view line) {
        const auto value = [&](std::string_view key) {
            return Value(line, key).value_or(0);
        };
        if (line.starts_with("info ")) {
            font.bold = value("bold") != 0;
            if (const size_t at = line.find("face=\""); at != std::string_view::npos) {
                const std::string_view rest = line.substr(at + 6);
                font.face                   = rest.substr(0, rest.find('"'));
            }
        }
        else if (line.starts_with("common ")) {
            font.lineHeight = value("lineHeight");
            font.base       = value("base");
        }
        else if (line.starts_with("char ")) {
            const Letter l{value("id"),
                           value("x"),
                           value("y"),
                           value("width"),
                           value("height"),
                           value("xoffset"),
                           value("yoffset"),
                           value("xadvance")};
            if (l.x < 0 || l.y < 0 || l.width < 0 || l.height < 0 || l.x + l.width > font.picture.width ||
                l.y + l.height > font.picture.height)
                bad = std::format("its letter {} is outside the picture", l.id);
            font.letters.push_back(l);
        }
        else if (line.starts_with("kerning ")) {
            const auto first = Value(line, "first"), second = Value(line, "second"), amount = Value(line, "amount");
            if (first && second && amount)
                font.kernings.push_back({.first = *first, .second = *second, .amount = *amount});
        }
    });
    if (!bad.empty())
        return std::unexpected(bad);
    if (font.lineHeight <= 0 || font.letters.empty())
        return std::unexpected("its .fnt file has no letters");
    return font;
}

Cell Enlarged(const Letter& l, int times) {
    return {.id       = l.id,
            .width    = LargerWidth(l, times),
            .height   = LargerHeight(l, times),
            .xOffset  = (l.xOffset - kMargin) * times,
            .yOffset  = (l.yOffset - kMargin) * times,
            .xAdvance = l.xAdvance * times,
            .old      = &l};
}

// `draw` draws a cell that has no old letter. `kernings` in the new font's pixels.
template<class Draw>
std::expected<FontFiles, std::string>
WriteFont(const Font& font, int times, const std::vector<Cell>& cells, const std::vector<Kerning>& kernings, const Draw& draw) {
    std::vector<std::pair<int, int>> places;
    const auto size = Place(cells, places);
    if (!size)
        return std::unexpected("the larger letters do not fit in one picture");
    Picture to(size->first, size->second);
    std::string out = std::format("info face=\"enlarged\" size={}\n"
                                  "common lineHeight={} base={} scaleW={} scaleH={} pages=1\n",
                                  font.lineHeight * times,
                                  font.lineHeight * times,
                                  font.base,
                                  to.width,
                                  to.height);
    for (size_t i = 0; i < cells.size(); ++i) {
        const Cell& c     = cells[i];
        const auto [x, y] = places[i];
        if (c.old)
            DrawLarger(font.picture, *c.old, times, to, x, y);
        else
            draw(c, to, x, y);
        out += std::format("char id={} x={} y={} width={} height={} xoffset={} yoffset={} xadvance={} page=0\n",
                           c.id,
                           x,
                           y,
                           c.width,
                           c.height,
                           c.xOffset,
                           c.yOffset,
                           c.xAdvance);
    }
    for (const Kerning& k : kernings)
        out += std::format("kerning first={} second={} amount={}\n", k.first, k.second, k.amount);
    return FontFiles{out, WriteTga(to)};
}

// ---- letters from outlines -----------------------------------------------------------------------------------------

// clang-format off
constexpr unsigned char kNotoSerifMedium[] = {
#include "NotoSerifCondensed-Medium.inc"
};
constexpr unsigned char kNotoSerifBold[] = {
#include "NotoSerifCondensed-Bold.inc"
};
constexpr unsigned char kNotoSansMedium[] = {
#include "NotoSansCondensed-Medium.inc"
};
constexpr unsigned char kNotoSansBold[] = {
#include "NotoSansCondensed-Bold.inc"
};
constexpr unsigned char kFiraSansMedium[] = {
#include "FiraSansCondensed-Medium.inc"
};
constexpr unsigned char kFiraSansBold[] = {
#include "FiraSansCondensed-Bold.inc"
};
// clang-format on
constexpr Typeface kTypefaces[] = {
    {.key = "noto_serif", .name = "Noto Serif", .medium = kNotoSerifMedium, .bold = kNotoSerifBold},
    {.key = "noto_sans", .name = "Noto Sans", .medium = kNotoSansMedium, .bold = kNotoSansBold},
    {.key = "fira_sans", .name = "Fira Sans", .medium = kFiraSansMedium, .bold = kFiraSansBold},
};

// The typefaces of the game's own text.
constexpr std::string_view kReplaced[] = {"Garamond", "Arial", "Tahoma"};

// The game's text is Windows-1252; its characters from 0x80 to 0x9F (0: none).
constexpr std::array<uint16_t, 32> kWindows1252 = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
int Unicode(int id) {
    if (id < 0x20 || id > 0xFF)
        return 0;
    return id >= 0x80 && id < 0xA0 ? kWindows1252[size_t(id - 0x80)] : id;
}

// How letters look when shrunk to a few cells: what tells one from another whatever the typeface.
constexpr int kCells = 8;
using Shape          = std::array<float, size_t(kCells) * kCells>;

// `at(x, y)`, from 0 to 1, over a box; the average of each cell. The box is first cut to what is drawn.
template<class At>
std::optional<Shape> ShapeOf(int width, int height, const At& at) {
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (at(x, y) > 0.35F) {
                left   = std::min(left, x);
                right  = std::max(right, x);
                top    = std::min(top, y);
                bottom = std::max(bottom, y);
            }
    if (right < left)
        return std::nullopt;
    Shape shape{};
    constexpr int kSamples = 4;
    const float w = static_cast<float>(right - left + 1), h = static_cast<float>(bottom - top + 1);
    for (int y = 0; y < kCells * kSamples; ++y)
        for (int x = 0; x < kCells * kSamples; ++x) {
            const int sx = left + static_cast<int>((static_cast<float>(x) + 0.5F) * w / (kCells * kSamples));
            const int sy = top + static_cast<int>((static_cast<float>(y) + 0.5F) * h / (kCells * kSamples));
            shape[static_cast<size_t>(y / kSamples) * kCells + static_cast<size_t>(x / kSamples)] += at(sx, sy);
        }
    return shape;
}

// From -1 to 1.
float Likeness(const Shape& a, const Shape& b) {
    float meanA = 0, meanB = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        meanA += a[i] / float(a.size());
        meanB += b[i] / float(b.size());
    }
    float ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        ab += (a[i] - meanA) * (b[i] - meanB);
        aa += (a[i] - meanA) * (a[i] - meanA);
        bb += (b[i] - meanB) * (b[i] - meanB);
    }
    return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0.0F;
}

class Outlines {
public:
    explicit Outlines(const unsigned char* file) : m_ok(stbtt_InitFont(&m_font, file, 0) != 0) {}
    bool Ok() const { return m_ok; }
    int Find(int unicode) const { return unicode ? stbtt_FindGlyphIndex(&m_font, unicode) : 0; }
    // Per unit of the scale below.
    float Advance(int glyph) const {
        int advance = 0, bearing = 0;
        stbtt_GetGlyphHMetrics(&m_font, glyph, &advance, &bearing);
        return static_cast<float>(advance);
    }
    float Kern(int a, int b) const { return static_cast<float>(stbtt_GetGlyphKernAdvance(&m_font, a, b)); }
    struct Box {
        int left, top, right, bottom; // from the baseline, down
    };
    Box Bounds(int glyph, float scale) const {
        Box b{};
        stbtt_GetGlyphBitmapBox(&m_font, glyph, scale, scale, &b.left, &b.top, &b.right, &b.bottom);
        return b;
    }
    // The part of each pixel the letter covers.
    std::vector<unsigned char> Draw(int glyph, float scale, const Box& b) const {
        const int w = b.right - b.left, h = b.bottom - b.top;
        std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h));
        if (!pixels.empty())
            stbtt_MakeGlyphBitmap(&m_font, pixels.data(), w, h, w, scale, scale, glyph);
        return pixels;
    }

private:
    stbtt_fontinfo m_font{};
    bool m_ok = false;
};

// How the old letters look: their colour, and whether they have a dark shadow.
struct Look {
    std::array<float, 3> colour{};
    bool shadow = false;
};
Look LookOf(const Font& font) {
    float bright = 0, dark = 0;
    std::array<float, 3> sum{};
    float lightest   = 0;
    const auto solid = [&](const auto& fn) {
        for (const Letter& l : font.letters)
            for (int y = 0; y < l.height; ++y)
                for (int x = 0; x < l.width; ++x)
                    if (const Pixel& p = font.picture.At(l.x + x, l.y + y); p[3] > 0.25F)
                        fn(p, std::max({p[0], p[1], p[2]}) / p[3]);
    };
    solid([&](const Pixel&, float light) { lightest = std::max(lightest, light); });
    solid([&](const Pixel& p, float light) {
        if (light < lightest * 0.4F) {
            dark += 1;
            return;
        }
        if (p[3] < 0.9F)
            return;
        bright += 1;
        for (size_t k = 0; k < 3; ++k)
            sum[k] += p[k] / p[3];
    });
    Look look;
    look.shadow = lightest > 0.5F && dark > 0.1F * (bright + dark);
    for (size_t k = 0; k < 3; ++k)
        look.colour[k] = bright > 0 ? std::clamp(sum[k] / bright, 0.0F, 1.0F) : 1.0F;
    return look;
}

// How much of an old pixel is letter and not shadow.
float LetterPart(const Pixel& p, const Look& look) {
    if (!look.shadow)
        return p[3];
    const float lightest = std::max({look.colour[0], look.colour[1], look.colour[2], 0.01F});
    return std::clamp(std::max({p[0], p[1], p[2]}) / lightest, 0.0F, 1.0F);
}

constexpr float kShadowReach = 2.5F; // of the old pixels, around a letter
constexpr float kShadow      = 0.8F; // how dark

void DrawOutline(const Outlines& outlines,
                 const Cell& cell,
                 float scale,
                 const Look& look,
                 int times,
                 int margin,
                 Picture& to,
                 int toX,
                 int toY) {
    const auto box     = outlines.Bounds(cell.outline, scale);
    const auto covered = outlines.Draw(cell.outline, scale, box);
    const int w = box.right - box.left, h = box.bottom - box.top;
    const auto at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= w || y >= h ? 0.0F : float(covered[size_t(y) * size_t(w) + size_t(x)]) / 255.0F;
    };
    for (int y = 0; y < cell.height; ++y)
        for (int x = 0; x < cell.width; ++x) {
            const float letter = at(x - margin, y - margin);
            float shadow       = 0;
            if (look.shadow) { // the letter one old pixel down and to the right, softened by as much
                for (int j = -times; j <= times; ++j)
                    for (int i = -times; i <= times; ++i)
                        shadow += at(x - margin - times + i, y - margin - times + j);
                shadow *= kShadow * 1.6F / static_cast<float>((2 * times + 1) * (2 * times + 1));
                shadow = std::min(shadow, kShadow);
            }
            Pixel& out = to.At(toX + x, toY + y);
            for (size_t k = 0; k < 3; ++k)
                out[k] = look.colour[k] * letter;
            out[3] = letter + shadow * (1.0F - letter);
        }
}

} // namespace

std::span<const Typeface> Typefaces() {
    return kTypefaces;
}

int FontLineHeight(std::string_view fnt) {
    int height = 0;
    ForEachLine(fnt, [&](std::string_view line) {
        if (line.starts_with("common "))
            height = Value(line, "lineHeight").value_or(0);
    });
    return height;
}

std::expected<FontFiles, std::string> EnlargeFont(std::string_view fnt, std::string_view picture, int times) {
    const auto font = ReadFont(fnt, picture);
    if (!font)
        return std::unexpected(font.error());
    std::vector<Cell> cells;
    for (const Letter& l : font->letters)
        cells.push_back(Enlarged(l, times));
    std::vector<Kerning> kernings = font->kernings;
    for (Kerning& k : kernings)
        k.amount *= times;
    return WriteFont(*font, times, cells, kernings, [](const Cell&, Picture&, int, int) {});
}

std::expected<FontFiles, std::string>
RedrawFont(std::string_view fnt, std::string_view picture, int times, const Typeface& typeface) {
    const auto font = ReadFont(fnt, picture);
    if (!font)
        return std::unexpected(font.error());
    if (std::ranges::none_of(kReplaced, [&](std::string_view face) { return font->face.contains(face); }))
        return std::unexpected(std::format("its typeface is {}", font->face));
    const Outlines outlines((font->bold ? typeface.bold : typeface.medium).data());
    if (!outlines.Ok())
        return std::unexpected("the patch's own font cannot be read");
    const Look look = LookOf(*font);

    // As wide as the old one, over the letters by how often text has them.
    constexpr std::string_view kText =
        "Our rulers gain yearly prestige while at peace and the local autonomy of our provinces falls 1234567890";
    float oldWidth = 0, newWidth = 0;
    for (const char c : kText) {
        const Letter* l = font->Find(c);
        if (!l)
            return std::unexpected("it has not all the letters of English");
        oldWidth += static_cast<float>(l->xAdvance);
        newWidth += outlines.Advance(outlines.Find(c));
    }
    const float scale = oldWidth / newWidth * static_cast<float>(times);

    // The baseline: where these end in the old picture.
    int baseline = 0;
    for (const char c : std::string_view("HEITx")) {
        const Letter* l = font->Find(c);
        for (int y = 0; l && y < l->height; ++y)
            for (int x = 0; x < l->width; ++x)
                if (LetterPart(font->picture.At(l->x + x, l->y + y), look) > 0.5F)
                    baseline = std::max(baseline, l->yOffset + y + 1);
    }

    const int margin = look.shadow ? static_cast<int>(std::ceil(kShadowReach * static_cast<float>(times))) : 1;
    std::vector<Cell> cells;
    int accented = 0, others = 0;
    for (const Letter& l : font->letters) {
        const int glyph = outlines.Find(Unicode(l.id));
        if (glyph == 0) {
            cells.push_back(Enlarged(l, times));
            continue;
        }
        const auto box      = outlines.Bounds(glyph, scale);
        const bool empty    = box.right <= box.left || box.bottom <= box.top;
        constexpr float kEm = 0.05F; // enough pixels to compare
        if (!empty && l.width > 0 && l.id > 0x7E) {
            const auto large = outlines.Bounds(glyph, kEm);
            const auto drawn = outlines.Draw(glyph, kEm, large);
            const int w      = large.right - large.left;
            const auto ours  = ShapeOf(w, large.bottom - large.top, [&](int x, int y) {
                return float(drawn[size_t(y) * size_t(w) + size_t(x)]) / 255.0F;
            });
            const auto theirs =
                ShapeOf(l.width, l.height, [&](int x, int y) { return LetterPart(font->picture.At(l.x + x, l.y + y), look); });
            const bool same = ours && theirs && Likeness(*ours, *theirs) > 0.3F;
            if (l.id >= 0xC0)
                ++(same ? accented : others);
            if (!same) {
                cells.push_back(Enlarged(l, times));
                continue;
            }
        }
        cells.push_back({.id       = l.id,
                         .width    = empty ? 0 : box.right - box.left + 2 * margin,
                         .height   = empty ? 0 : box.bottom - box.top + 2 * margin,
                         .xOffset  = empty ? 0 : box.left - margin,
                         .yOffset  = empty ? 0 : baseline * times + box.top - margin,
                         .xAdvance = static_cast<int>(std::lround(outlines.Advance(glyph) * scale)),
                         .outline  = glyph});
    }
    if (others > accented)
        return std::unexpected("it has another alphabet");

    std::vector<Kerning> kernings;
    for (const Cell& a : cells)
        for (const Cell& b : cells)
            if (!a.old && !b.old)
                if (const long amount = std::lround(outlines.Kern(a.outline, b.outline) * scale); amount != 0)
                    kernings.push_back({.first = a.id, .second = b.id, .amount = static_cast<int>(amount)});
    return WriteFont(*font, times, cells, kernings, [&](const Cell& c, Picture& to, int x, int y) {
        DrawOutline(outlines, c, scale, look, times, margin, to, x, y);
    });
}

} // namespace eu4cp
