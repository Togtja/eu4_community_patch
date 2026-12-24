// Makes windows of the game's interface files (interface/*.gui) taller, whoever wrote them: a list in the window grows,
// what is below it moves down, and the background picture grows with it.
#pragma once

#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Picture.h"

namespace eu4cp {

// Rows of a background with a drawing on them, which are drawn out instead of repeated.
struct DrawnOut {
    std::string sprite;
    int top    = 0; // in a picture that is `height` high: a mod's may have the same drawing larger
    int bottom = 0;
    int height = 0;
};

// A window to make taller.
struct TallWindow {
    std::string name; // of a window that is not inside another
    // The list (or scrolling text) that gets the room.
    std::string list;
    // A second one further down that gets a quarter of it; empty for none.
    std::string second = {}; // NOLINT(readability-redundant-member-init): may be left out
    // The height that must stay free on the screen, for the bars at its top and bottom.
    int keepFree = 0;
    // positionTypes in the same file by which the game places something below the list.
    std::vector<std::string> below = {}; // NOLINT(readability-redundant-member-init): may be left out
    // How high the window looks, where its size in the file is not that.
    int height                     = 0;
    std::vector<DrawnOut> drawnOut = {}; // NOLINT(readability-redundant-member-init): may be left out
    // Sprites that the game itself puts in place of the first background.
    std::vector<std::string> swapped = {}; // NOLINT(readability-redundant-member-init)
    // An element in the same file with a line chart, which grows with the list.
    std::string chart = {}; // NOLINT(readability-redundant-member-init)
};

// Where a window or picture grows: `by` rows are added in the rows from `top` to `bottom`.
struct Growth {
    int top    = 0;
    int bottom = 0;
    int by     = 0;
    // What starts beside its end, left of `left` or right of `right`, belongs to a column of its own and stays.
    int left  = std::numeric_limits<int>::min();
    int right = std::numeric_limits<int>::max();
};

// A picture behind the window's lists, which has to grow too.
struct TallBackground {
    std::string sprite;
    int y = 0; // in the window, also if it is in a window inside that one
};

struct WindowPlan {
    std::vector<Growth> growths; // in the window's coordinates, from top to bottom
    std::vector<TallBackground> backgrounds;
};

// How much taller the window in this .gui file can be on a screen of that height (in the interface's own units). Nothing
// if the file does not have the window, or the window does not have the list or the room.
std::optional<WindowPlan> PlanTallWindow(std::string_view gui, const TallWindow& window, int screenHeight);

// The windows in this .gui file that can be made taller without knowing them: those with a list from top to bottom and a
// place of their own on the screen. `Fit` then says how much is free around one, from the heights of the plan's
// backgrounds (0 where unknown). False if the window would not look right: none of them is behind the whole list, or
// something beside the list hangs from the bottom edge.
std::vector<TallWindow> FindTallWindows(std::string_view gui);
bool Fit(std::string_view gui, TallWindow& window, const WindowPlan& plan, const std::vector<int>& heights, int screenHeight);
// The game centres the window on the screen.
bool InTheMiddle(std::string_view gui, std::string_view window);

// The file with the window grown by that plan, and with `sprites[i]` in place of the plan's background i (as it is where
// that is empty).
std::string
GrowWindow(std::string_view gui, const TallWindow& window, const WindowPlan& plan, const std::vector<std::string>& sprites);

// A row more in the game's accessibility settings (the window menu_settings_ACCESSIBILITY, which some files have twice):
// the third, made like the first, so that it fits what a mod has made of them. Its elements are <name>_label,
// next_<name> (the left arrow, as the game calls it), prev_<name>, and a <name>_value_<i> for each of the fonts.
struct AccessibilityRow {
    std::string name;
    std::string label;              // the localisation key of its text
    std::vector<std::string> fonts; // of the values
    // All six rows of the game are in use, so they move closer together; else only the first two are.
    bool makeRoom = false;
};
// The file with the row; empty if it has no such window, or one laid out differently.
std::string WithAccessibilityRow(std::string_view gui, const AccessibilityRow& row);
// The font of that window's values; empty if the file has no such window.
std::string AccessibilityFont(std::string_view gui);
// The path (without extension) of a font in a .gfx file, and its definition under another name and path; empty if there
// is none.
std::string FontPath(std::string_view gfx, std::string_view name);
std::string RenamedFont(std::string_view gfx, std::string_view name, std::string_view newName, std::string_view newPath);

// The definition of a sprite in a .gfx file, and the picture file it names.
struct Sprite {
    std::string definition; // "spriteType = { ... }"
    std::string file;
};
std::optional<Sprite> FindSprite(std::string_view gfx, std::string_view name);
// The .gfx file with another picture for that sprite.
std::string WithPicture(std::string_view gfx, std::string_view name, std::string_view newFile);
// The same sprite under another name with another picture.
std::string RenamedSprite(const Sprite& sprite, std::string_view newName, std::string_view newFile);

// The sprite of the element with that name in a .gui file, and the file with another one for it.
std::string SpriteOfElement(std::string_view gui, std::string_view element);
std::string WithSprite(std::string_view gui, std::string_view element, std::string_view sprite);
// The definition of a line chart in a .gfx file under another name and `by` higher; empty if there is none.
std::string TallerChart(std::string_view gfx, std::string_view name, std::string_view newName, int by);

// Adds `growth.by` rows to a picture by repeating the rows between `growth.top` and `growth.bottom` that repeat best.
// `error` is how visible the seams are: the mean difference between rows that meet, from 0 to 1, and more if stripes get
// out of step.
struct GrownPicture {
    Picture picture;
    float error = 0;
};
std::optional<GrownPicture> GrowPicture(const Picture& from, const Growth& growth);
// The same by drawing those rows out.
std::optional<GrownPicture> DrawOutPicture(const Picture& from, const Growth& growth);

} // namespace eu4cp
