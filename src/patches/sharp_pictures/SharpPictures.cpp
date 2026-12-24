// sharp_pictures: clean pictures when the interface is scaled.
//
// The shaders for the interface's pictures take the nearest pixel, which suits only an interface at its own size. Once the
// game has mounted its DLCs and mods (MountGameVFS), and before it reads any shader, the patch reads those that the
// interface uses, as the game would, changes how they sample (core/Shaders.h), and mounts a folder with them in front.

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/Sha256.h"
#include "core/Shaders.h"
#include "game/GameFiles.h"
#include "patches/Patches.h"

namespace eu4cp::sharp_pictures {
namespace {

// Those the game uses without an interface file naming them, or by a default.
constexpr std::array<std::string_view, 5> kAlways = {"buttonstate",
                                                     "coa_shield",
                                                     "maskedflag",
                                                     "maskedflag_seal",
                                                     "static_button"};
// Draws the words on buttons. It samples smoothly already; with sharp_text its letters are made smaller again, where
// sharpening only makes them ragged.
constexpr std::string_view kText = "buttonstate_linear";

struct {
    ptrdiff_t guiScale;
} f;

void (*g_initPostRead)(void* settings)                           = nullptr;
void (*g_mountGameVfs)(void* dlcManager, const void* path, bool) = nullptr;
// A std::string: Install runs before globals that need a constructor are made.
constinit std::string g_folder;
const char* g_settings = nullptr; // the game's CGraphicsSettings

std::string Lower(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

// "buttonstate" for effectFile = "gfx//FX//buttonstate.lua".
std::set<std::string> ShadersOfInterface() {
    std::set<std::string> names(kAlways.begin(), kAlways.end());
    constexpr std::string_view kKey = "effectfile";
    for (const std::string& file : files::Names("interface")) {
        if (!Lower(file).ends_with(".gfx"))
            continue;
        const std::string text = Lower(files::Read("interface/" + file));
        for (size_t at = text.find(kKey); at != std::string::npos; at = text.find(kKey, at + 1)) {
            const size_t open  = text.find_first_of("\"\n", at);
            const size_t close = open == std::string::npos ? open : text.find_first_of("\"\n", open + 1);
            if (close == std::string::npos || text[open] != '"' || text[close] != '"')
                continue;
            const std::string path = text.substr(open + 1, close - open - 1);
            const size_t name      = path.find_last_of("/\\") + 1; // 0 if there is none
            names.insert(path.substr(name, path.rfind('.') - name));
        }
    }
    // What was drawn into a picture of the screen's size already.
    std::erase_if(names, [](const std::string& name) { return name.contains("rendertarget") || name == kText; });
    return names;
}

struct Shader {
    std::string path;
    std::string text;
};

std::vector<Shader> SharpShaders() {
    const auto wanted = ShadersOfInterface();
    std::vector<Shader> shaders;
    for (const std::string& file : files::Names("gfx/FX")) {
        const std::string name = Lower(file);
        if (!name.ends_with(".shader") || !wanted.contains(name.substr(0, name.rfind('.'))))
            continue;
        const std::string path = "gfx/FX/" + file;
        if (auto text = WithSharpPictures(files::Read(path)); !text.empty())
            shaders.push_back({.path = path, .text = std::move(text)});
    }
    return shaders;
}

void MountSharpShaders() {
    const auto shaders = SharpShaders();
    if (shaders.empty())
        return;
    Sha256 sha;
    for (const Shader& shader : shaders) {
        sha.Update(shader.path.data(), shader.path.size());
        sha.Update(shader.text.data(), shader.text.size());
    }
    const auto folder = std::filesystem::path(g_folder) / Sha256::Hex(sha.Final()).substr(0, 24);
    std::error_code ec;
    if (!std::filesystem::exists(folder, ec)) {
        std::filesystem::remove_all(g_folder, ec); // those of other mods
        for (const Shader& shader : shaders)
            if (!files::Write(folder / shader.path, shader.text)) {
                std::filesystem::remove_all(folder, ec);
                log::Warn("sharp_pictures: cannot write in {}", g_folder);
                return;
            }
    }
    if (files::Mount(folder, true))
        log::Info("sharp_pictures: {} shaders sample pictures cleanly", shaders.size());
    else
        log::Error("sharp_pictures: cannot mount {}", folder.string());
}

void InitPostReadDetour(void* settings) {
    g_initPostRead(settings);
    g_settings = static_cast<const char*>(settings);
}

void MountGameVfsDetour(void* dlcManager, const void* path, bool arg) {
    g_mountGameVfs(dlcManager, path, arg);
    // Only now, with the game's window made, is the scale final (ui_scale).
    if (g_settings != nullptr && *reinterpret_cast<const int*>(g_settings + f.guiScale) != 1000)
        MountSharpShaders();
}

} // namespace

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    f             = {g.Offset(GameField::CGraphicsSettings_GuiScale)};
    g_folder      = (ctx.dataDir / "sharp_pictures").string();
    files::Init(g);
    ctx.hooks.Add(g.Get(GameFn::CGraphicsSettings_InitPostRead),
                  &InitPostReadDetour,
                  &g_initPostRead,
                  "CGraphicsSettings::InitPostRead");
    ctx.hooks.Add(g.Get(GameFn::MountGameVFS), &MountGameVfsDetour, &g_mountGameVfs, "MountGameVFS");
    return ctx.hooks.Ok();
}

} // namespace eu4cp::sharp_pictures
