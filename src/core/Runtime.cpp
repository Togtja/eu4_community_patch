#include "core/Runtime.h"

#include <exception>
#include <memory>
#include <vector>

#include "core/Config.h"
#include "core/Hook.h"
#include "core/Log.h"
#include "core/Version.h"
#include "game/GameBinding.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

#if defined(__unix__)
#include <unistd.h>
#define EU4CP_PID() long(getpid())
#else
#define EU4CP_PID() 0L
#endif

namespace eu4cp {
namespace {

// Patches installed in this process, for ReportInstalledPatches(). Written once during Start(), before the game runs.
std::vector<const PatchDef*> g_installed;

// eu4cp.ini: one section per topic; in it each patch's switch, followed by its options as patch.option.
void DeclareSettings(Config& config) {
  config.DescribeSection("general", "");
  config.DescribeSection("performance",
                         "Faster game speed while playing. Same results as the unpatched game, so these work in "
                         "multiplayer and ironman.");
  config.DescribeSection("startup", "Shorter loading from launch to the main menu. Same game data as the unpatched "
                                    "game.");
  config.DescribeSection("saves", "Faster saving and loading. Saves stay loadable by the unpatched game.");
  config.DescribeSection("diagnostics", "For measuring and checking the patch; not needed to play.");

  config.Declare("general", "enabled", "1", "0 = load nothing; the game runs as vanilla");
  for (const PatchDef& p : AllPatches()) {
    config.Declare("patches", p.key, p.defaultOn ? "1" : "0", p.description);
    config.Place("patches", p.key, p.topic, p.key);
    if (p.declareOptions) {
      p.declareOptions(config);
      config.PlaceSection(p.key, p.topic, std::string(p.key) + ".");
    }
  }
}

void InstallPatches(const GameBinding& game, const Config& config, const std::filesystem::path& dataDir,
                    const std::filesystem::path& gameDir) {
  size_t installed = 0, enabled = 0;
  for (const PatchDef& p : AllPatches()) {
    if (!config.GetBool("patches", p.key)) continue;
    ++enabled;

    bool resolvable = true;
    for (GameFn fn : p.needs) {
      if (!game.Has(fn)) {
        log::Warn("patch {}: needs {} which was not found; skipped", p.key, GameFnId(fn));
        resolvable = false;
      }
    }
    for (GameVar var : p.needsVars) {
      if (!game.Has(var)) {
        log::Warn("patch {}: needs {} which was not found; skipped", p.key, GameVarId(var));
        resolvable = false;
      }
    }
    for (GameField field : p.needsFields) {
      if (!game.Has(field)) {
        log::Warn("patch {}: needs field {} which is not known; skipped", p.key, GameFieldId(field));
        resolvable = false;
      }
    }
    if (!resolvable) continue;

    // A patch's hooks are only installed if its Install() succeeded and all its hooks prepared; otherwise its
    // HookSet is discarded and the game code stays untouched for that patch. The set is kept alive (leaked) once
    // installed: its trampolines must outlive every call into them.
    auto hooks = std::make_unique<HookSet>();
    PatchContext ctx{game, config, *hooks, dataDir, gameDir};
    bool ok = false;
    try {
      ok = p.install(ctx) && hooks->Install();
    } catch (const std::exception& e) {
      log::Error("patch {}: {}", p.key, e.what());
    }
    if (!ok) {
      log::Error("patch {}: not installed", p.key);
      continue;
    }
    log::Info("patch {}: installed ({}, {} hook(s))", p.key, PatchClassName(p.cls), hooks->Count());
    (void)hooks.release();
    g_installed.push_back(&p);
    ++installed;
  }
  log::Info("eu4cp: {} of {} enabled patch(es) installed", installed, enabled);
}

}  // namespace

void ReportInstalledPatches() {
  for (const PatchDef* p : g_installed)
    if (p->report) p->report();
}

void Start() {
  try {
    const auto dir = platform::DataDirectory();
    const bool logOpen = log::Open(dir / "eu4cp.log");
    log::Info("---- EU4 Community Patch {} ({}) starting, pid {}", EU4CP_VERSION, platform::Name(), EU4CP_PID());
    if (!logOpen) log::Warn("eu4cp: cannot write {}; logging to stderr", (dir / "eu4cp.log").string());
    log::Info("eu4cp: library {}, data folder {}", platform::ModuleDirectory().string(), dir.string());

    Config config;
    DeclareSettings(config);
    config.LoadAndWrite(dir / "eu4cp.ini");
    if (!config.GetBool("general", "enabled")) {
      log::Info("eu4cp: disabled in eu4cp.ini; game runs vanilla");
      return;
    }

    const auto exe = platform::GameExecutable();
    const BuildCheck build = IdentifyBuild(exe, dir / "eu4cp.cache", platform::Name());
    if (!build.known) {
      log::Error("eu4cp: unknown game build (sha256 {}) at {}; nothing installed, game runs vanilla",
                 build.sha256.empty() ? "unreadable" : build.sha256, exe.string());
      return;
    }
    log::Info("eu4cp: game build: {}", build.known->label);

    GameBinding game;
    const size_t resolved = ResolveBinding(game);
    log::Info("eu4cp: {} of {} game symbols resolved", resolved, size_t(GameFn::Count) + size_t(GameVar::Count));

    InstallPatches(game, config, dir, exe.parent_path());
  } catch (const std::exception& e) {
    log::Error("eu4cp: start failed: {}", e.what());
  } catch (...) {
    log::Error("eu4cp: start failed");
  }
}

}  // namespace eu4cp
