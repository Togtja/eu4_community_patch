// sharp_text: the interface's text drawn from larger letters when the game's GUI scale is on.
//
// The game draws text from bitmap fonts (gfx/fonts/<name>.fnt and its picture). Its GUI scale (settings.txt:
// game_ui_scale) stretches everything, text included, so an 18-pixel letter becomes a soft 24- or 36-pixel one. But a
// CBitmapFont has two members for this that nothing in the game uses: _ScaledAssetPath, files it loads in place of
// _AssetPath when the scale is 1.1 or more, and _CharacterSet._vScale, a factor on every size it reads from them. So
// for each font the game loads, whether its own or a mod's, this patch writes the same font with letters 2 to 4 times as
// large (core/FontSheet.h) into a folder of its own, names it as the scaled one, and sets the factor to 1/2, 1/3 or 1/4.
// The text keeps its exact size and place; only its letters have more pixels.
//
// Text boxes draw their letters straight to the screen. Buttons draw theirs into a texture once (RenderToTexture), of
// the size the text has before the stretching. The patch makes that texture as many times larger; the game's drawing
// into it and from it goes by the size it asked for, and the viewport by the texture's own, so nothing else changes.
//
// At a scale between two whole numbers the larger letters are made a little smaller again on the screen. The game's
// shader for text (gfx/FX/text.shader) then takes the nearest pixel and so leaves out whole columns of a letter. The
// patch has it sample smoothly: a copy of that shader, the game's or a mod's, is mounted in front of it.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "core/FontSheet.h"
#include "core/Log.h"
#include "core/Sha256.h"
#include "core/Shaders.h"
#include "game/GameFiles.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"

namespace eu4cp::sharp_text {
namespace {

using game::GameString;

constexpr float kScaledFrom = 1.1F; // the game's own limit for _ScaledAssetPath
constexpr int kMostTimes    = 4;
// Larger fonts than this have detail enough (the map's 100-pixel one); their pictures would get too large.
constexpr int kLargestFont = 60;
// Part of the file names: raise it when EnlargeFont draws differently.
constexpr int kDrawing        = 1;
constexpr const char* kFolder = "eu4cp_fonts"; // in the game's file system
constexpr const char* kShader = "gfx/FX/text.shader";

struct {
    ptrdiff_t graphics, scaledPath, path, characterScale, guiScale, settingsGuiScale;
} f;

using InitPostReadFn                = void (*)(void* font);
InitPostReadFn g_initPostRead       = nullptr;
using RenderToTextureFn             = void* (*)(void* font,
                                                void* context,
                                                void* texture,
                                                void* powerOfTwoSize,
                                                void* size,
                                                const void* text,
                                                void* background,
                                                uint32_t maxWidth,
                                                uint32_t maxHeight,
                                                const void* border,
                                                int format,
                                                bool a,
                                                uint32_t b,
                                                bool c,
                                                bool d);
RenderToTextureFn g_renderToTexture = nullptr;
using CreateTargetFn =
    void* (*)(void* master, uint32_t width, uint32_t height, int format, int depthFormat, int samples, const char* name);
using DescribeFn              = void (*)(const void* texture, uint32_t* description); // width, height, ...
CreateTargetFn g_createTarget = nullptr;
DescribeFn g_describe         = nullptr;
#ifdef _WIN32
CreateTargetFn g_createTargetDx9 = nullptr;
DescribeFn g_describeDx9         = nullptr;
#endif

void (*g_settingsRead)(void* settings)                           = nullptr;
void (*g_mountGameVfs)(void* dlcManager, const void* path, bool) = nullptr;
const char* g_settings                                           = nullptr; // the game's CGraphicsSettings

// Where the larger fonts are written; mounted as "/". A std::string: Install runs before this library's globals that
// need a constructor (a std::filesystem::path does) are made.
constinit std::string g_folder;
constinit std::string g_shaderFolder;
std::atomic<int> g_fonts{0};
std::atomic<int> g_times{1}; // how much larger the letters are; 1 before the first one

template<class T>
T& At(void* object, ptrdiff_t offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(object) + offset);
}

std::string Fingerprint(const std::string& fnt, const std::string& picture) {
    Sha256 sha;
    sha.Update(fnt.data(), fnt.size());
    sha.Update(picture.data(), picture.size());
    return Sha256::Hex(sha.Final()).substr(0, 24);
}

// The path (without extension) of the larger copy of a font, written if it is not there yet. Empty if the font stays
// as it is.
std::string LargerFont(const std::string& path, int times) {
    const std::string fnt = files::Read(path + ".fnt");
    const int lineHeight  = FontLineHeight(fnt);
    if (lineHeight <= 0 || lineHeight > kLargestFont)
        return {};
    // CTextureHandler takes a .dds if there is one, whatever the name asked for.
    std::string picture = files::Read(path + ".dds");
    if (picture.empty())
        picture = files::Read(path + ".tga");
    std::string name = std::format("{}/{}_{}_{}", kFolder, Fingerprint(fnt, picture), times, kDrawing);
    const auto file  = std::filesystem::path(g_folder) / name;
    std::error_code ec;
    if (std::filesystem::exists(file.string() + ".fnt", ec) && std::filesystem::exists(file.string() + ".tga", ec))
        return name;
    const auto larger = EnlargeFont(fnt, picture, times);
    if (!larger) {
        log::Warn("sharp_text: {} stays as it is: {}", path, larger.error());
        return {};
    }
    std::filesystem::create_directories(file.parent_path(), ec);
    if (!files::Write(file.string() + ".tga", larger->tga) || !files::Write(file.string() + ".fnt", larger->fnt)) {
        log::Warn("sharp_text: {} stays as it is: cannot write in {}", path, file.parent_path().string());
        return {};
    }
    return name;
}

bool Mounted() {
    static const bool s_mounted = [] {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(g_folder) / kFolder, ec);
        const bool mounted = files::Mount(g_folder, false);
        if (!mounted)
            log::Error("sharp_text: cannot mount {}", g_folder);
        return mounted;
    }();
    return s_mounted;
}

void InitPostReadDetour(void* font) {
    const float scale = At<float>(At<void*>(font, f.graphics), f.guiScale);
    auto& scaledPath  = At<GameString>(font, f.scaledPath);
    // A font with a scaled version of its own (none of the game's; a mod could name one) keeps it.
    if (scale < kScaledFrom || scaledPath.size != 0 || !Mounted()) {
        g_initPostRead(font);
        return;
    }
    const int times          = std::clamp(static_cast<int>(std::ceil(scale - 0.01F)), 2, kMostTimes);
    const std::string path   = At<GameString>(font, f.path).Text();
    const std::string larger = LargerFont(path, times);
    if (!larger.empty())
        scaledPath.Assign(larger);
    g_initPostRead(font);
    if (larger.empty())
        return;
    At<float>(font, f.characterScale) = 1.0F / static_cast<float>(times);
    if (g_fonts.fetch_add(1) == 0) {
        g_times = times;
        log::Info("sharp_text: GUI scale {:.1f}, letters {} times as large", scale, times);
    }
}

void SettingsReadDetour(void* settings) {
    g_settingsRead(settings);
    g_settings = static_cast<const char*>(settings);
}

void MountSmoothShader() {
    const std::string shader = WithSmoothPictures(files::Read(kShader));
    if (shader.empty())
        return;
    if (!files::Write(std::filesystem::path(g_shaderFolder) / kShader, shader) || !files::Mount(g_shaderFolder, true))
        log::Warn("sharp_text: cannot mount {}, some letters will miss a column", g_shaderFolder);
}

void MountGameVfsDetour(void* dlcManager, const void* path, bool arg) {
    g_mountGameVfs(dlcManager, path, arg);
    // Only now, with the game's window made, is the scale final (ui_scale). In thousandths.
    if (g_settings != nullptr &&
        static_cast<float>(*reinterpret_cast<const int*>(g_settings + f.settingsGuiScale)) >= kScaledFrom * 1000)
        MountSmoothShader();
}

// While this thread is in RenderToTexture of a font with larger letters: how many times larger its texture is.
thread_local uint32_t t_times = 1;
// That texture: the one it was given, or made in its place.
thread_local const void* t_texture = nullptr;

void* RenderToTextureDetour(void* font,
                            void* context,
                            void* texture,
                            void* powerOfTwoSize,
                            void* size,
                            const void* text,
                            void* background,
                            uint32_t maxWidth,
                            uint32_t maxHeight,
                            const void* border,
                            int format,
                            bool a,
                            uint32_t b,
                            bool c,
                            bool d) {
    const uint32_t before     = t_times;
    const void* textureBefore = t_texture;
    t_times                   = static_cast<uint32_t>(std::lround(1.0F / At<float>(font, f.characterScale)));
    t_texture                 = texture;
    void* result              = g_renderToTexture(font,
                                                  context,
                                                  texture,
                                                  powerOfTwoSize,
                                                  size,
                                                  text,
                                                  background,
                                                  maxWidth,
                                                  maxHeight,
                                                  border,
                                                  format,
                                                  a,
                                                  b,
                                                  c,
                                                  d);
    t_times                   = before;
    t_texture                 = textureBefore;
    return result;
}

template<CreateTargetFn* Original>
void* CreateTargetDetour(void* master,
                         uint32_t width,
                         uint32_t height,
                         int format,
                         int depthFormat,
                         int samples,
                         const char* name) {
    void* made = (*Original)(master, width * t_times, height * t_times, format, depthFormat, samples, name);
    if (t_times > 1)
        t_texture = made;
    return made;
}

// RenderToTexture keeps the texture it is given if it has the size wanted. Only that one: the first text with a picture
// (the coin) also loads the picture here, and the game would keep half its size.
template<DescribeFn* Original>
void DescribeDetour(const void* texture, uint32_t* description) {
    (*Original)(texture, description);
    if (t_times > 1 && texture == t_texture && description[0] % t_times == 0 && description[1] % t_times == 0) {
        description[0] /= t_times;
        description[1] /= t_times;
    }
}

} // namespace

bool Install(PatchContext& ctx) {
    const auto& g = ctx.game;
    f             = {g.Offset(GameField::CBitmapFont_Graphics),
                     g.Offset(GameField::CBitmapFont_ScaledAssetPath),
                     g.Offset(GameField::CBitmapFont_AssetPath),
                     g.Offset(GameField::CBitmapFont_CharacterScale),
                     g.Offset(GameField::CGraphics_GuiScale),
                     g.Offset(GameField::CGraphicsSettings_GuiScale)};
    if (!game::BindHeap(g))
        return false;
    g_folder       = (ctx.dataDir / "fonts").string();
    g_shaderFolder = (ctx.dataDir / "sharp_text").string();
    files::Init(g);
    ctx.hooks.Add(g.Get(GameFn::CBitmapFont_InitPostRead), &InitPostReadDetour, &g_initPostRead, "CBitmapFont::InitPostRead");
    ctx.hooks.Add(g.Get(GameFn::CBitmapFont_RenderToTexture),
                  &RenderToTextureDetour,
                  &g_renderToTexture,
                  "CBitmapFont::RenderToTexture");
    ctx.hooks.Add(g.Get(GameFn::GfxCreateRenderTargetTexture),
                  &CreateTargetDetour<&g_createTarget>,
                  &g_createTarget,
                  "GfxCreateRenderTargetTexture");
    ctx.hooks.Add(g.Get(GameFn::GfxGetTextureDescription), &DescribeDetour<&g_describe>, &g_describe, "GfxGetTextureDescription");
    ctx.hooks.Add(g.Get(GameFn::CGraphicsSettings_InitPostRead),
                  &SettingsReadDetour,
                  &g_settingsRead,
                  "CGraphicsSettings::InitPostRead");
    ctx.hooks.Add(g.Get(GameFn::MountGameVFS), &MountGameVfsDetour, &g_mountGameVfs, "MountGameVFS");
#ifdef _WIN32
    // The Windows game picks OpenGL's or DirectX's when it starts.
    ctx.hooks.Add(g.Get(GameFn::GfxCreateRenderTargetTextureDX9),
                  &CreateTargetDetour<&g_createTargetDx9>,
                  &g_createTargetDx9,
                  "GfxCreateRenderTargetTextureDX9");
    ctx.hooks.Add(g.Get(GameFn::GfxGetTextureDescriptionDX9),
                  &DescribeDetour<&g_describeDx9>,
                  &g_describeDx9,
                  "GfxGetTextureDescriptionDX9");
#endif
    return ctx.hooks.Ok();
}

void Report() {
    if (g_fonts > 0)
        log::Info("sharp_text: {} fonts with letters {} times as large", g_fonts.load(), g_times.load());
    else
        log::Info("sharp_text: the GUI scale is below {:.1f}, nothing to do", kScaledFrom);
}

} // namespace eu4cp::sharp_text
