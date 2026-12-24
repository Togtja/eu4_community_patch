#include "core/GuiLayout.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <span>
#include <tuple>
#include <utility>

namespace eu4cp {
namespace {

// ---- the files' format: key = value, key = { ... }, # comments ------------------------------------------------------

struct Node {
    std::string_view key;
    std::string_view value;     // without quotes; empty for a block
    std::string_view text;      // all of it, from the key to the end of the value
    std::vector<Node> children; // of a block
};

bool SameWord(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    // The keys up to the closing brace or the end of the file. The game is as forgiving with odd files.
    std::vector<Node> Block(int depth = 0) {
        std::vector<Node> nodes;
        while (true) {
            const std::string_view word = Next();
            if (word.empty() || word == "}")
                return nodes;
            if (word == "{" || word == "=")
                continue;
            Node node;
            node.key          = Unquoted(word);
            const size_t from = Offset(word);
            const size_t back = at_;
            if (Next() != "=") {
                at_ = back;
                continue;
            }
            const std::string_view value = Next();
            if (value == "{" && depth < kDeepest)
                node.children = Block(depth + 1);
            else
                node.value = Unquoted(value);
            node.text = text_.substr(from, at_ - from);
            nodes.push_back(std::move(node));
        }
    }

private:
    static constexpr int kDeepest = 32;

    static std::string_view Unquoted(std::string_view word) {
        if (word.starts_with('"'))
            word.remove_prefix(1);
        if (word.ends_with('"'))
            word.remove_suffix(1);
        return word;
    }
    size_t Offset(std::string_view part) const { return static_cast<size_t>(part.data() - text_.data()); }

    std::string_view Next() {
        while (at_ < text_.size()) {
            if (text_[at_] == '#')
                at_ = std::min(text_.find('\n', at_), text_.size());
            else if (std::isspace(static_cast<unsigned char>(text_[at_])) != 0)
                ++at_;
            else
                break;
        }
        if (at_ >= text_.size())
            return {};
        const size_t from = at_;
        if (text_[at_] == '"') {
            const size_t end = text_.find('"', at_ + 1);
            at_              = end == std::string_view::npos ? text_.size() : end + 1;
        }
        else if (Single(text_[at_])) {
            ++at_;
        }
        else {
            while (at_ < text_.size() && !Single(text_[at_]) && text_[at_] != '#' && text_[at_] != '"' &&
                   std::isspace(static_cast<unsigned char>(text_[at_])) == 0)
                ++at_;
        }
        return text_.substr(from, at_ - from);
    }
    static bool Single(char c) { return c == '{' || c == '}' || c == '='; }

    std::string_view text_;
    size_t at_ = 0;
};

const Node* Child(const Node& node, std::string_view key) {
    const auto found = std::ranges::find_if(node.children, [&](const Node& c) { return SameWord(c.key, key); });
    return found == node.children.end() ? nullptr : &*found;
}

std::string_view Text(const Node& node, std::string_view key) {
    const Node* child = Child(node, key);
    return child ? child->value : std::string_view{};
}

std::optional<int> Number(const Node* node) {
    int v = 0;
    if (!node || std::from_chars(node->value.data(), node->value.data() + node->value.size(), v).ec != std::errc{})
        return std::nullopt;
    return v;
}

// The y of a position = { x y } or size = { x y } (some write width and height).
const Node* Y(const Node& node, std::string_view key) {
    const Node* pair = Child(node, key);
    const Node* y    = pair ? Child(*pair, "y") : nullptr;
    return y || !pair ? y : Child(*pair, "height");
}

// ---- windows --------------------------------------------------------------------------------------------------------

const Node* X(const Node& node, std::string_view key) {
    const Node* pair = Child(node, key);
    const Node* x    = pair ? Child(*pair, "x") : nullptr;
    return x || !pair ? x : Child(*pair, "width");
}

// The value that holds an element's height; null if its picture decides it.
const Node* Height(const Node& element) {
    const Node* size = Y(element, "size");
    return size ? size : Child(element, "maxHeight");
}

// Its y counts from the top of the window. (From the bottom, it stays right by itself.)
bool FromTop(const Node& element) {
    const std::string_view orientation = Text(element, "Orientation");
    return orientation.empty() || SameWord(orientation, "UPPER_LEFT") || SameWord(orientation, "UPPER_RIGHT") ||
           SameWord(orientation, "CENTER_UP");
}

// Its y counts from the middle of the window.
bool FromMiddle(const Node& element) {
    const std::string_view orientation = Text(element, "Orientation");
    return SameWord(orientation, "CENTER") || SameWord(orientation, "CENTER_LEFT") || SameWord(orientation, "CENTER_RIGHT");
}

const Node* Named(const std::vector<Node>& nodes, std::string_view name) {
    const auto found = std::ranges::find_if(nodes, [&](const Node& n) { return Text(n, "name") == name; });
    return found == nodes.end() ? nullptr : &*found;
}

const Node* TopLevelWindow(const std::vector<Node>& file, std::string_view name) {
    for (const Node& types : file) {
        const Node* window = SameWord(types.key, "guiTypes") ? Named(types.children, name) : nullptr;
        if (window && SameWord(window->key, "windowType"))
            return window;
    }
    return nullptr;
}

std::string_view SpriteOf(const Node& element) {
    const std::string_view sprite = Text(element, "spriteType");
    return sprite.empty() ? Text(element, "quadTextureSprite") : sprite;
}

// Elements this close to a list's end belong below it (buttons and icons often overlap it a little).
constexpr int kOverlap = 8;
// Lists that end this close to each other are side by side.
constexpr int kBeside = 16;

int MovedBy(const std::vector<Growth>& growths, int x, int y) {
    int by = 0;
    for (const Growth& g : growths)
        by += y >= g.bottom + (x < g.left || x > g.right ? kOverlap : -kOverlap) ? g.by : 0;
    return by;
}

// Something from y to `end` that reaches past the end of a growing list grows with it.
int GrowsBy(const std::vector<Growth>& growths, int y, int end) {
    int by = 0;
    for (const Growth& g : growths)
        by += y < g.bottom - kOverlap && end >= g.bottom - kBeside ? g.by : 0;
    return by;
}

class Edits {
public:
    explicit Edits(std::string_view text) : text_(text) {}
    void Replace(std::string_view part, std::string with) {
        edits_.emplace_back(static_cast<size_t>(part.data() - text_.data()), part.size(), std::move(with));
    }
    void Add(const Node* number, int by) {
        if (const auto v = Number(number); v && by != 0)
            Replace(number->value, std::to_string(*v + by));
    }
    std::string Result() {
        std::ranges::sort(edits_, {}, &Edit::at);
        std::string out;
        size_t at = 0;
        for (const Edit& e : edits_) {
            out += text_.substr(at, e.at - at);
            out += e.with;
            at = e.at + e.size;
        }
        out += text_.substr(at);
        return out;
    }

private:
    struct Edit {
        size_t at   = 0;
        size_t size = 0;
        std::string with;
    };
    std::string_view text_;
    std::vector<Edit> edits_;
};

// The value that holds where a window is on the screen: one that slides in has its place beside the one it starts from.
const Node* Place(const Node& window) {
    const Node* shown = Y(window, "show_position");
    return shown ? shown : Y(window, "position");
}

// Its y counts from the bottom of the window.
bool FromBottom(const Node& element) {
    return Text(element, "Orientation").starts_with("LOWER") || SameWord(Text(element, "Orientation"), "CENTER_DOWN");
}

// Moves and grows what is in a window that itself grew by `grown`.
void GrowChildren(Edits& edits, const Node& window, const std::vector<Growth>& growths, int grown) {
    const int middle = Number(Y(window, "size")).value_or(0) / 2;
    for (const Node& element : window.children) {
        const Node* position = Y(element, "position");
        const auto offset    = Number(position);
        const bool centred = FromMiddle(element), low = FromBottom(element);
        if (!offset || (!centred && !low && !FromTop(element)))
            continue;
        const int x     = Number(X(element, "position")).value_or(0);
        const int y     = *offset + (centred ? middle : low ? Number(Y(window, "size")).value_or(0) : 0);
        const int moved = MovedBy(growths, x, y);
        // The middle went down by half of the growth already, and the bottom by all of it. What hangs from the bottom stays
        // there, also beside the list, unless the window kept its size.
        edits.Add(position, centred ? moved - grown / 2 : low && grown > 0 ? 0 : moved);
        const Node* height = Height(element);
        const auto h       = Number(height);
        const int taller   = h ? GrowsBy(growths, y, y + *h) : 0;
        edits.Add(height, taller);
        // A window laid over this one, whose size in the file often says little: what it has below the list moves too.
        if (moved == 0 && SameWord(element.key, "windowType")) {
            auto inside = growths;
            for (Growth& g : inside) {
                g.top -= y;
                g.bottom -= y;
                g.left  = g.left == std::numeric_limits<int>::min() ? g.left : g.left - x;
                g.right = g.right == std::numeric_limits<int>::max() ? g.right : g.right - x;
            }
            GrowChildren(edits, element, inside, taller);
        }
    }
}

// ---- pictures -------------------------------------------------------------------------------------------------------

constexpr int kSeamRows = 3; // compared on each side of a seam
constexpr int kEdge     = 6; // rows at a list's top and bottom that may hold its frame

// How different the rows around y1 and y2 are.
float Seam(const Picture& p, int y1, int y2) {
    const int step = std::max(1, p.width / 160);
    float sum      = 0;
    int count      = 0;
    for (int k = -kSeamRows; k < kSeamRows; ++k) {
        for (int x = 0; x < p.width; x += step) {
            const Pixel &a = p.At(x, y1 + k), &b = p.At(x, y2 + k);
            for (size_t c = 0; c < a.size(); ++c)
                sum += std::abs(a[c] - b[c]);
            count += static_cast<int>(a.size());
        }
    }
    return sum / static_cast<float>(count);
}

// After how many rows the rows from `top` to `bottom` repeat (the stripes behind a table); 0 if they have no pattern.
int Period(const Picture& p, int top, int bottom) {
    constexpr int kShortest = 4;
    const int step          = std::max(1, p.width / 160);
    std::vector<float> light; // of each row
    for (int y = top; y < bottom; ++y) {
        float sum = 0;
        for (int x = 0; x < p.width; x += step)
            for (size_t c = 0; c < 3; ++c)
                sum += p.At(x, y)[c];
        const int counted = 3 * ((p.width + step - 1) / step);
        light.push_back(sum / static_cast<float>(counted));
    }
    // How different the rows are that far apart.
    const auto apart = [&light](int by) {
        float sum = 0;
        for (size_t y = 0; y + static_cast<size_t>(by) < light.size(); ++y)
            sum += std::abs(light[y] - light[y + static_cast<size_t>(by)]);
        return sum / static_cast<float>(light.size() - static_cast<size_t>(by));
    };
    // A pattern: rows half a period apart differ, those a whole one apart hardly do.
    constexpr float kVisible = 0.01F;
    int period               = 0;
    float best               = 0.35F;
    for (int by = kShortest; by <= std::ssize(light) / 2; ++by) {
        const float half = apart(by / 2), whole = apart(by);
        if (half > kVisible && whole / half < best * 0.9F)
            best = whole / half, period = by;
    }
    return period;
}

bool IsList(const Node& element) {
    return SameWord(element.key, "listboxType") || SameWord(element.key, "smoothListboxType");
}

// A window with a place on the screen. (The game places the entries of lists and the parts of other windows itself; the
// file has them in the corner.)
bool HasPlace(const Node& window) {
    const int y = Number(Place(window)).value_or(0);
    return SameWord(Text(window, "Orientation"), "CENTER") ||
           (Text(window, "Orientation").starts_with("LOWER") ? y < 0 : FromTop(window) && y > 0);
}

// The pictures of a window that may be behind a list that starts at `top`, `down` below that of the window around it.
void FindBackgrounds(const Node& window, int down, int top, std::vector<TallBackground>& backgrounds) {
    const int middle = Number(Y(window, "size")).value_or(0) / 2;
    for (const Node& element : window.children) {
        const auto offset = Number(Y(element, "position"));
        if (!offset || (!FromTop(element) && !FromMiddle(element)))
            continue;
        const int y                   = down + *offset + (FromMiddle(element) ? middle : 0);
        const std::string_view sprite = SpriteOf(element);
        if (SameWord(element.key, "windowType"))
            FindBackgrounds(element, y, top, backgrounds);
        else if (!sprite.empty() && !Height(element) && y <= top)
            backgrounds.push_back({.sprite = std::string(sprite), .y = y});
    }
}

// Gives the plan's backgrounds in a window their new sprites; `down` as above.
void ReplaceBackgrounds(Edits& edits,
                        const Node& window,
                        int down,
                        const WindowPlan& plan,
                        const std::vector<std::string>& sprites) {
    const int middle = Number(Y(window, "size")).value_or(0) / 2;
    for (const Node& element : window.children) {
        const auto offset = Number(Y(element, "position"));
        if (!offset)
            continue;
        const int y                   = down + *offset + (FromMiddle(element) ? middle : 0);
        const std::string_view sprite = SpriteOf(element);
        if (SameWord(element.key, "windowType"))
            ReplaceBackgrounds(edits, element, y, plan, sprites);
        for (size_t i = 0; i < plan.backgrounds.size() && i < sprites.size(); ++i)
            if (!sprites[i].empty() && sprite == plan.backgrounds[i].sprite && y == plan.backgrounds[i].y) {
                edits.Replace(sprite, sprites[i]);
                break;
            }
    }
}

// ---- a row in the accessibility settings -------------------------------------------------------------------------------

constexpr std::array<std::string_view, 6> kAccessibilityLabels = {"visual_alerts_label",
                                                                  "large_fonts_label",
                                                                  "text_to_speech_label",
                                                                  "speech_to_text_label",
                                                                  "speech_to_text_shortcut_state_label",
                                                                  "speech_to_text_shortcut_label"};

constexpr std::string_view kAccessibility = "menu_settings_ACCESSIBILITY";

template<class Fn>
void ForEachAccessibility(const std::vector<Node>& nodes, const Fn& fn) {
    for (const Node& node : nodes) {
        if (SameWord(node.key, "windowType") && Text(node, "name") == kAccessibility)
            fn(node);
        else
            ForEachAccessibility(node.children, fn);
    }
}

struct NewValue {
    std::string_view key;
    std::string value;
};

// An element's text with other values, and its y moved.
std::string Copy(const Node& element, const std::vector<NewValue>& values, int moved) {
    const auto copy = Parser(element.text).Block();
    Edits edits(element.text);
    for (const NewValue& v : values)
        if (const Node* old = Child(copy.front(), v.key))
            edits.Replace(old->value, v.value);
    edits.Add(Y(copy.front(), "position"), moved);
    return "\n" + edits.Result() + "\n";
}

bool AddAccessibilityRow(Edits& edits, const Node& window, const AccessibilityRow& row) {
    std::array<int, kAccessibilityLabels.size()> at{};
    for (size_t i = 0; i < at.size(); ++i) {
        const Node* label = Named(window.children, kAccessibilityLabels[i]);
        const auto y      = label ? Number(Y(*label, "position")) : std::nullopt;
        if (!y || (i > 0 && *y <= at[i - 1]))
            return false;
        at[i] = *y;
    }
    const Node* label = Named(window.children, "visual_alerts_label");
    const Node* value = Named(window.children, "visual_alerts_value");
    const Node* left  = Named(window.children, "next_visual_alerts_value");
    const Node* right = Named(window.children, "prev_visual_alerts_value");
    if (!value || !left || !right)
        return false;

    int ours = at[2];
    if (row.makeRoom) {
        // Seven rows of equal height where the six were: the first one's middle comes a little higher.
        const float height = static_cast<float>(at[5] - at[0]) / 5;
        const float first  = static_cast<float>(at[0]) - height / 14;
        const float step   = (static_cast<float>(at[5]) + height / 14 - first) / 6;
        const auto place   = [&](size_t i) {
            return static_cast<int>(std::lround(first + step * static_cast<float>(i)));
        };
        ours = place(2);
        for (const Node& element : window.children) {
            const Node* y     = Y(element, "position");
            const auto number = Number(y);
            if (!number)
                continue;
            const int old      = *number;
            const auto nearest = std::ranges::min_element(at, {}, [&](int l) { return std::abs(l - old); });
            if (static_cast<float>(std::abs(*nearest - old)) > height / 2)
                continue; // the background
            const auto i = static_cast<size_t>(nearest - at.begin());
            edits.Add(y, place(i < 2 ? i : i + 1) - *nearest);
        }
    }
    const int down   = ours - at[0];
    std::string text = Copy(*label, {{"name", row.name + "_label"}, {"text", row.label}}, down);
    for (size_t i = 0; i < row.fonts.size(); ++i)
        text += Copy(*value, {{"name", row.name + "_value_" + std::to_string(i)}, {"font", row.fonts[i]}}, down);
    text += Copy(*left, {{"name", "next_" + row.name}}, down);
    text += Copy(*right, {{"name", "prev_" + row.name}}, down);
    edits.Replace(right->text.substr(right->text.size()), std::move(text));
    return true;
}

} // namespace

std::vector<TallWindow> FindTallWindows(std::string_view gui) {
    // Smaller ones are not worth it, or not what they look like in the file.
    constexpr int kLeastWindow = 300;
    constexpr int kLeastList   = 90;
    std::vector<TallWindow> windows;
    const auto file = Parser(gui).Block();
    for (const Node& types : file) {
        if (!SameWord(types.key, "guiTypes"))
            continue;
        for (const Node& window : types.children) {
            const int height = Number(Y(window, "size")).value_or(0);
            if (!SameWord(window.key, "windowType") || !HasPlace(window) || height < kLeastWindow)
                continue;
            // The list that ends lowest, and of several side by side the one that starts lowest: only the rows beside all
            // of them are the same all along.
            const Node* list = nullptr;
            int top = 0, bottom = 0;
            for (const Node& element : window.children) {
                const auto y = Number(Y(element, "position")), h = Number(Height(element));
                if (!IsList(element) || !FromTop(element) || !y || !h || *y < 0 || *y + *h > height || *h < kLeastList)
                    continue;
                const int end = *y + *h;
                if (!list || end > bottom + kBeside || (end >= bottom - kBeside && *y > top)) {
                    list   = &element;
                    top    = *y;
                    bottom = end;
                }
            }
            // Growing for a few narrow lists at the sides would only add an empty strip.
            int wide = 0;
            for (const Node& element : window.children) {
                const int end = Number(Y(element, "position")).value_or(0) + Number(Height(element)).value_or(0);
                if (list && IsList(element) && FromTop(element) && end >= bottom - kBeside && end <= bottom + kBeside)
                    wide += Number(X(element, "size")).value_or(0);
            }
            if (list && wide >= Number(X(window, "size")).value_or(0) / 3)
                windows.push_back({.name     = std::string(Text(window, "name")),
                                   .list     = std::string(Text(*list, "name")),
                                   .second   = {},
                                   .keepFree = 0,
                                   .below    = {},
                                   .height   = 0});
        }
    }
    return windows;
}

bool InTheMiddle(std::string_view gui, std::string_view window) {
    const auto file    = Parser(gui).Block();
    const Node* target = TopLevelWindow(file, window);
    return target && FromMiddle(*target);
}

bool Fit(std::string_view gui, TallWindow& window, const WindowPlan& plan, const std::vector<int>& heights, int screenHeight) {
    // What the game's bars at the top and bottom of the screen may take.
    constexpr int kBars = 90;
    const auto file     = Parser(gui).Block();
    const Node* target  = TopLevelWindow(file, window.name);
    const auto position = target ? Number(Place(*target)) : std::nullopt;
    const auto height   = target ? Number(Y(*target, "size")) : std::nullopt;
    if (!position || !height || plan.growths.empty())
        return false;
    const int end = plan.growths.back().bottom;
    // What hangs from the bottom edge moves down with it. If it starts beside the list, it would come loose from what is
    // around it.
    for (const Node& element : target->children) {
        const auto y = Number(Y(element, "position"));
        if (y && !FromTop(element) && !FromMiddle(element) && *height + *y < end - kOverlap)
            return false;
    }
    int top = std::numeric_limits<int>::max(), bottom = 0;
    for (size_t i = 0; i < heights.size(); ++i) {
        const int y = plan.backgrounds[i].y;
        if (heights[i] == 0 || y + heights[i] < end)
            continue;
        top    = std::min(top, y);
        bottom = std::max(bottom, y + heights[i]);
    }
    if (bottom == 0)
        return false;
    const std::string_view orientation = Text(*target, "Orientation");
    const bool centred = SameWord(orientation, "CENTER"), low = orientation.starts_with("LOWER");
    const int from  = *position + (centred ? screenHeight / 2 : low ? screenHeight : 0);
    const int above = from + top - kBars;
    const int under = screenHeight - (from + bottom) - kBars;
    // One in the middle grows by the same up and down. More than twice its height would be odd for a small one.
    const int room  = centred ? 2 * std::min(above, under) : low ? above : under;
    window.keepFree = screenHeight - *height - std::min(room, *height);
    return true;
}

std::optional<WindowPlan> PlanTallWindow(std::string_view gui, const TallWindow& window, int screenHeight) {
    const auto file    = Parser(gui).Block();
    const Node* target = TopLevelWindow(file, window.name);
    if (!target)
        return std::nullopt;
    const auto height = Number(Y(*target, "size"));
    if (!height)
        return std::nullopt;
    int room = screenHeight - window.keepFree - std::max(*height, window.height);

    WindowPlan plan;
    const auto grow = [&](std::string_view name, int by) {
        const Node* list = name.empty() ? nullptr : Named(target->children, name);
        if (!list || (!FromTop(*list) && !FromMiddle(*list)))
            return;
        const auto y = Number(Y(*list, "position")), h = Number(Height(*list));
        const int top = y.value_or(0) + (FromMiddle(*list) ? *height / 2 : 0);
        if (y && h && *h > 0)
            plan.growths.push_back({.top = top, .bottom = top + *h, .by = by});
    };
    const int second = window.second.empty() ? 0 : room / 4;
    room -= second;
    // Whole steps, so that a background can repeat a pattern of stripes (GrowPicture).
    constexpr int kStep  = 8;
    constexpr int kLeast = 48;
    if (room < kLeast)
        return std::nullopt;
    grow(window.list, room / kStep * kStep);
    if (plan.growths.empty())
        return std::nullopt;
    if (second >= kStep) {
        grow(window.second, second / kStep * kStep);
        if (const Node* text = plan.growths.size() > 1 ? Named(target->children, window.second) : nullptr) {
            Growth& g        = plan.growths.back();
            const Node* wide = X(*text, "size");
            g.left           = Number(X(*text, "position")).value_or(0);
            g.right          = g.left + Number(wide ? wide : Child(*text, "maxWidth")).value_or(0);
        }
    }
    std::ranges::sort(plan.growths, {}, &Growth::top);

    FindBackgrounds(*target, 0, plan.growths.front().top, plan.backgrounds);
    return plan;
}

std::string
GrowWindow(std::string_view gui, const TallWindow& window, const WindowPlan& plan, const std::vector<std::string>& sprites) {
    const auto file    = Parser(gui).Block();
    const Node* target = TopLevelWindow(file, window.name);
    if (!target)
        return std::string(gui);
    Edits edits(gui);
    int all = 0;
    for (const Growth& g : plan.growths)
        all += g.by;
    const std::string_view orientation = Text(*target, "Orientation");
    // A window whose size in the file says nothing keeps it, so that its middle and bottom stay where they are.
    const Node* list    = Named(target->children, window.list);
    const bool onMiddle = list && FromMiddle(*list);
    if (window.height == 0)
        edits.Add(Y(*target, "size"), all);
    if (orientation.starts_with("LOWER"))
        edits.Add(Place(*target), -all);
    else if (orientation.starts_with("CENTER") && !SameWord(orientation, "CENTER_UP"))
        edits.Add(Place(*target), SameWord(orientation, "CENTER_DOWN") ? -all : -all / 2);

    GrowChildren(edits, *target, plan.growths, window.height == 0 || onMiddle ? all : 0);
    ReplaceBackgrounds(edits, *target, 0, plan, sprites);
    for (const std::string& name : window.below)
        for (const Node& types : file)
            if (const Node* place = Named(types.children, name))
                edits.Add(Y(*place, "position"), all);
    return edits.Result();
}

std::optional<Sprite> FindSprite(std::string_view gfx, std::string_view name) {
    for (const Node& types : Parser(gfx).Block()) {
        const Node* sprite = SameWord(types.key, "spriteTypes") ? Named(types.children, name) : nullptr;
        if (sprite && !Text(*sprite, "texturefile").empty())
            return Sprite{.definition = std::string(sprite->text), .file = std::string(Text(*sprite, "texturefile"))};
    }
    return std::nullopt;
}

std::string WithPicture(std::string_view gfx, std::string_view name, std::string_view newFile) {
    const auto file = Parser(gfx).Block();
    Edits edits(gfx);
    for (const Node& types : file) {
        const Node* sprite = SameWord(types.key, "spriteTypes") ? Named(types.children, name) : nullptr;
        if (sprite && !Text(*sprite, "texturefile").empty()) {
            edits.Replace(Text(*sprite, "texturefile"), std::string(newFile));
            break;
        }
    }
    return edits.Result();
}

std::string RenamedSprite(const Sprite& sprite, std::string_view newName, std::string_view newFile) {
    const auto nodes = Parser(sprite.definition).Block();
    if (nodes.empty())
        return {};
    Edits edits(sprite.definition);
    edits.Replace(Text(nodes.front(), "name"), std::string(newName));
    edits.Replace(Text(nodes.front(), "texturefile"), std::string(newFile));
    return edits.Result();
}

std::string SpriteOfElement(std::string_view gui, std::string_view element) {
    for (const Node& types : Parser(gui).Block())
        if (const Node* node = SameWord(types.key, "guiTypes") ? Named(types.children, element) : nullptr)
            return std::string(SpriteOf(*node));
    return {};
}

std::string WithSprite(std::string_view gui, std::string_view element, std::string_view sprite) {
    const auto file = Parser(gui).Block();
    Edits edits(gui);
    for (const Node& types : file)
        if (const Node* node = SameWord(types.key, "guiTypes") ? Named(types.children, element) : nullptr) {
            edits.Replace(SpriteOf(*node), std::string(sprite));
            break;
        }
    return edits.Result();
}

std::string FontPath(std::string_view gfx, std::string_view name) {
    std::string path;
    for (const Node& types : Parser(gfx).Block())
        if (const Node* font = SameWord(types.key, "bitmapfonts") ? Named(types.children, name) : nullptr)
            path = Text(*font, "path");
    return path;
}

std::string RenamedFont(std::string_view gfx, std::string_view name, std::string_view newName, std::string_view newPath) {
    for (const Node& types : Parser(gfx).Block()) {
        const Node* font = SameWord(types.key, "bitmapfonts") ? Named(types.children, name) : nullptr;
        if (!font || Text(*font, "path").empty())
            continue;
        const auto copy = Parser(font->text).Block();
        Edits edits(font->text);
        edits.Replace(Text(copy.front(), "name"), std::string(newName));
        edits.Replace(Text(copy.front(), "path"), std::string(newPath));
        return edits.Result();
    }
    return {};
}

std::string AccessibilityFont(std::string_view gui) {
    if (!gui.contains(kAccessibility)) // most files
        return {};
    std::string font;
    ForEachAccessibility(Parser(gui).Block(), [&font](const Node& window) {
        if (const Node* value = Named(window.children, "visual_alerts_value"))
            font = Text(*value, "font");
    });
    return font;
}

std::string WithAccessibilityRow(std::string_view gui, const AccessibilityRow& row) {
    const auto file = Parser(gui).Block();
    Edits edits(gui);
    bool added = false;
    ForEachAccessibility(file, [&](const Node& window) { added = AddAccessibilityRow(edits, window, row) || added; });
    return added ? edits.Result() : std::string{};
}

std::string TallerChart(std::string_view gfx, std::string_view name, std::string_view newName, int by) {
    for (const Node& types : Parser(gfx).Block()) {
        const Node* chart = SameWord(types.key, "spriteTypes") ? Named(types.children, name) : nullptr;
        if (!chart || !SameWord(chart->key, "LineChartType") || !Number(Y(*chart, "size")))
            continue;
        const std::string definition(chart->text);
        const auto nodes = Parser(definition).Block();
        Edits edits(definition);
        edits.Replace(Text(nodes.front(), "name"), std::string(newName));
        edits.Add(Y(nodes.front(), "size"), by);
        return edits.Result();
    }
    return {};
}

std::optional<GrownPicture> DrawOutPicture(const Picture& from, const Growth& growth) {
    const int top = std::max(growth.top, 0), bottom = std::min(growth.bottom, from.height);
    if (growth.by <= 0 || bottom - top < 2)
        return std::nullopt;
    GrownPicture grown{.picture = Picture(from.width, from.height + growth.by), .error = 0};
    const float step = static_cast<float>(bottom - top - 1) / static_cast<float>(bottom - top + growth.by - 1);
    for (int y = 0; y < grown.picture.height; ++y) {
        const bool inside = y >= top && y < bottom + growth.by;
        const float at    = inside ? static_cast<float>(top) + (static_cast<float>(y - top) * step) :
                                     static_cast<float>(y < top ? y : y - growth.by);
        const int row     = std::min(static_cast<int>(at), from.height - 1);
        const int next    = std::min(row + 1, from.height - 1);
        const float part  = at - static_cast<float>(row);
        for (int x = 0; x < from.width; ++x)
            for (size_t c = 0; c < std::tuple_size_v<Pixel>; ++c)
                grown.picture.At(x, y)[c] = std::lerp(from.At(x, row)[c], from.At(x, next)[c], part);
    }
    return grown;
}

std::optional<GrownPicture> GrowPicture(const Picture& from, const Growth& growth) {
    const int top    = std::max(growth.top + kEdge, kSeamRows);
    const int bottom = std::min(growth.bottom - kEdge, from.height - kSeamRows);
    if (growth.by <= 0 || bottom <= top)
        return std::nullopt;
    // Stripes only stay in step with the list's rows if whole pairs of them are added.
    constexpr float kOutOfStep = 0.02F;
    const int period           = Period(from, top, bottom);
    const bool inStep          = period == 0 || growth.by % period == 0;
    // Rows start to start+tile are repeated `times` more, so that every seam is the same: tile's end meets its start.
    int start = 0, tile = 0;
    float best = std::numeric_limits<float>::max();
    for (int times = 1; times <= growth.by / 8; ++times) {
        const int size = growth.by / times;
        if (growth.by % times != 0 || size > bottom - top || (period > 0 && inStep && size % period != 0))
            continue;
        for (int y = top; y + size <= bottom; ++y) {
            // The more often a tile repeats, the easier it is to notice.
            const float error = Seam(from, y, y + size) * (1.0F + 0.1F * static_cast<float>(times));
            if (error < best)
                best = error, start = y, tile = size;
        }
    }
    if (tile == 0)
        return std::nullopt;
    GrownPicture grown{.picture = Picture(from.width, from.height + growth.by),
                       .error   = Seam(from, start, start + tile) + (inStep ? 0 : kOutOfStep)};
    for (int y = 0; y < grown.picture.height; ++y) {
        int source = y;
        if (y >= start + tile + growth.by)
            source = y - growth.by;
        else if (y >= start)
            source = start + (y - start) % tile;
        for (int x = 0; x < from.width; ++x)
            grown.picture.At(x, y) = from.At(x, source);
    }
    return grown;
}

} // namespace eu4cp
