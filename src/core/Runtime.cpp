#include "core/Runtime.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/CompanionMod.h"
#include "core/Config.h"
#include "core/Hook.h"
#include "core/Log.h"
#include "core/SettingsCode.h"
#include "core/Update.h"
#include "core/Version.h"
#include "game/GameBinding.h"
#include "game/GameTypes.h"
#include "patches/Patches.h"
#include "platform/Platform.h"

#if defined(__unix__)
#    include <unistd.h>
#    define EU4CP_PID() long(getpid())
#elif defined(_WIN32)
#    include <process.h>
#    define EU4CP_PID() long(_getpid())
#else
#    define EU4CP_PID() 0L
#endif

namespace eu4cp {
namespace {

// Patches installed in this process. Written once during Start(), before the game runs.
struct InstalledPatch {
    const PatchDef* def   = nullptr;
    std::atomic<bool>* on = nullptr;
    session::Gate* gate   = nullptr; // simulation patches
};
std::vector<InstalledPatch> g_installed;
// The switches this process started with, by AllPatches() index: those of patches that act only at the start.
std::vector<bool> g_startedWith;

bool ChangesGame(const PatchDef& p) {
    return p.cls == PatchClass::Simulation;
}

// eu4cp.ini: one section per topic; in it each patch's switch, followed by its options as patch.option. A patch that
// changes the game is written under [gameplay] (its single-player switch, off by default) and again under
// [multiplayer] as multiplayer.<patch>.
void DeclareSettings(Config& config) {
    config.DescribeSection("general", "");
    config.DescribeSection("performance",
                           "Faster game speed while playing. Same results as the unpatched game, so these work in "
                           "multiplayer and ironman.");
    config.DescribeSection("startup",
                           "Shorter loading from launch to the main menu. Same game data as the unpatched "
                           "game.");
    config.DescribeSection("saves", "Faster saving and loading. Saves stay loadable by the unpatched game.");
    config.DescribeSection("memory",
                           "Memory the unpatched game never frees, so it keeps growing while you play. Same "
                           "results as the unpatched game, so these work in multiplayer and ironman.");
    config.DescribeSection("fixes",
                           "Fixes for bugs in the unpatched game, such as crashes. On by default in single player. They "
                           "change what the game does where it misbehaves, so in multiplayer they act only with "
                           "[multiplayer] multiplayer = 1 (every player then runs the same patch and settings).");
    config.DescribeSection("gameplay",
                           "Faster, but the game plays out differently from the unpatched game (see each patch). "
                           "All off by default. These options are for single player; multiplayer has its own below.");
    config.DescribeSection("multiplayer",
                           "multiplayer = 0: a multiplayer game runs every [gameplay] patch as the unpatched game, so "
                           "you can play with people who do not have the patch (the other sections stay on: they do not "
                           "change the game). multiplayer = 1: the multiplayer.* options below apply instead, and every "
                           "player needs the patch with the same version and the same multiplayer.* settings.");
    config.DescribeSection("diagnostics", "For measuring and checking the patch; not needed to play.");

    config.Declare("general", "enabled", "1", "0 = load nothing; the game runs as vanilla");
    config.Declare("general",
                   "follow_mod",
                   "1",
                   "1 = once the Community Patch mod has been enabled in the launcher, the patch runs only while it is "
                   "enabled (in the playset you start with); without the mod it always runs. 0 = ignore the mod");
    config.Declare("multiplayer",
                   "enabled",
                   "0",
                   "1 = use the multiplayer.* options in multiplayer (every player needs the same patch and settings)");
    config.Place("multiplayer", "enabled", "multiplayer", "multiplayer");
    for (const PatchDef& p : AllPatches()) {
        const char* topic = p.bugFix ? "fixes" : ChangesGame(p) ? "gameplay" : p.topic;
        // Gameplay patches are off by default; bug fixes and the patches that do not change the game follow defaultOn.
        const bool on = (p.bugFix || !ChangesGame(p)) && p.defaultOn;
        config.Declare("patches", p.key, on ? "1" : "0", p.description);
        config.Place("patches", p.key, topic, p.key);
        if (p.cls == PatchClass::Simulation) {
            config.Declare("multiplayer", p.key, p.bugFix && p.defaultOn ? "1" : "0", std::string("in multiplayer: ") + p.key);
            config.Place("multiplayer", p.key, "multiplayer", std::string("multiplayer.") + p.key);
        }
        if (p.declareOptions) {
            p.declareOptions(config);
            config.PlaceSection(p.key, topic, std::string(p.key) + ".");
        }
    }
}

// Each patch's switch, by AllPatches() index. A patch another enabled patch needs (PatchDef::needsPatch) is on whatever
// its own setting.
std::vector<bool> SwitchedOn(const Config& config, bool logNeeded) {
    const std::span<const PatchDef> all = AllPatches();
    std::vector<bool> on;
    on.reserve(all.size());
    for (const PatchDef& p : all)
        on.push_back(config.GetBool("patches", p.key));
    for (size_t k = 0; k < all.size(); ++k)
        for (size_t i = 0; on[k] && all[k].needsPatch && i < all.size(); ++i)
            if (!on[i] && std::string_view(all[i].key) == all[k].needsPatch) {
                on[i] = true;
                if (logNeeded)
                    log::Info("patch {}: turned on, as {} needs it", all[i].key, all[k].key);
            }
    return on;
}

bool Resolvable(const GameBinding& game, const PatchDef& p) {
    bool resolvable = true;
    for (GameFn fn : p.needs)
        if (!game.Has(fn)) {
            log::Warn("patch {}: needs {} which was not found; skipped", p.key, GameFnId(fn));
            resolvable = false;
        }
    for (GameVar var : p.needsVars)
        if (!game.Has(var)) {
            log::Warn("patch {}: needs {} which was not found; skipped", p.key, GameVarId(var));
            resolvable = false;
        }
    for (GameField field : p.needsFields)
        if (!game.Has(field)) {
            log::Warn("patch {}: needs field {} which is not known; skipped", p.key, GameFieldId(field));
            resolvable = false;
        }
    return resolvable;
}

void InstallPatches(const GameBinding& game,
                    const Config& config,
                    const std::filesystem::path& dataDir,
                    const std::filesystem::path& gameDir) {
    size_t installed = 0, enabled = 0;
    std::string ready;
    const bool multiplayerMode = config.GetBool("multiplayer", "enabled");
    session::SetMultiplayerMode(multiplayerMode);
    const std::span<const PatchDef> all = AllPatches();
    g_startedWith                       = SwitchedOn(config, true);
    for (size_t i = 0; i < all.size(); ++i) {
        const PatchDef& p = all[i];
        const bool single = g_startedWith[i];
        const bool multi  = ChangesGame(p) && config.GetBool("multiplayer", p.key);
        const bool on     = single || (multi && multiplayerMode);
        if (!on && !ActsAtOnce(p))
            continue;
        enabled += on;
        if (p.needsPatch && std::ranges::none_of(g_installed, [&](const InstalledPatch& q) {
                return std::string_view(q.def->key) == p.needsPatch;
            })) {
            log::Warn("patch {}: needs patch {}, which is not installed; skipped", p.key, p.needsPatch);
            continue;
        }
        if (!Resolvable(game, p))
            continue;

        // A patch's hooks are only installed if its Install() succeeded and all its hooks prepared; otherwise its
        // HookSet is discarded and the game code stays untouched for that patch. The set is kept alive (leaked) once
        // installed: its trampolines must outlive every call into them.
        auto hooks    = std::make_unique<HookSet>();
        auto onSwitch = std::make_unique<std::atomic<bool>>(true);
        PatchContext ctx{game, config, *hooks, dataDir, gameDir};
        ctx.on              = onSwitch.get();
        session::Gate* gate = nullptr;
        if (ChangesGame(p))
            ctx.gate = gate = session::AddGate(p.key, single, multi);
        bool ok = false;
        try {
            ok = p.install(ctx);
            onSwitch->store(on);
            ok = ok && hooks->Install();
        }
        catch (const std::exception& e) {
            log::Error("patch {}: {}", p.key, e.what());
        }
        if (!ok) {
            if (gate)
                session::SetGate(gate, false, false); // never opens
            log::Error("patch {}: not installed", p.key);
            (void)onSwitch.release(); // NOLINT(bugprone-unused-return-value): the patch keeps its address
            continue;
        }
        if (on)
            log::Info("patch {}: installed ({}, {} hook(s))", p.key, PatchClassName(p.cls), hooks->Count());
        else
            ready += (ready.empty() ? "" : ", ") + std::string(p.key);
        (void)hooks.release(); // NOLINT(bugprone-unused-return-value): hooks stay installed until the process ends
        g_installed.push_back({&p, onSwitch.release(), gate});
        if (p.switched)
            p.switched(on);
        installed += on;
    }
    log::Info("eu4cp: {} of {} enabled patch(es) installed", installed, enabled);
    if (!ready.empty())
        log::Info("eu4cp: off, but can be switched on while the game runs: {}", ready);
}

// The patches whose changed setting waits for the next start, and whether the last change added one.
std::vector<bool> g_waiting;
bool g_restartWanted = false;

// Settings changed while the game runs: what can act at once does (PatchDef::live), the rest is logged.
void ApplySettings(const Config& config) {
    const std::span<const PatchDef> all = AllPatches();
    const std::vector<bool> wanted      = SwitchedOn(config, false);
    session::SetMultiplayerMode(config.GetBool("multiplayer", "enabled"));
    g_restartWanted = false;
    g_waiting.resize(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const PatchDef& p = all[i];
        if (!ActsAtOnce(p)) {
            const bool waits = wanted[i] != g_startedWith[i];
            if (waits)
                log::Info("patch {}: {} from the next start of the game", p.key, wanted[i] ? "on" : "off");
            g_restartWanted = g_restartWanted || (waits && !g_waiting[i]);
            g_waiting[i]    = waits;
            continue;
        }
        const auto it = std::ranges::find(g_installed, &p, &InstalledPatch::def);
        if (it == g_installed.end())
            continue;
        if (it->gate) {
            const bool multi = config.GetBool("multiplayer", p.key);
            if (it->gate->single != wanted[i] || it->gate->multi != multi)
                log::Info("patch {}: now {} in single player, {} in the next multiplayer game",
                          p.key,
                          wanted[i] ? "on" : "off",
                          multi && config.GetBool("multiplayer", "enabled") ? "on" : "off");
            const bool ends = it->gate->single && !wanted[i];
            session::SetGate(it->gate, wanted[i], multi);
            if (ends && p.report)
                p.report();
        }
        else if (it->on->exchange(wanted[i]) != wanted[i]) {
            log::Info("patch {}: now {}", p.key, wanted[i] ? "on" : "off");
            if (p.switched)
                p.switched(wanted[i]);
            if (!wanted[i] && p.report)
                p.report();
        }
    }
}

// The kind of each game started (single or multiplayer): opens or closes the simulation patches' gates. Always
// installed, so the log tells which kind of game ran.
// An MSVC constructor returns `this` (the caller uses it); an Itanium one returns nothing, and the value is ignored.
using IdlerCtorFn         = void* (*)(void*, void*, void*, void*, const void*, const void*);
IdlerCtorFn g_idlerCtor   = nullptr;
size_t g_idlerMultiplayer = 0;
void* IdlerCtorDetour(void* self, void* graphics, void* gui, void* app, const void* config, const void* camera) {
    void* result = g_idlerCtor(self, graphics, gui, app, config, camera);
    session::StartGame(*(static_cast<const uint8_t*>(self) + g_idlerMultiplayer) != 0);
    return result;
}

void InstallSessionTracking(const GameBinding& game) {
    if (!game.Has(GameFn::CInGameIdler_Ctor) || !game.Has(GameField::CInGameIdler_Multiplayer)) {
        log::Warn("session: the in-game idler is not known; simulation patches stay off");
        return;
    }
    g_idlerMultiplayer = size_t(game.Offset(GameField::CInGameIdler_Multiplayer));
    auto hooks         = std::make_unique<HookSet>();
    hooks->Add(game.Get(GameFn::CInGameIdler_Ctor), &IdlerCtorDetour, &g_idlerCtor, "CInGameIdler::CInGameIdler");
    if (!hooks->Ok() || !hooks->Install())
        return log::Error("session: tracking not installed; simulation patches stay off");
    (void)hooks.release(); // NOLINT(bugprone-unused-return-value): hooks stay installed until the process ends
    log::Info("session: tracking installed (single player / multiplayer per game started)");
}

// The multiplayer handshake (see session::AgreeOnSwitches): with multiplayer = 1, every version the session takes is
// stamped with the fingerprint of this patch's version and multiplayer settings. Only the session's own copy is
// changed: the game's version (shown in the menu, behind the ironman checksum) is untouched. The joining player's game
// compares the host's version with its own; one that differs is looked at here, for the join_settings patch.
using AppendFn          = void* (*)(void* str, const char* text);
AppendFn g_append       = nullptr;
size_t g_sessionVersion = 0, g_sessionBadVersion = 0, g_versionName = 0, g_versionDataChecksum = 0, g_versionExeChecksum = 0;
std::string* g_lastStamp = nullptr; // for the log; heap: no dynamic initialisers in this library
void Stamp(void* session) {
    const std::string fingerprint = session::AgreeOnSwitches();
    if (!fingerprint.empty())
        g_append(static_cast<uint8_t*>(session) + g_sessionVersion + g_versionExeChecksum, fingerprint.c_str());
    if (*g_lastStamp == fingerprint)
        return;
    *g_lastStamp = fingerprint;
    if (fingerprint.empty())
        log::Info("session: multiplayer version without eu4cp fingerprint again");
    else
        log::Info("session: multiplayer version stamped with eu4cp fingerprint {} (only players with the same one can join)",
                  fingerprint);
}
session::GameVersion VersionAt(const uint8_t* version) {
    const auto text = [version](size_t offset) {
        return reinterpret_cast<const game::GameString*>(version + offset)->Text();
    };
    return {text(g_versionName), text(g_versionDataChecksum), text(g_versionExeChecksum)};
}
void Refused(const uint8_t* session) {
    auto refusal = session::CompareVersions(VersionAt(session + g_sessionBadVersion), VersionAt(session + g_sessionVersion));
    log::Info("session: not joined, the host has another version{}",
              refusal ? " or other settings of eu4cp" : " of the game or its files");
    if (refusal)
        session::SetRefusal(std::move(*refusal));
}

#ifdef _WIN32
// The Windows build inlines CSession::SetVersion as CVersion::operator= on the session's version. Of that function's
// seven callers, exactly the three that copy into a session (CIngameLobby's constructor, CFrontendMultiplayerView::
// StartHosted and ::ConnectToGameWithConfig) load the destination as `lea rcx, [reg + CSession_Version]` right before
// the call; the detour stamps only after such a call, so it never reads around other CVersion objects. Two more are the
// inlined CSession::SetBadVersion (CProxyServer::PackageCallback): `add rcx, CSession_BadVersion; lea rdx, [rsp + ...]`.
using AssignFn    = void* (*)(void* dst, const void* src);
AssignFn g_assign = nullptr;
bool IntoSession(const uint8_t* ret) {
    int32_t disp = 0;
    std::memcpy(&disp, ret - 9, 4);
    return ret[-12] == 0x48 && ret[-11] == 0x8d && (ret[-10] & 0xf8) == 0x88 && ret[-10] != 0x8c &&
           disp == int32_t(g_sessionVersion) && ret[-5] == 0xe8;
}
bool IntoBadVersion(const uint8_t* ret) {
    int32_t disp = 0;
    std::memcpy(&disp, ret - 17, 4);
    return ret[-20] == 0x48 && ret[-19] == 0x81 && ret[-18] == 0xc1 && disp == int32_t(g_sessionBadVersion) && ret[-13] == 0x48 &&
           ret[-12] == 0x8d && ret[-11] == 0x94 && ret[-10] == 0x24 && ret[-5] == 0xe8;
}
void* AssignDetour(void* dst, const void* src) {
    void* r         = g_assign(dst, src);
    const auto* ret = static_cast<const uint8_t*>(__builtin_return_address(0));
    if (IntoSession(ret))
        Stamp(static_cast<uint8_t*>(dst) - g_sessionVersion);
    else if (IntoBadVersion(ret))
        Refused(static_cast<const uint8_t*>(dst) - g_sessionBadVersion);
    return r;
}
constexpr GameFn kHandshakeNeeds[] = {GameFn::CVersion_Assign, GameFn::CString_AppendCStr};
#else
using SetVersionFn           = void (*)(void* session, const void* version);
SetVersionFn g_setVersion    = nullptr;
SetVersionFn g_setBadVersion = nullptr;
void SetVersionDetour(void* session, const void* version) {
    g_setVersion(session, version);
    Stamp(session);
}
void SetBadVersionDetour(void* session, const void* version) {
    g_setBadVersion(session, version);
    Refused(static_cast<const uint8_t*>(session));
}
constexpr GameFn kHandshakeNeeds[] = {GameFn::CSession_SetVersion, GameFn::CSession_SetBadVersion, GameFn::CString_AppendCStr};
#endif
constexpr GameField kHandshakeFields[] = {GameField::CSession_Version,
                                          GameField::CSession_BadVersion,
                                          GameField::CVersion_Name,
                                          GameField::CVersion_DataChecksum,
                                          GameField::CVersion_ExeChecksum};

void InstallHandshake(const GameBinding& game) {
    const auto known = [&game](auto id) {
        return game.Has(id);
    };
    if (!std::ranges::all_of(kHandshakeNeeds, known) || !std::ranges::all_of(kHandshakeFields, known)) {
        log::Warn("session: the multiplayer version check is not known; gameplay patches stay off in multiplayer");
        return;
    }
    g_append              = reinterpret_cast<AppendFn>(game.Get(GameFn::CString_AppendCStr));
    g_sessionVersion      = size_t(game.Offset(GameField::CSession_Version));
    g_sessionBadVersion   = size_t(game.Offset(GameField::CSession_BadVersion));
    g_versionName         = size_t(game.Offset(GameField::CVersion_Name));
    g_versionDataChecksum = size_t(game.Offset(GameField::CVersion_DataChecksum));
    g_versionExeChecksum  = size_t(game.Offset(GameField::CVersion_ExeChecksum));
    g_lastStamp           = new std::string();
    auto hooks            = std::make_unique<HookSet>();
#ifdef _WIN32
    hooks->Add(game.Get(GameFn::CVersion_Assign), &AssignDetour, &g_assign, "CVersion::operator=");
#else
    hooks->Add(game.Get(GameFn::CSession_SetVersion), &SetVersionDetour, &g_setVersion, "CSession::SetVersion");
    hooks->Add(game.Get(GameFn::CSession_SetBadVersion), &SetBadVersionDetour, &g_setBadVersion, "CSession::SetBadVersion");
#endif
    if (!hooks->Ok() || !hooks->Install())
        return log::Error("session: handshake not installed; gameplay patches stay off in multiplayer");
    (void)hooks.release(); // NOLINT(bugprone-unused-return-value): hooks stay installed until the process ends
    log::Info("session: multiplayer handshake installed");
}

// The companion mod says in the main menu that the patch is not running. The patch runs, so it hides that: once the game
// has mounted all mods, and before it reads any interface file, a folder with an empty file of the same name goes in front.
using MountGameVfsFn          = void (*)(void* dlcManager, const void* path, bool);
using MountFolderFn           = int (*)(const char* dir, const char* mountPoint, int append);
MountGameVfsFn g_mountGameVfs = nullptr;
MountFolderFn g_mountFolder   = nullptr;
std::string* g_cover          = nullptr; // heap: no dynamic initialisers in this library
void MountGameVfsDetour(void* dlcManager, const void* path, bool arg) {
    g_mountGameVfs(dlcManager, path, arg);
    if (g_mountFolder(g_cover->c_str(), nullptr, 0) == 0) // 0: in front
        log::Warn("companion mod: its \"not running\" message could not be hidden");
    else
        log::Info("companion mod: its \"not running\" message is hidden");
}

void QuietTheMod(const GameBinding& game, const companion::Mod& mod, const std::filesystem::path& dataDir) {
    const auto cover = dataDir / "mod_cover";
    if (!mod.enabled || g_installed.empty() || !companion::WriteCover(mod, cover))
        return; // nothing runs, or there is nothing to cover
    if (!game.Has(GameFn::MountGameVFS) || !game.Has(GameFn::PHYSFS_mount))
        return log::Warn("companion mod: MountGameVFS not found; the main menu will say the patch is not running");
    g_cover       = new std::string(cover.string());
    g_mountFolder = reinterpret_cast<MountFolderFn>(game.Get(GameFn::PHYSFS_mount));
    auto hooks    = std::make_unique<HookSet>();
    hooks->Add(game.Get(GameFn::MountGameVFS), &MountGameVfsDetour, &g_mountGameVfs, "MountGameVFS");
    if (!hooks->Ok() || !hooks->Install())
        return log::Warn("companion mod: the main menu will say the patch is not running");
    (void)hooks.release(); // NOLINT(bugprone-unused-return-value): hooks stay installed until the process ends
}

} // namespace

bool ActsAtOnce(const PatchDef& p) {
    return p.live || ChangesGame(p);
}

void ReportInstalledPatches() {
    for (const InstalledPatch& p : g_installed)
        if (p.def->report && (p.on->load() || p.gate))
            p.def->report();
}

bool RestartWanted() {
    return g_restartWanted;
}

bool SaveSettings(const std::vector<SettingValue>& values) {
    const auto file = platform::DataDirectory() / "eu4cp.ini";
    Config config;
    DeclareSettings(config);
    std::string text;
    if (std::ifstream in(file, std::ios::binary); in) {
        std::ostringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    config.Parse(text);
    for (const SettingValue& v : values)
        if (!config.Set(v.section, v.key, v.value))
            log::Warn("config: {}.{} is not a setting; not saved", v.section, v.key);
    if (!config.Write(file))
        return false;
    log::Info("config: settings saved to {}", file.string());
    ApplySettings(config);
    return true;
}

void Start() {
    try {
        const auto dir     = platform::DataDirectory();
        const bool logOpen = log::Open(dir / "eu4cp.log");
        log::Info("---- EU4 Community Patch {} ({}) starting, pid {}", EU4CP_VERSION, platform::Name(), EU4CP_PID());
        if (!logOpen)
            log::Warn("eu4cp: cannot write {}; logging to stderr", (dir / "eu4cp.log").string());
        log::Info("eu4cp: library {}, data folder {}", platform::ModuleDirectory().string(), dir.string());
        // After "restart now" the game that was updated is still closing, with the old library open on Windows.
        for (int tries = 0; !update::RemoveOld(platform::ModuleDirectory()) && tries < 20; ++tries)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

        Config config;
        DeclareSettings(config);
        config.LoadAndWrite(dir / "eu4cp.ini");
        if (!config.GetBool("general", "enabled")) {
            log::Info("eu4cp: disabled in eu4cp.ini; game runs vanilla");
            return;
        }

        const auto isOn = [&config](const std::string& section, const std::string& key) {
            return code::OnlyElsewhere(key) || config.GetBool(section, key);
        };
        log::Info("eu4cp: settings code {} (after the dash: multiplayer)", code::Everything(isOn));

        const auto mod = companion::Look(platform::GameUserDirectory(), platform::CommandLine(), dir);
        if (companion::SwitchedOff(mod) && config.GetBool("general", "follow_mod")) {
            log::Info("eu4cp: the Community Patch mod is not enabled, so the patch is off; game runs vanilla (enable the mod "
                      "in the launcher, or set follow_mod = 0 in eu4cp.ini)");
            return;
        }
        if (mod.enabled)
            log::Info("eu4cp: the Community Patch mod is enabled; newest version {}",
                      mod.newest.empty() ? "unknown" : mod.newest);
        if (companion::Older(EU4CP_VERSION, mod.newest)) {
            log::Warn("eu4cp: this is version {}, and {} is out", EU4CP_VERSION, mod.newest);
            companion::SetNewerVersion(mod.newest);
            if (auto package = update::Find(mod.folder, platform::Name(), mod.newest))
                update::SetAvailable(std::move(package));
        }

        const auto exe         = platform::GameExecutable();
        const BuildCheck build = IdentifyBuild(exe, dir / "eu4cp.cache", platform::Name());
        if (!build.known) {
            log::Error("eu4cp: unknown game build (sha256 {}) at {}; nothing installed, game runs vanilla",
                       build.sha256.empty() ? "unreadable" : build.sha256,
                       exe.string());
            return;
        }
        log::Info("eu4cp: game build: {}", build.known->label);

        GameBinding game;
        const size_t resolved = ResolveBinding(game, build.known->store);
        log::Info("eu4cp: {} of {} game symbols resolved", resolved, size_t(GameFn::Count) + size_t(GameVar::Count));

        InstallSessionTracking(game);
        InstallPatches(game, config, dir, exe.parent_path());
        InstallHandshake(game);
        QuietTheMod(game, mod, dir);
        autotest::InstallIfRequested(game, dir);
    }
    catch (const std::exception& e) {
        log::Error("eu4cp: start failed: {}", e.what());
    }
    catch (...) {
        log::Error("eu4cp: start failed");
    }
}

} // namespace eu4cp
