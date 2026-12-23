// tall_windows: windows with lists use the height of the screen.
//
// The game's windows were drawn for screens of 768 rows, and stay that size on any larger one: the peace window lists
// five provinces at a time. This patch makes them as tall as the screen allows: those in KnownWindows by what it says, and
// any other with a list on an even background (FindTallWindows). The game reads its
// windows from interface/*.gui and their pictures' names from interface/*.gfx, and none of that counts for the checksum.
// So once the game has mounted its DLCs and mods (MountGameVFS), and before it reads any of those files, the patch reads
// them as the game would, grows the windows (core/GuiLayout.h), and mounts a folder with the result in front.
//
// That works on the text of whichever file has the window, so a mod's own version of a window grows as well. A window
// without the list looked for, or with a background the patch cannot read, stays as it is.
//
// The result is kept in <data folder>/tall_windows/<fingerprint of all that went into it>, for the next start.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "core/GuiLayout.h"
#include "core/Log.h"
#include "core/Picture.h"
#include "core/Sha256.h"
#include "patches/Patches.h"

namespace eu4cp::tall_windows {
namespace {

// Left as they are: the game sizes events itself, and the others hold a few entries that fit already.
constexpr std::array<std::string_view, 10> kLeave = {"EventWindow",
                                                     "chat_window",
                                                     "flagship_designer",
                                                     "great_powers",
                                                     "great_powers_old",
                                                     "modifier_window",
                                                     "blessings_window",
                                                     "default_faction_view",
                                                     "merchant_republic_faction_view",
                                                     "revolutionary_republic_faction_view"};

// Windows whose best list, look or free room FindTallWindows cannot know.
const std::vector<TallWindow>& KnownWindows() {
    static const std::vector<TallWindow> windows = {
        {.name = "peace_view", .list = "peace_list", .second = "desc", .keepFree = 150, .below = {}, .height = 0},
        {.name     = "waroverview",
         .list     = "us",
         .second   = {},
         .keepFree = 210,
         .below    = {"waroverview_icon_offset", "waroverview_value_offset"},
         .height   = 0},
        {.name = "menu_load", .list = "games", .second = {}, .keepFree = 300, .below = {}, .height = 0},
        {.name = "menu_save", .list = "games", .second = {}, .keepFree = 300, .below = {}, .height = 0},
        {.name     = "estate_privileges_window",
         .list     = "privileges_listbox",
         .second   = {},
         .keepFree = 200,
         .below    = {},
         .height   = 0},
        {.name = "reorg_window", .list = "left_list", .second = {}, .keepFree = 210, .below = {}, .height = 620},
        // Its size in the file is not its own.
        {.name = "country_history_window", .list = "kings", .second = {}, .keepFree = 200, .below = {}, .height = 670},
        {.name     = "single_unitpanel",
         .list     = "subunitlist",
         .second   = {},
         .keepFree = 420,
         .below    = {},
         .height   = 430,
         .swapped  = {"GFX_regiment_bg", // fleets; armies by professionalism
                      "GFX_unitpanel_mercenary_bg",
                      "GFX_ap1_regiment_bg",
                      "GFX_ap2_regiment_bg",
                      "GFX_ap3_regiment_bg",
                      "GFX_ap4_regiment_bg",
                      "GFX_ap5_regiment_bg",
                      "GFX_ap6_regiment_bg"}},
        {.name = "TradeNodeInterface", .list = "power_list", .second = {}, .keepFree = 300, .below = {}, .height = 0},
        {.name = "TradeCompanyNodeInterface", .list = "power_list", .second = {}, .keepFree = 300, .below = {}, .height = 0},
        // One page for all: tables, a chart, pies.
        {.name     = "ledger",
         .list     = "default_listbox",
         .second   = {},
         .keepFree = 72, // around its 768 rows in the file; it looks 640 high
         .below    = {},
         .height   = 0,
         .drawnOut = {{.sprite = "GFX_ledger_linegraph_bg", .top = 58, .bottom = 546, .height = 640},
                      {.sprite = "GFX_ledger_piechart_BG", .top = 58, .bottom = 546, .height = 640},
                      {.sprite = "GFX_ledger_great_projects_bg", .top = 134, .bottom = 578, .height = 640}},
         .chart    = "ledger_linechart"},
    };
    return windows;
}

// Part of the fingerprint: raise it when the same files would give another result.
constexpr int kVersion = 2;
// Seams more visible than this (GrownPicture::error) look worse than a small window; less visible than that, no other
// height needs a try.
constexpr float kWorstSeam      = 0.08F;
constexpr float kGoodSeam       = 0.015F;
constexpr int64_t kLargestInput = int64_t{64} << 20;
constexpr const char* kPictures = "gfx/interface/eu4cp_tall";
// Screens of this height or less keep the game's windows.
constexpr int kNormalHeight = 1080;

struct {
    ptrdiff_t resolution, guiScale;
} f;

using InitPostReadFn          = void (*)(void* settings);
using MountGameVfsFn          = void (*)(void* dlcManager, const void* path, bool);
using MountFn                 = int (*)(const char* dir, const char* mountPoint, int append);
using OpenReadFn              = void* (*)(const char* path);
using ReadBytesFn             = int64_t (*)(void* file, void* to, uint64_t size);
using CloseFn                 = int (*)(void* file);
using EnumerateFn             = char** (*)(const char* dir);
using FreeListFn              = void (*)(void* list);
InitPostReadFn g_initPostRead = nullptr;
MountGameVfsFn g_mountGameVfs = nullptr;
MountFn g_mount               = nullptr;
OpenReadFn g_open             = nullptr;
ReadBytesFn g_read            = nullptr;
CloseFn g_close               = nullptr;
EnumerateFn g_enumerate       = nullptr;
FreeListFn g_freeList         = nullptr;

// A std::string: Install runs before globals that need a constructor are made.
constinit std::string g_folder;
const char* g_settings = nullptr; // the game's CGraphicsSettings
int g_screenHeight     = 0;       // in the interface's units
int g_grown            = 0;

// A file as the game sees it (a mod's in place of the game's); empty if there is none.
std::string ReadGameFile(const std::string& path) {
    void* file = g_open(path.c_str());
    if (!file)
        return {};
    std::string text;
    std::array<char, 16384> block{};
    for (int64_t n = g_read(file, block.data(), block.size()); n > 0 && std::ssize(text) < kLargestInput;
         n         = g_read(file, block.data(), block.size()))
        text.append(block.data(), static_cast<size_t>(n));
    g_close(file);
    return text;
}

struct GameFile {
    std::string path;
    std::string text;
};

// The interface's files of one kind, in the order the game reads them (by name).
std::vector<GameFile> InterfaceFiles(std::string_view extension) {
    std::vector<GameFile> files;
    char** names = g_enumerate("interface");
    for (char** name = names; name && *name; ++name)
        if (std::string_view(*name).ends_with(extension))
            files.push_back({.path = std::string("interface/") + *name, .text = {}});
    if (names)
        g_freeList(static_cast<void*>(names));
    std::ranges::sort(files, {}, &GameFile::path);
    for (GameFile& file : files)
        file.text = ReadGameFile(file.path);
    return files;
}

// The file with a sprite's picture. The game takes a .dds if there is one, whatever the name asked for, and allows // in
// paths.
std::string ReadPictureFile(std::string path) {
    for (size_t at = path.find("//"); at != std::string::npos; at = path.find("//", at))
        path.erase(at, 1);
    std::ranges::replace(path, '\\', '/');
    std::string file = ReadGameFile(path.substr(0, path.rfind('.')) + ".dds");
    return file.empty() ? ReadGameFile(path) : file;
}

bool Write(const std::filesystem::path& file, std::string_view text) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    return out && (out << text) && out.flush();
}

struct Interface {
    std::vector<GameFile> gui, gfx;
};

struct Background {
    Sprite sprite;
    std::string picture; // the file; empty if the sprite was not found
    size_t gfx = 0;      // the .gfx file that has it
};

Background FindBackground(const std::string& name, const std::vector<GameFile>& gfx) {
    for (size_t i = 0; i < gfx.size(); ++i)
        if (const auto sprite = gfx[i].text.contains(name) ? FindSprite(gfx[i].text, name) : std::nullopt)
            return {.sprite = *sprite, .picture = ReadPictureFile(sprite->file), .gfx = i};
    return {};
}

// A window to grow, with all that is needed for it.
struct Job {
    TallWindow window;
    size_t file = 0;   // among the .gui files
    std::string chart; // the .gfx file with the window's chart
    WindowPlan plan;
    std::vector<Background> backgrounds; // as in the plan
    std::vector<Background> swapped;     // as in the window
};

// The .gfx file with a window's chart; empty if it has none.
std::string ChartFile(std::string_view gui, const TallWindow& window, const std::vector<GameFile>& gfx) {
    const std::string sprite = window.chart.empty() ? std::string{} : SpriteOfElement(gui, window.chart);
    const auto file          = std::ranges::find_if(gfx, [&](const GameFile& f) { return f.text.contains(sprite); });
    return sprite.empty() || file == gfx.end() ? std::string{} : file->text;
}

// A window with what it needs to grow, if it has the room. If no one described it, it also has to look right.
std::optional<Job>
FitWindow(const TallWindow& window, bool known, size_t file, std::string_view gui, const std::vector<GameFile>& gfx) {
    Job job{.window = window, .file = file, .chart = ChartFile(gui, window, gfx), .plan = {}, .backgrounds = {}, .swapped = {}};
    // Any plan has all of the backgrounds.
    job.window.keepFree = -g_screenHeight;
    if (auto plan = PlanTallWindow(gui, job.window, g_screenHeight))
        job.plan = std::move(*plan);
    else
        return std::nullopt;
    for (const TallBackground& background : job.plan.backgrounds)
        job.backgrounds.push_back(FindBackground(background.sprite, gfx));
    for (const std::string& sprite : window.swapped)
        job.swapped.push_back(FindBackground(sprite, gfx));
    std::vector<int> heights;
    heights.reserve(job.backgrounds.size());
    for (const auto& background : job.backgrounds)
        heights.push_back(PictureHeight(background.picture));
    const bool fits = window.height == 0 && Fit(gui, job.window, job.plan, heights, g_screenHeight);
    if (!fits && !known)
        return std::nullopt;
    // A mod may have it at an edge of the screen, with less room.
    if (known)
        job.window.keepFree =
            fits && !InTheMiddle(gui, window.name) ? std::max(job.window.keepFree, window.keepFree) : window.keepFree;
    if (auto plan = PlanTallWindow(gui, job.window, g_screenHeight))
        job.plan = std::move(*plan);
    else
        return std::nullopt;
    return job;
}

std::vector<Job> FindWindows(const Interface& files) {
    const auto& gui = files.gui;
    std::vector<Job> jobs;
    const auto have = [&jobs](std::string_view name) {
        return std::ranges::any_of(jobs, [name](const Job& job) { return job.window.name == name; });
    };
    const auto add = [&](const TallWindow& window, bool known, size_t file) {
        // If two files have a window: the first.
        if (auto job = have(window.name) ? std::nullopt : FitWindow(window, known, file, gui[file].text, files.gfx))
            jobs.push_back(std::move(*job));
    };
    for (size_t i = 0; i < gui.size(); ++i)
        for (const TallWindow& window : KnownWindows())
            if (gui[i].text.contains(window.name))
                add(window, true, i);
    for (size_t i = 0; i < gui.size(); ++i)
        for (const TallWindow& window : FindTallWindows(gui[i].text))
            if (!std::ranges::contains(kLeave, window.name) &&
                !std::ranges::contains(KnownWindows(), window.name, &TallWindow::name))
                add(window, false, i);
    return jobs;
}

// The pictures behind a window's lists by one plan; none for one that need not grow.
struct GrownBackgrounds {
    std::vector<std::optional<Picture>> pictures; // as the plan's backgrounds
    float error = 0;                              // of the worst seam
};

std::optional<GrownBackgrounds>
GrowBackgrounds(const TallWindow& window, const WindowPlan& plan, const std::vector<std::optional<Picture>>& pictures) {
    GrownBackgrounds result;
    for (size_t i = 0; i < pictures.size(); ++i) {
        const TallBackground& background = plan.backgrounds[i];
        auto& to                         = result.pictures.emplace_back();
        if (!pictures[i])
            continue;
        const int height   = pictures[i]->height;
        const auto drawing = std::ranges::find(window.drawnOut, background.sprite, &DrawnOut::sprite);
        // The last growth first, so that those above it keep their place.
        for (auto growth = plan.growths.rbegin(); growth != plan.growths.rend(); ++growth) {
            const Growth here{.top = growth->top - background.y, .bottom = growth->bottom - background.y, .by = growth->by};
            const Picture& from = to ? *to : *pictures[i];
            if (from.height < here.bottom)
                continue; // a small picture above the list
            auto taller = drawing == window.drawnOut.end() ? GrowPicture(from, here) :
                                                             DrawOutPicture(from,
                                                                            {.top    = drawing->top * height / drawing->height,
                                                                             .bottom = drawing->bottom * height / drawing->height,
                                                                             .by     = growth->by});
            if (!taller)
                return std::nullopt;
            result.error = std::max(result.error, taller->error);
            to           = std::move(taller->picture);
        }
    }
    return result;
}

// The pictures of backgrounds that have to grow. Nothing if one cannot be read.
std::optional<std::vector<std::optional<Picture>>>
ReadBackgrounds(std::string_view window, const WindowPlan& plan, const std::vector<Background>& backgrounds) {
    std::vector<std::optional<Picture>> pictures;
    for (size_t i = 0; i < backgrounds.size(); ++i) {
        const auto& [sprite, file, gfx] = backgrounds[i];
        auto& picture                   = pictures.emplace_back();
        // An icon above the lists stays as it is, whatever kind of file it is.
        const int height = PictureHeight(file);
        if (file.empty() || (height > 0 && height < plan.growths.front().bottom - plan.backgrounds[i].y))
            continue;
        picture = ReadPicture(file);
        if (!picture) {
            log::Info("tall_windows: {} stays as it is: cannot read {}", window, sprite.file);
            return std::nullopt;
        }
    }
    return pictures;
}

// Grows the pictures that the game puts in place of the window's background, under their own names. False if one cannot.
bool WriteSwapped(const Job& job, const WindowPlan& plan, Interface& files, const std::filesystem::path& folder) {
    WindowPlan same{.growths = plan.growths, .backgrounds = {}};
    for (const std::string& sprite : job.window.swapped)
        same.backgrounds.push_back({.sprite = sprite, .y = plan.backgrounds.front().y});
    const auto pictures = ReadBackgrounds(job.window.name, same, job.swapped);
    const auto grown    = pictures ? GrowBackgrounds(job.window, same, *pictures) : std::nullopt;
    if (!grown || grown->error > kWorstSeam)
        return false;
    for (size_t i = 0; i < grown->pictures.size(); ++i) {
        const auto& picture = grown->pictures[i];
        if (!picture)
            continue;
        const std::string to = std::format("{}/{}.tga", kPictures, job.window.swapped[i]);
        GameFile& gfx        = files.gfx[job.swapped[i].gfx];
        gfx.text             = WithPicture(gfx.text, job.window.swapped[i], to);
        if (!Write(folder / to, WriteTga(*picture)) || !Write(folder / gfx.path, gfx.text))
            return false;
    }
    return true;
}

// Makes one window taller: its file, its pictures, and their definitions. False if it would not look right.
bool WriteWindow(const Job& job, Interface& files, const std::filesystem::path& folder, std::string& definitions) {
    GameFile& file = files.gui[job.file];
    // A background repeats without a seam only at some heights, say every second row of a table: up to so much is given up.
    constexpr int kGiveUp = 72;
    constexpr int kStep   = 8;
    const auto& window    = job.window;
    const auto pictures   = ReadBackgrounds(window.name, job.plan, job.backgrounds);
    if (!pictures)
        return false;
    WindowPlan plan;
    std::optional<GrownBackgrounds> best;
    for (int less = 0; less <= kGiveUp && (!best || best->error > kGoodSeam); less += kStep) {
        TallWindow smaller = window;
        smaller.keepFree += less;
        auto tried = PlanTallWindow(file.text, smaller, g_screenHeight);
        auto grown = tried ? GrowBackgrounds(window, *tried, *pictures) : std::nullopt;
        if (grown && (!best || grown->error < best->error)) {
            plan = std::move(*tried);
            best = std::move(grown);
        }
    }
    if (!best || best->error > kWorstSeam) {
        log::Info("tall_windows: {} stays as it is: its background has no even part to repeat", window.name);
        return false;
    }
    if (!window.swapped.empty() && !WriteSwapped(job, plan, files, folder))
        return false;
    std::vector<std::string> sprites(best->pictures.size());
    for (size_t i = 0; i < sprites.size(); ++i) {
        const auto& picture = best->pictures[i];
        if (!picture)
            continue;
        sprites[i]           = std::format("GFX_eu4cp_{}_{}", window.name, i);
        const std::string to = std::format("{}/{}_{}.tga", kPictures, window.name, i);
        if (!Write(folder / to, WriteTga(*picture)))
            return false;
        definitions += "\t" + RenamedSprite(job.backgrounds[i].sprite, sprites[i], to) + "\n";
    }
    file.text = GrowWindow(file.text, window, plan, sprites);
    if (!job.chart.empty()) {
        const std::string name = std::format("GFX_eu4cp_{}_chart", window.name);
        const auto chart       = TallerChart(job.chart, SpriteOfElement(file.text, window.chart), name, plan.growths.front().by);
        if (!chart.empty()) {
            definitions += "\t" + chart + "\n";
            file.text = WithSprite(file.text, window.chart, name);
        }
    }
    return Write(folder / file.path, file.text);
}

// Writes the taller windows into the folder; how many there are.
int WriteWindows(const std::vector<Job>& jobs, Interface& files, const std::filesystem::path& folder) {
    std::string definitions;
    // A file may hold several of the windows.
    const auto windows =
        std::ranges::count_if(jobs, [&](const Job& job) { return WriteWindow(job, files, folder, definitions); });
    return Write(folder / "interface/eu4cp_tall.gfx", "spriteTypes = {\n" + definitions + "}\n") ? static_cast<int>(windows) : 0;
}

std::string Fingerprint(const std::vector<Job>& jobs, const Interface& files) {
    Sha256 sha;
    const auto add = [&sha](std::string_view text) {
        sha.Update(text.data(), text.size());
    };
    add(std::format("{} {}", kVersion, g_screenHeight));
    for (const Job& job : jobs) {
        add(job.window.name);
        add(job.window.list);
        add(job.chart);
        add(files.gui[job.file].text);
        for (const auto* backgrounds : {&job.backgrounds, &job.swapped})
            for (const auto& background : *backgrounds) {
                add(background.sprite.definition);
                add(background.picture);
            }
        for (const auto& background : job.swapped)
            add(files.gfx[background.gfx].text);
    }
    return Sha256::Hex(sha.Final()).substr(0, 24);
}

// The folder with the taller windows, made if there is none for these files yet. Empty if no window can grow.
std::string TallWindowsFolder() {
    Interface files{.gui = InterfaceFiles(".gui"), .gfx = InterfaceFiles(".gfx")};
    const auto jobs   = FindWindows(files);
    const auto folder = std::filesystem::path(g_folder) / Fingerprint(jobs, files);
    const auto done   = folder / "windows.txt"; // how many, written last
    if (std::ifstream in(done); !(in >> g_grown)) {
        std::error_code ec;
        std::filesystem::remove_all(g_folder, ec); // those for other files or another screen
        g_grown = WriteWindows(jobs, files, folder);
        if (!Write(done, std::to_string(g_grown) + "\n"))
            log::Warn("tall_windows: cannot write in {}", g_folder);
    }
    return g_grown > 0 ? folder.string() : std::string{};
}

void InitPostReadDetour(void* settings) {
    g_initPostRead(settings);
    g_settings = static_cast<const char*>(settings);
}

// 0: leave the windows alone. Only final once the game has made its window (ui_scale).
int ScreenHeight() {
    if (g_settings == nullptr)
        return 0;
    const int height = reinterpret_cast<const int*>(g_settings + f.resolution)[1];
    const int scale  = *reinterpret_cast<const int*>(g_settings + f.guiScale);
    return height > kNormalHeight && scale > 0 ? static_cast<int>(int64_t{height} * 1000 / scale) : 0;
}

void MountGameVfsDetour(void* dlcManager, const void* path, bool arg) {
    g_mountGameVfs(dlcManager, path, arg);
    g_screenHeight = ScreenHeight();
    if (g_screenHeight == 0)
        return;
    const auto start                         = std::chrono::steady_clock::now();
    const std::string folder                 = TallWindowsFolder();
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    if (folder.empty())
        return;
    if (g_mount(folder.c_str(), nullptr, 0) == 0) // 0: in front
        log::Error("tall_windows: cannot mount {}", folder);
    else
        log::Info("tall_windows: {} windows made taller for a height of {} ({:.2f} s)", g_grown, g_screenHeight, took.count());
}

} // namespace

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    f             = {g.Offset(GameField::CGraphicsSettings_Resolution), g.Offset(GameField::CGraphicsSettings_GuiScale)};
    g_folder      = (ctx.dataDir / "tall_windows").string();
    g_mount       = reinterpret_cast<MountFn>(g.Get(GameFn::PHYSFS_mount));
    g_open        = reinterpret_cast<OpenReadFn>(g.Get(GameFn::PHYSFS_openRead));
    g_read        = reinterpret_cast<ReadBytesFn>(g.Get(GameFn::PHYSFS_readBytes));
    g_close       = reinterpret_cast<CloseFn>(g.Get(GameFn::PHYSFS_close));
    g_enumerate   = reinterpret_cast<EnumerateFn>(g.Get(GameFn::PHYSFS_enumerateFiles));
    g_freeList    = reinterpret_cast<FreeListFn>(g.Get(GameFn::PHYSFS_freeList));
    ctx.hooks.Add(g.Get(GameFn::CGraphicsSettings_InitPostRead),
                  &InitPostReadDetour,
                  &g_initPostRead,
                  "CGraphicsSettings::InitPostRead");
    ctx.hooks.Add(g.Get(GameFn::MountGameVFS), &MountGameVfsDetour, &g_mountGameVfs, "MountGameVFS");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::tall_windows
