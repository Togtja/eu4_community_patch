// Offline tests: no game process needed. Tests that read the game executable run when EU4CP_GAME_DIR is set
// at configure time (-DEU4CP_GAME_DIR=...), and are skipped otherwise.

#include <monocypher-ed25519.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "core/CompanionMod.h"
#include "core/Config.h"
#include "core/FontSheet.h"
#include "core/GuiLayout.h"
#include "core/GuiScale.h"
#include "core/Hook.h"
#include "core/Session.h"
#include "core/SettingsCode.h"
#include "core/Sha256.h"
#include "core/Shaders.h"
#include "core/Svg.h"
#include "core/Update.h"
#include "core/Version.h"
#include "game/GameBinding.h"
#include "patches/Patches.h"
#include "platform/linux/ElfSymbols.h"

namespace fs = std::filesystem;
using namespace eu4cp;

static int g_failures = 0;
#define CHECK(cond)                                                                                                              \
    do {                                                                                                                         \
        if (!static_cast<bool>(cond)) {                                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                 \
            ++g_failures;                                                                                                        \
        }                                                                                                                        \
    } while (0)

static std::string HexOf(const std::string& s) {
    Sha256 sha;
    sha.Update(s.data(), s.size());
    return Sha256::Hex(sha.Final());
}

static void TestSha256() {
    CHECK(HexOf("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(HexOf("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(HexOf("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // Feeding in odd-sized pieces must give the same digest as one call.
    const std::string million(1000000, 'a');
    Sha256 sha;
    for (size_t i = 0; i < million.size(); i += 777)
        sha.Update(million.data() + i, std::min<size_t>(777, million.size() - i));
    CHECK(Sha256::Hex(sha.Final()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

static std::string ReadText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The settings of a small eu4cp: a switch per patch in its topic section, options right after it.
static void DeclareTestSettings(Config& c, bool withNewOption) {
    c.DescribeSection("general", "");
    c.DescribeSection("startup", "loading");
    c.DescribeSection("diagnostics", "checks");
    c.Declare("general", "enabled", "1", "master switch");
    c.Declare("patches", "measure", "0", "measurement");
    c.Place("patches", "measure", "diagnostics", "measure");
    c.Declare("measure", "pause_gap", "1.0", "gap");
    c.PlaceSection("measure", "diagnostics", "measure.");
    c.Declare("patches", "music_parallel", "1", "music");
    c.Place("patches", "music_parallel", "startup", "music_parallel");
    c.Declare("music_parallel", "verify", "0", "check");
    if (withNewOption)
        c.Declare("music_parallel", "workers", "4", "threads");
    c.PlaceSection("music_parallel", "startup", "music_parallel.");
}

static void TestConfig() {
    const fs::path file = fs::temp_directory_path() / "eu4cp_test_config.ini";
    fs::remove(file);
    // A new file: topic sections in described order, each patch followed by its options.
    {
        Config c;
        DeclareTestSettings(c, false);
        CHECK(c.LoadAndWrite(file));
        CHECK(c.GetBool("general", "enabled") && !c.GetBool("patches", "measure"));
        const std::string text = ReadText(file);
        CHECK(text.contains("[startup]\n; loading\n\n; music\nmusic_parallel = 1\n; check\nmusic_parallel.verify = 0\n"));
        CHECK(text.find("[startup]") < text.find("[diagnostics]"));
        CHECK(!text.contains("[patches]") && !text.contains("[measure]"));
    }
    // A number that does not parse whole (a decimal comma) gives the default, not 0.
    {
        Config c;
        DeclareTestSettings(c, false);
        c.Parse("[diagnostics]\nmeasure.pause_gap = 0,5\n");
        CHECK(c.GetDouble("measure", "pause_gap") == 1.0);
        c.Parse("[diagnostics]\nmeasure.pause_gap = 0.5\n");
        CHECK(c.GetDouble("measure", "pause_gap") == 0.5);
    }
    // The user changes values (any case); a new version adds an option: values kept, option added after its patch.
    {
        std::string text = ReadText(file);
        text.replace(text.find("measure = 0"), 11, "Measure = yes ; mine");
        text.replace(text.find("measure.pause_gap = 1.0"), 23, "measure.pause_gap = 2.5");
        std::ofstream(file, std::ios::trunc) << text;
        Config c;
        DeclareTestSettings(c, true);
        CHECK(c.LoadAndWrite(file));
        CHECK(c.GetBool("patches", "measure"));
        CHECK(c.GetDouble("measure", "pause_gap") == 2.5);
        CHECK(c.GetInt("music_parallel", "workers") == 4);
        const std::string after = ReadText(file);
        CHECK(after.contains("measure = yes\n"));
        CHECK(after.contains("music_parallel.verify = 0\n; threads\nmusic_parallel.workers = 4\n"));
        // Loading again writes nothing new: the layout is stable.
        Config again;
        DeclareTestSettings(again, true);
        CHECK(again.LoadAndWrite(file));
        CHECK(ReadText(file) == after);
    }
    // The 0.1 layout ([patches] repeated, one section per patch's options) moves over with its values; a setting this
    // version does not know is kept as a comment.
    {
        std::ofstream(file, std::ios::trunc) << "[general]\nenabled = 1\n[patches]\nmeasure = 1\n[measure]\npause_gap = 3\n"
                                                "[patches]\nmusic_parallel = 0\n[music_parallel]\nverify = 1\n"
                                                "[patches]\nold_patch = 1\n";
        Config c;
        DeclareTestSettings(c, false);
        CHECK(c.LoadAndWrite(file));
        CHECK(c.GetBool("patches", "measure") && c.GetDouble("measure", "pause_gap") == 3.0);
        CHECK(!c.GetBool("patches", "music_parallel") && c.GetBool("music_parallel", "verify"));
        const std::string text = ReadText(file);
        CHECK(text.contains("music_parallel = 0\n") && text.contains("measure.pause_gap = 3\n"));
        CHECK(text.contains("; [patches] old_patch = 1\n"));
        CHECK(!text.contains("[patches]\n"));
    }
    // A patch that moves to another topic keeps the user's value.
    {
        std::ofstream(file, std::ios::trunc) << "[performance]\nmusic_parallel = 0\n";
        Config c;
        DeclareTestSettings(c, false);
        CHECK(c.LoadAndWrite(file));
        CHECK(!c.GetBool("patches", "music_parallel"));
        CHECK(!ReadText(file).contains("[performance]"));
    }
    fs::remove(file);
}

// The rule for simulation patches: single player by their own switch; multiplayer only with multiplayer = 1, their
// multiplayer switch and a passed handshake; never outside a game.
static void TestSessionGates() {
    using session::GateOpen;
    using K = session::Kind;
    for (bool single : {false, true})
        for (bool agreed : {false, true})
            for (bool hs : {false, true}) {
                CHECK(GateOpen(K::None, single, agreed, hs) == false);
                CHECK(GateOpen(K::Single, single, agreed, hs) == single);
                CHECK(GateOpen(K::Multi, single, agreed, hs) == (agreed && hs));
            }
    // The fingerprint names the version and the switches of the gates.
    const std::string none = session::Fingerprint();
    CHECK(none == "+eu4cp-" EU4CP_VERSION "-0");
    session::AddGate("tradition_refresh", true, false);
    CHECK(session::Fingerprint() == none); // on in single player only
    session::AddGate("monthly_skip_dead_tags", false, true);
    CHECK(session::Fingerprint() != none);

    // A refused join: about the patch only if the game itself is the same.
    using session::CompareVersions;
    const session::GameVersion plain{"EU4 v1.37.5", "491d", "abc"}, a{"EU4 v1.37.5", "491d", "abc+eu4cp-0.1.0-02df"},
        b{"EU4 v1.37.5", "491d", "abc+eu4cp-0.1.0-0013"}, newer{"EU4 v1.37.5", "491d", "abc+eu4cp-0.2.0-beta-02df"},
        modded{"EU4 v1.37.5", "0000", "abc+eu4cp-0.1.0-02df"}, otherExe{"EU4 v1.37.5", "491d", "abd+eu4cp-0.1.0-02df"};
    const auto settings = CompareVersions(a, b);
    CHECK(settings && settings->hostCode == "02df" && settings->ownCode == "0013" && settings->hostVersion == "0.1.0");
    const auto withoutHost = CompareVersions(plain, a), withoutUs = CompareVersions(a, plain);
    CHECK(withoutHost && withoutHost->hostCode.empty() && withoutHost->ownCode == "02df");
    CHECK(withoutUs && withoutUs->ownCode.empty() && withoutUs->hostCode == "02df");
    const auto version = CompareVersions(newer, a);
    CHECK(version && version->hostVersion == "0.2.0-beta" && version->hostCode == "02df");
    CHECK(!CompareVersions(a, a) && !CompareVersions(plain, plain));
    CHECK(!CompareVersions(modded, b) && !CompareVersions(otherExe, b));
    CHECK(!session::TakeRefusal());
    if (settings)
        session::SetRefusal(*settings);
    CHECK(session::TakeRefusal() && !session::TakeRefusal());

    // A multiplayer game started with multiplayer = 1 and the handshake done opens the multiplayer gates (and logs the
    // fingerprint: this used to take the session lock twice and hang).
    session::Gate* gate = session::AddGate("test_gate", false, true);
    CHECK(session::AgreeOnSwitches().empty() && !session::HandshakeOk()); // multiplayer = 0
    session::SetMultiplayerMode(true);
    session::StartGame(true);
    CHECK(!gate->active.load()); // the session was made before the switch
    session::EndGame();
    CHECK(session::Current() == K::None && !gate->active.load());
    CHECK(session::AgreeOnSwitches() == session::Fingerprint() && session::HandshakeOk());
    session::StartGame(true);
    CHECK(gate->active.load() && session::Current() == K::Multi);

    // Changed during a multiplayer game: that game, and whoever joins it later, keeps what it was made with.
    const std::string before = session::AgreeOnSwitches();
    session::SetGate(gate, true, false);
    session::SetMultiplayerMode(false);
    CHECK(gate->active.load() && session::AgreeOnSwitches() == before && session::HandshakeOk());
    session::EndGame();
    CHECK(session::AgreeOnSwitches().empty() && !session::HandshakeOk());
    session::StartGame(true);
    CHECK(!gate->active.load());

    // In single player a change acts at once.
    session::StartGame(false);
    CHECK(gate->active.load() && session::Current() == K::Single);
    session::SetGate(gate, false, false);
    CHECK(!gate->active.load());
    session::SetGate(gate, true, true);
    CHECK(gate->active.load());
}

// A function the hook test detours. noinline + an observable side effect so the call is not folded away.
static volatile int g_sink = 0;
static __attribute__((noinline)) int HookTarget(int x) {
    g_sink = x;
    return x * 2 + g_sink - x;
}
static int (*g_hookOriginal)(int) = nullptr;
static int HookDetour(int x) {
    return g_hookOriginal(x) + 1000;
}

static void TestHook() {
    int (*volatile call)(int) = &HookTarget; // call through a pointer the compiler cannot see through
    CHECK(call(5) == 10);
    auto* hooks = new HookSet(); // installed hooks live for the process, like in the game
    CHECK(hooks->Add(reinterpret_cast<void*>(&HookTarget), &HookDetour, &g_hookOriginal, "HookTarget"));
    CHECK(hooks->Install());
    CHECK(call(5) == 1010);
    CHECK(g_hookOriginal(5) == 10);

    // A function shorter than the jump is refused unless padding follows it: ret; mov eax, ...
    alignas(16) static unsigned char tooShort[] = {0xC3, 0xB8, 1, 0, 0, 0, 0xC3};
    alignas(16) static unsigned char padded[]   = {0xC3, 0x90, 0x90, 0xCC, 0xCC, 0xC3};
    void* original                              = nullptr;
    CHECK(!HookSet().AddRaw(tooShort, reinterpret_cast<void*>(&HookDetour), &original, "too short"));
    CHECK(HookSet().AddRaw(padded, reinterpret_cast<void*>(&HookDetour), &original, "padded") && original);

    HookSet missing;
    CHECK(!missing.AddRaw(nullptr, reinterpret_cast<void*>(&HookDetour), reinterpret_cast<void**>(&g_hookOriginal), "null"));
    CHECK(!missing.Install());
}

static void TestGameBinary(const fs::path& gameDir) {
    const fs::path exe = gameDir / "eu4";
    if (!fs::exists(exe)) {
        std::printf("skip: no %s\n", exe.c_str());
        return;
    }
    // Every Linux symbol of the binding table must exist in the shipped executable.
    std::vector<std::string_view> wanted;
    size_t none = 0; // ids the table marks as having no Linux symbol, each with its reason
#define EU4CP_LINUX_FN(id, mangled) wanted.emplace_back(mangled);
#define EU4CP_LINUX_VAR(id, mangled) wanted.emplace_back(mangled);
#define EU4CP_LINUX_NONE(id) ++none;
#include "game/linux/LinuxSymbols.inc"
#undef EU4CP_LINUX_FN
#undef EU4CP_LINUX_VAR
#undef EU4CP_LINUX_NONE
    CHECK(wanted.size() + none == size_t(GameFn::Count) + size_t(GameVar::Count));
    std::unordered_map<std::string, platform::linux_elf::Symbol> found;
    std::string error;
    CHECK(platform::linux_elf::FindSymbols(exe, wanted, found, error));
    for (auto name : wanted) {
        const bool ok = found.contains(std::string(name)) && found[std::string(name)].value != 0;
        if (!ok)
            std::fprintf(stderr, "missing symbol %.*s\n", int(name.size()), name.data());
        CHECK(ok);
    }
    if (found.contains("_ZN10CGameState11DailyUpdateEv")) {
        CHECK(found["_ZN10CGameState11DailyUpdateEv"].value == 0x13d9e04);
        CHECK(found["_ZN10CGameState11DailyUpdateEv"].isFunction);
    }
    if (found.contains("gGameSpeedRenderInterval")) {
        CHECK(!found["gGameSpeedRenderInterval"].isFunction);
        CHECK(found["gGameSpeedRenderInterval"].size == GameVarSize(GameVar::gGameSpeedRenderInterval));
    }

    // The shipped executable is a known build, and the hash cache gives the same answer on the second run.
    const fs::path cache = fs::temp_directory_path() / "eu4cp_test.cache";
    fs::remove(cache);
    const BuildCheck first = IdentifyBuild(exe, cache, "linux");
    CHECK(first.known.has_value());
    CHECK(fs::exists(cache));
    const BuildCheck second = IdentifyBuild(exe, cache, "linux");
    CHECK(second.sha256 == first.sha256 && second.known.has_value());
    CHECK(!IdentifyBuild(exe, cache, "windows").known.has_value());
    fs::remove(cache);
}

// The settings window's translations: English has a name and a tooltip for every switch and a heading for every
// topic; every other language has the same keys as English (missing ones are listed), and every file starts with
// the UTF-8 byte-order mark the game needs.
static std::map<std::string, std::string> ReadLocalisation(const fs::path& file, std::string* language) {
    std::map<std::string, std::string> keys;
    const std::string text = ReadText(file);
    CHECK(text.rfind("\xEF\xBB\xBF", 0) == 0);
    std::istringstream in(text.substr(text.starts_with("\xEF\xBB\xBF") ? 3 : 0));
    std::string line;
    while (std::getline(in, line)) {
        const size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line[start] == '#')
            continue;
        const size_t colon = line.find(':', start);
        if (colon == std::string::npos)
            continue;
        if (start == 0) {
            *language = line.substr(0, colon);
            continue;
        }
        keys[line.substr(start, colon - start)] = line.substr(colon + 1);
    }
    return keys;
}

static void TestTranslations() {
    const fs::path dir = fs::path(EU4CP_SOURCE_DIR) / "localisation";
    std::string language;
    const auto english = ReadLocalisation(dir / "eu4cp_l_english.yml", &language);
    CHECK(language == "l_english");
    std::vector<std::string> wanted = {"EU4CP_NAME_multiplayer_enabled", "EU4CP_TIP_multiplayer_enabled"};
    for (const char* topic : {"performance", "startup", "saves", "interface", "diagnostics", "multiplayer", "fixes", "gameplay"})
        wanted.push_back(std::string("EU4CP_HEAD_") + topic);
    for (const PatchDef& p : AllPatches()) {
        wanted.push_back(std::string("EU4CP_NAME_") + p.key);
        wanted.push_back(std::string("EU4CP_TIP_") + p.key);
    }
    for (const std::string& key : wanted)
        if (!english.contains(key)) {
            std::printf("FAIL: eu4cp_l_english.yml has no %s\n", key.c_str());
            ++g_failures;
        }
    for (const auto& entry : fs::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".yml" || name == "eu4cp_l_english.yml")
            continue;
        std::string lang;
        const auto other = ReadLocalisation(entry.path(), &lang);
        CHECK("eu4cp_l_" + lang.substr(2) + ".yml" == name);
        for (const auto& [key, value] : english)
            if (!other.contains(key)) {
                std::printf("FAIL: %s has no %s\n", name.c_str(), key.c_str());
                ++g_failures;
            }
    }
}

static void WriteText(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

// The companion mod: which launcher states switch the patch off, and the version it names.
static void TestCompanionMod() {
    using namespace companion;
    CHECK(Older("0.1.0", "0.1.1") && Older("0.9.9", "0.10.0") && Older("1", "1.0.1"));
    CHECK(!Older("0.1.0", "0.1.0") && !Older("0.2.0", "0.1.9") && !Older("1.0", "1.0.0"));
    CHECK(!Older("0.1.0", "") && !Older("0.1.0", "new") && !Older("0.1.0", "1.2.3.4") && !Older("0.1.0", "1.2.") &&
          !Older("0.1.0", "-1"));
    CHECK((EnabledMods(R"({"disabled_dlcs":["a"],"enabled_mods":["mod/ugc_1.mod","mod\/b \"c\".mod"]})") ==
           std::vector<std::string>{"mod/ugc_1.mod", "mod/b \"c\".mod"}));
    CHECK(EnabledMods(R"({"enabled_mods":[],"disabled_dlcs":["dlc/a.dlc"]})").empty());
    CHECK(EnabledMods("").empty() && EnabledMods(R"({"enabled_mods":["cut off)").size() == 1);

    const fs::path user = fs::temp_directory_path() / "eu4cp_test_mod \xC3\xA6", data = user / "eu4cp";
    fs::remove_all(user);
    fs::create_directories(data);
    const auto look = [&](const std::vector<std::string>& args = {}) {
        return Look(user, args, data);
    };
    const auto enable = [&](const std::string& list) {
        WriteText(user / "dlc_load.json", "{\"enabled_mods\":[" + list + "]}");
    };
    const fs::path mod = user / "workshop" / "42";
    WriteText(mod / "eu4cp/release.txt", "# newest\r\nversion = 1.2.3\r\n");
    WriteText(user / "mod/ugc_42.mod", "name=\"EU4 Community Patch\"\npath=\"" + mod.generic_string() + "\"\n");
    WriteText(user / "mod/other.mod", "name=\"other\"\npath=\"mod/other\"\n");
    fs::create_directories(user / "mod/other");

    CHECK(!SwitchedOff(look())); // no launcher file at all, never seen
    enable("\"mod/other.mod\"");
    CHECK(!look().seen); // other mods do not count
    enable("\"mod/other.mod\",\"mod/ugc_42.mod\"");
    CHECK(look().enabled && look().newest == "1.2.3" && !SwitchedOff(look()));
    enable("\"mod/other.mod\"");
    CHECK(SwitchedOff(look())); // seen before, now disabled
    CHECK(look({"-mod=mod/ugc_42.mod"}).enabled);
    enable("\"mod/ugc_42.mod\"");
    fs::remove_all(mod); // Steam is updating it: still enabled, no version known
    CHECK(look().enabled && look().newest.empty());
    fs::remove(user / "dlc_load.json");
    CHECK(SwitchedOff(look()));
    fs::remove(data / "companion_mod.txt"); // forgotten
    CHECK(!SwitchedOff(look()));
    WriteText(user / "mod/eu4cp/eu4cp/release.txt", "version = 2.0\n"); // installed by hand, path relative to the user folder
    WriteText(user / "mod/eu4cp.mod", "path=\"mod/eu4cp\"\n");
    enable("\"mod/eu4cp.mod\"");
    CHECK(look().enabled && look().newest == "2.0");
    CHECK(!WriteCover(look(), data / "cover") && !WriteCover(Mod{}, data / "cover")); // no notice to hide
    WriteText(user / "mod/eu4cp/interface/00_eu4cp_not_running.gui", "notice");
    CHECK(WriteCover(look(), data / "cover"));
    CHECK(ReadText(data / "cover/interface/00_eu4cp_not_running.gui") == "guiTypes = {\n}\n");
    fs::remove_all(user);

    // The mod in the source names this version.
    const fs::path source = fs::path(EU4CP_SOURCE_DIR) / "mod";
    CHECK(ReadText(source / "eu4cp/release.txt") == std::string("version = ") + EU4CP_VERSION + "\n");
    CHECK(DescriptorValue(ReadText(source / "descriptor.mod"), "version") == EU4CP_VERSION);
    CHECK(fs::exists(source / "interface/00_eu4cp_not_running.gui")); // the name WriteCover knows
}

// An update the companion mod carries: offered only complete and of the right version, installed all or nothing.
static void TestUpdate() {
    using namespace update;
    const fs::path base = fs::temp_directory_path() / "eu4cp_test_update", mod = base / "mod", target = base / "game";
    const fs::path from = mod / "eu4cp/linux";
    fs::remove_all(base);
    // RFC 8032's first test key: as openssl signs, so does Monocypher.
    uint8_t secret[64],
        seed[32] = {0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
                    0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60};
    std::vector<Key> keys(2); // the first one never signs anything
    keys[0].fill(9);
    crypto_ed25519_key_pair(secret, keys[1].data(), seed);
    CHECK(keys[1][0] == 0xd7 && keys[1][31] == 0x1a);
    const auto sign = [&] {
        const std::string text = ReadText(mod / "eu4cp/SHA256SUMS");
        std::string signature(64, '\0');
        crypto_ed25519_sign(reinterpret_cast<uint8_t*>(signature.data()),
                            secret,
                            reinterpret_cast<const uint8_t*>(text.data()),
                            text.size());
        WriteText(mod / "eu4cp/SHA256SUMS.sig", signature);
    };
    const auto list = [&](const std::vector<std::string>& names, const std::string& extra = {}) {
        std::string text;
        for (const auto& name : names)
            text += Sha256File(from / name).value_or(std::string(64, '0')) + "  linux/" + name + "\n";
        WriteText(mod / "eu4cp/SHA256SUMS", text + extra);
        sign();
    };
    const auto find = [&](const char* platform, const char* version) {
        return Find(mod, platform, version, keys);
    };
    CHECK(!find("linux", "0.2.0")); // the mod carries nothing
    const std::vector<std::string> names = {"libeu4cp.so", "libpops_api.so", "eu4cp_version.txt", "eu4cp_localisation/a.yml"};
    WriteText(from / names[0], "new library");
    WriteText(from / names[1], "new loader");
    WriteText(from / names[2], "0.2.0\n");
    WriteText(from / names[3], "new text");
    list(names);
    CHECK(find("linux", "0.2.0").value_or(Package{}).files.size() == 4);
    CHECK(!find("windows", "0.2.0"));
    CHECK(!find("linux", "0.3.0")); // release.txt is ahead of the files
    WriteText(from / names[0], "half a libr");
    CHECK(!find("linux", "0.2.0")); // still being downloaded
    WriteText(from / names[0], "new library");
    for (const char* bad : {"../x", "/etc/x", "a/../x", ".x", "a//b", "C:x", "a/"}) {
        list(names, std::string(64, '0') + "  " + bad + "\n");
        CHECK(!find("linux", "0.2.0"));
    }
    list(names, std::string(64, '0') + "  windows/version.dll\n"); // the other platform's files are not looked at
    CHECK(find("linux", "0.2.0") && !find("windows", "0.2.0"));

    // Only with the author's signature, and of exactly this list.
    CHECK(!Find(mod, "linux", "0.2.0", std::span(keys).first(1)) && !Find(mod, "linux", "0.2.0", {}));
    const std::string text = ReadText(mod / "eu4cp/SHA256SUMS"), signature = ReadText(mod / "eu4cp/SHA256SUMS.sig");
    WriteText(mod / "eu4cp/SHA256SUMS", text + "\n");
    CHECK(!find("linux", "0.2.0"));
    WriteText(mod / "eu4cp/SHA256SUMS", text);
    for (const std::string& bad : {std::string(), std::string(64, '\0'), signature.substr(1), signature + "x"}) {
        WriteText(mod / "eu4cp/SHA256SUMS.sig", bad);
        CHECK(!find("linux", "0.2.0"));
    }
    fs::remove(mod / "eu4cp/SHA256SUMS.sig");
    CHECK(!find("linux", "0.2.0"));

    list(names);
    const Package package = find("linux", "0.2.0").value_or(Package{});

    std::string error;
    WriteText(target / names[0], "old library");
    WriteText(target / names[1], "the game's own"); // no installed loader here: this name is the game's
    WriteText(target / names[2], "0.1.0\n");
    CHECK(Install(package, target, error) && error.empty());
    CHECK(ReadText(target / names[0]) == "new library" && ReadText(target / names[2]) == "0.2.0\n");
    CHECK(ReadText(target / names[3]) == "new text" && ReadText(target / names[1]) == "the game's own");
    size_t files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(target))
        files += entry.is_regular_file() ? 1 : 0;
    CHECK(files == 4); // nothing left beside them

    fs::create_symlink("../../libpops_api.so", target / "libpops_api_game.so"); // as install.sh does
    WriteText(target / names[0], "old library");
    WriteText(target / names[1], "old loader");
    CHECK(Install(package, target, error) && ReadText(target / names[1]) == "new loader");

    // Something in the way of the last file, the library: everything is put back.
    WriteText(target / names[2], "0.1.0\n");
    WriteText(target / names[3], "old text");
    fs::remove(target / names[0]);
    WriteText(target / names[0] / "in the way", "x");
    WriteText(target / (names[0] + ".eu4cp-old") / "in the way", "x");
    CHECK(!Install(package, target, error) && !error.empty());
    CHECK(ReadText(target / names[2]) == "0.1.0\n" && ReadText(target / names[3]) == "old text");
    CHECK(ReadText(target / names[0] / "in the way") == "x");
    fs::remove_all(base);
}

// A patch another one needs (PatchDef::needsPatch) comes earlier in the list: the runtime installs in list order.
static void TestIcons() {
    for (const char* name : {"eu4cp_menu_icon", "eu4cp_update_icon"}) {
        std::ifstream in(fs::path(EU4CP_SOURCE_DIR) / "gfx" / (std::string(name) + ".svg"));
        const std::string svg((std::istreambuf_iterator<char>(in)), {});
        const std::string tga = SvgToTga(svg, 36);
        CHECK(tga.size() == 18 + 36 * 36 * 4);
        if (tga.size() != 18 + 36 * 36 * 4)
            continue;
        CHECK(tga[2] == 2 && tga[12] == 36 && tga[14] == 36 && tga[16] == 32);
        CHECK(tga[18 + 3] == 0);                                // the corner is transparent
        CHECK(uint8_t(tga[18 + (36 * 8 + 12) * 4 + 3]) == 255); // the disc is not
    }
    const std::string red =
        SvgToTga(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 2 2"><path d="M0 0H2V2H0Z" fill="#f00"/></svg>)", 300);
    CHECK(red.size() == 18 + 300 * 300 * 4 && red.substr(12, 4) == std::string("\x2c\x01\x2c\x01", 4));
    CHECK(red.substr(18 + 400, 4) == std::string("\x00\x00\xff\xff", 4)); // blue, green, red, opaque
    CHECK(SvgToTga("not a picture", 36).empty() && SvgToTga("", 36).empty() && SvgToTga("<svg></svg>", 36).empty());
}
// A font of 8 x 8 pixels with two letters: a solid 4 x 4 square at (1, 1) and a space.
static void TestGuiScale() {
    CHECK(SuggestedGuiScale(1920, 1080) == 1000 && SuggestedGuiScale(1366, 768) == 1000);
    CHECK(SuggestedGuiScale(2560, 1440) == 1300 && SuggestedGuiScale(3840, 2160) == 2000);
    CHECK(SuggestedGuiScale(3440, 1440) == 1300 && SuggestedGuiScale(3200, 1800) == 1600);
    CHECK(SuggestedGuiScale(2560, 1080) == 1000 && SuggestedGuiScale(1440, 2560) == 1000);
    // With a mod whose buttons are 179 x 37 instead of 149 x 31.
    const auto dds = [](char width, char height) {
        return std::string("DDS \x7c\0\0\0\7\x10\0\0", 12) + height + std::string(3, '\0') + width + std::string(3, '\0');
    };
    CHECK(ButtonEnlargement(dds('\xb3', '\x25')) == 1200 && ButtonEnlargement(dds('\x95', '\x1f')) == 1000);
    CHECK(ButtonEnlargement(dds('\xb3', '\x1f')) == 1000 && ButtonEnlargement(dds('\x50', '\x10')) == 1000);
    CHECK(ButtonEnlargement("") == 1000 && ButtonEnlargement("DDS ") == 1000);
    CHECK(SuggestedGuiScale(2560, 1440, 1200) == 1000 && SuggestedGuiScale(3200, 1800, 1200) == 1300);
    CHECK(SuggestedGuiScale(3840, 2160, 1200) == 1600 && SuggestedGuiScale(1920, 1080, 1200) == 1000);
}

static void TestFontSheet() {
    const std::string fnt = "info face=\"Test\" size=6\r\n"
                            "common lineHeight=6 base=5 scaleW=8 scaleH=8 pages=1\r\n"
                            "char id=32   x=0  y=0  width=0  height=0  xoffset=0   yoffset=6  xadvance=2  page=0\r\n"
                            "char id=65   x=1  y=1  width=4  height=4  xoffset=-1  yoffset=2  xadvance=5  page=0\r\n"
                            "kernings count=1\r\nkerning first=65  second=32  amount=-1\r\n";
    CHECK(FontLineHeight(fnt) == 6 && FontLineHeight("nothing") == 0);
    std::vector<uint8_t> alpha(64);
    for (size_t y = 1; y < 5; ++y)
        for (size_t x = 1; x < 5; ++x)
            alpha[y * 8 + x] = 255;

    // The same picture in the formats the game's and mods' fonts use, white letters.
    std::string bgra;
    for (const uint8_t a : alpha)
        bgra += std::string("\xff\xff\xff", 3) + char(a);
    std::string tga(18, '\0');
    tga[2] = 2, tga[12] = tga[14] = 8, tga[16] = 32, tga[17] = 0x28;
    std::string packed = tga;
    packed[2]          = 10;
    std::string dds(128, '\0');
    dds.replace(0, 4, "DDS ");
    dds[12] = dds[16] = 8;
    std::string dxt3  = dds;
    dds[80] = 0x41, dds[88] = 32, dds[94] = char(0xff);
    dxt3[80] = 4;
    dxt3.replace(84, 4, "DXT3");
    for (int by = 0; by < 2; ++by)
        for (int bx = 0; bx < 2; ++bx) {
            for (int i = 0; i < 16; i += 2) {
                const auto at = [&](int k) {
                    return alpha[size_t(by * 4 + k / 4) * 8 + size_t(bx * 4 + k % 4)];
                };
                dxt3 += char((at(i) ? 0x0f : 0) | (at(i + 1) ? 0xf0 : 0));
            }
            dxt3 += std::string("\xff\xff\xff\xff\0\0\0\0", 8);
        }
    for (int y = 0; y < 8; ++y) { // a literal packet of 1 and a repeated one of 7 in empty rows, else 8 literals
        const std::string row = bgra.substr(size_t(y) * 32, 32);
        packed += y == 0 ? std::string(1, '\0') + row.substr(0, 4) + char(0x86) + row.substr(4, 4) : char(7) + row;
    }
    const auto larger = EnlargeFont(fnt, tga + bgra, 2);
    CHECK(larger.has_value());
    if (!larger)
        return;
    for (const std::string& other : {packed, dds + bgra, dxt3}) {
        const auto same = EnlargeFont(fnt, other, 2);
        CHECK(same && same->tga == larger->tga && same->fnt == larger->fnt);
    }
    // Every size twice as large, with a margin of one old pixel around the letter; the base as it was.
    CHECK(larger->fnt.contains("common lineHeight=12 base=5 scaleW=256 scaleH=256 "));
    CHECK(larger->fnt.contains("id=65 x=2 y=1 width=12 height=12 xoffset=-4 yoffset=2 xadvance=10 page=0\n"));
    CHECK(larger->fnt.contains("id=32 x=1 y=1 width=0 height=0 ") && larger->fnt.contains("xadvance=4 page=0\n"));
    CHECK(larger->fnt.ends_with("kerning first=65 second=32 amount=-2\n"));
    const auto alphaAt = [&](size_t x, size_t y) {
        return uint8_t(larger->tga[18 + (y * 256 + x) * 4 + 3]);
    };
    CHECK(larger->tga.size() == 18 + 256 * 256 * 4);
    CHECK(alphaAt(8, 7) == 255 && alphaAt(2, 1) == 0 && alphaAt(13, 12) == 0 && alphaAt(200, 200) == 0);
    // Sharp: the first pixel outside the square is nearly empty, the first inside nearly solid.
    CHECK(alphaAt(3, 7) < 40 && alphaAt(4, 7) > 215);

    CHECK(!EnlargeFont(fnt, "no picture", 2) && !EnlargeFont(fnt, "", 2) && !EnlargeFont("", tga + bgra, 2));
    CHECK(!EnlargeFont(fnt, tga + bgra.substr(0, 100), 2) && !EnlargeFont(fnt, dxt3.substr(0, 150), 2));
    CHECK(!EnlargeFont("common lineHeight=6 base=5\nchar id=65 x=6 y=1 width=4 height=4\n", tga + bgra, 2)); // outside
}
// Letters drawn anew: a font of solid blocks, 6 wide and 8 high, every letter 8 on.
static void TestRedrawFont() {
    std::string tga(18, '\0');
    tga[2]  = 2; // plain
    tga[12] = tga[14] = 16;
    tga[16]           = 32;
    tga[17]           = 0x28;
    tga.append(size_t(16) * 16 * 4, '\xFF');
    const auto fnt = [](const std::string& face, int from, int to) {
        std::string text =
            "info face=\"" + face + "\" size=16 bold=0\ncommon lineHeight=16 base=11 scaleW=16 scaleH=16 pages=1\n";
        for (int id = from; id <= to; ++id)
            text += "char id=" + std::to_string(id) + " x=0 y=0 width=6 height=8 xoffset=1 yoffset=3 xadvance=8 page=0\n";
        return text;
    };
    const auto sizeOf = [](const FontFiles& font, char letter, const std::string& key) {
        const std::string text = font.fnt.substr(font.fnt.find("char id=" + std::to_string(int(letter)) + " "));
        return std::strtol(text.c_str() + text.find(" " + key + "=") + key.size() + 2, nullptr, 10);
    };
    const std::string english = fnt("Adobe Garamond Pro", 32, 126);
    for (const Typeface& typeface : Typefaces()) {
        const int times = typeface.key == "noto_serif" ? 1 : 2;
        const auto font = RedrawFont(english, tga, times, typeface);
        CHECK(font.has_value());
        if (!font)
            return;
        CHECK(font->fnt.contains("common lineHeight=" + std::to_string(16 * times) + " base=11 "));
        // Real letters now, about as wide as the old ones together, on their baseline (11).
        CHECK(sizeOf(*font, 'i', "xadvance") < 8 * times && sizeOf(*font, 'm', "xadvance") > 8 * times);
        CHECK(std::abs(sizeOf(*font, 'n', "xadvance") - 8 * times) <= 3 * times);
        CHECK(std::abs(sizeOf(*font, 'H', "yoffset") + sizeOf(*font, 'H', "height") - 1 - 11 * times) <= 1);
        CHECK(sizeOf(*font, 'p', "yoffset") + sizeOf(*font, 'p', "height") > 12 * times); // below the line
        CHECK(sizeOf(*font, ' ', "width") == 0 && sizeOf(*font, ' ', "xadvance") > 0);
    }
    // Another typeface, too few letters, and another alphabet in place of the accented letters stay.
    const auto typefaces       = Typefaces();
    const Typeface& first      = typefaces.front();
    const std::string gothic   = fnt("Century Gothic", 32, 126);
    const std::string digits   = fnt("Garamond", 48, 57);
    const std::string cyrillic = fnt("Garamond", 32, 255);
    CHECK(!RedrawFont(gothic, tga, 2, first) && !RedrawFont(digits, tga, 2, first));
    CHECK(!RedrawFont(cyrillic, tga, 2, first) && EnlargeFont(cyrillic, tga, 2));
}

static void TestNeededPatches() {
    const auto all = AllPatches();
    for (size_t i = 0; i < all.size(); ++i) {
        if (!all[i].needsPatch)
            continue;
        bool earlier = false;
        for (size_t j = 0; j < i; ++j)
            earlier = earlier || std::string_view(all[j].key) == all[i].needsPatch;
        if (!earlier) {
            std::printf("FAIL: %s needs %s, which is not earlier in AllPatches()\n", all[i].key, all[i].needsPatch);
            ++g_failures;
        }
    }
}

static void TestSettingsCode() {
    using Switches  = std::set<std::string>; // "section.key" of what is on
    const auto isOn = [](const Switches& on) {
        return [&on](const std::string& section, const std::string& key) {
            return on.contains(section + "." + key);
        };
    };
    using Parser    = std::optional<std::vector<SettingValue>> (*)(std::string_view);
    const auto read = [](Parser parse, const std::string& text) -> std::optional<Switches> {
        const auto values = parse(text);
        if (!values)
            return std::nullopt;
        Switches on;
        for (const SettingValue& v : *values)
            if (v.value == "1")
                on.insert(v.section + "." + v.key);
        return on;
    };
    const Switches nothing;
    const auto everything = [](const std::string&, const std::string&) {
        return true;
    };
    CHECK(code::Everything(isOn(nothing)) == "0-0" && code::Multiplayer(isOn(nothing)) == "0");
    CHECK(read(&code::ParseEverything, "0-0") == nothing && read(&code::ParseMultiplayer, "0") == nothing);

    // These stay as they are for good: players have written them down.
    CHECK(code::Everything(isOn({"patches.speed5_frame_interval"})) == "10-0");
    CHECK(code::Everything(isOn({"patches.borderless_fullscreen", "multiplayer.enabled"})) == "1-1");
    CHECK(code::Everything(isOn({"patches.measure", "patches.borderless_fullscreen"})) == "80001-0");
    CHECK(code::Multiplayer(isOn({"multiplayer.fix_support_independence_crash"})) == "2");
    CHECK(code::Multiplayer(isOn({"multiplayer.enabled", "multiplayer.tradition_refresh"})) == "11");
    CHECK(code::Everything(everything) == "zzzzz1-1z");
    const auto byDefault = [](const std::string& section, const std::string& key) {
        return std::ranges::any_of(AllPatches(), [&](const PatchDef& p) {
            return key == p.key && p.defaultOn && (section == "patches" || p.bugFix);
        });
    };
    CHECK(code::Everything([&](const std::string& s, const std::string& k) {
              return code::OnlyElsewhere(k) || byDefault(s, k);
          }) == "zgfzz1-2");

    // Every code reads back as what it was made of, also in capitals, with spaces and with zeros in front.
    for (unsigned bits = 0; bits < 64; ++bits) {
        const auto pick = [bits](const std::string& section, const std::string& key) {
            const size_t h = std::hash<std::string>{}(section + key);
            return (h >> (bits % 32) & 1) != 0 && code::Has(section, key);
        };
        const std::string text = code::Everything(pick), multi = code::Multiplayer(pick);
        const auto on = read(&code::ParseEverything, text), multiOn = read(&code::ParseMultiplayer, multi);
        CHECK(on && code::Everything(isOn(*on)) == text && multiOn && code::Multiplayer(isOn(*multiOn)) == multi);
        CHECK(text.ends_with("-" + multi) && read(&code::ParseMultiplayer, text) == multiOn);
        std::string shouted = "00";
        for (const char c : text)
            shouted += std::string(" ") + char(std::toupper(c));
        CHECK(read(&code::ParseEverything, shouted) == on && read(&code::ParseMultiplayer, "00" + multi) == multiOn);
    }
    CHECK(read(&code::ParseEverything, "7zzl-O") == read(&code::ParseEverything, "7zz1-0"));
    CHECK(read(&code::ParseMultiplayer, "Iz") == read(&code::ParseMultiplayer, "1z"));
    for (const char* wrong : {"", "-", "1-", "-1", "u", "1-u", "1-1-1", "zzz", "1zzzzz1-0", "2-0", "zzzzzzzzzzzzzzzzzzzz"})
        CHECK(!code::ParseEverything(wrong) && !code::ParseMultiplayer(wrong));
    CHECK(!code::ParseEverything("7zz1") && !code::ParseEverything("2")); // the start of one, or the other code

    // No patch is forgotten, except the one that shows the code.
    for (const PatchDef& p : AllPatches()) {
        const bool known = code::Has("patches", p.key) == (std::string_view(p.key) != "settings_menu") &&
                           code::Has("multiplayer", p.key) == (p.cls == PatchClass::Simulation);
        if (!known) {
            std::printf("FAIL: %s has no bit in SettingsCode.cpp\n", p.key);
            ++g_failures;
        }
    }
}

// The number after `key` where `name` is defined, for looking into a window's text.
static int NumberAfter(const std::string& text, const std::string& name, const std::string& key) {
    const size_t at = text.find(key, text.find("\"" + name + "\""));
    return at == std::string::npos ? -9999 : static_cast<int>(std::strtol(text.c_str() + at + key.size(), nullptr, 10));
}

static void TestSharpPictures() {
    const std::string shader = R"(Samplers = { MapTexture = { MagFilter = "Point" MipFilter = "None" MinFilter = "Point" } }
VertexShader = { MainCode VertexShader [[ VS_OUTPUT main() { } ]] }
PixelShader = {
	MainCode PixelUp
	[[
		float4 main( VS_OUTPUT v ) : PDX_COLOR { return tex2D( MapTexture, v.vTexCoord ) * tex2D(Mask,v.zw) * mytex2D( A, b ); }
	]]
	MainCode PixelPlain [[ float4 main() : PDX_COLOR { return tex2D; } ]]
}
Effect Up { PixelShader = "PixelUp" })";
    const std::string sharp  = WithSharpPictures(shader);
    CHECK(sharp.contains("return Eu4cpSharpMapTexture( v.vTexCoord ) * Eu4cpSharpMask(v.zw) * mytex2D( A, b ); }"));
    CHECK(sharp.contains("float4 Eu4cpSharpMapTexture( float2 uv )") && sharp.contains("tex2D( Mask, uv - dx )"));
    CHECK(sharp.contains("MagFilter = \"Linear\" MipFilter = \"None\" MinFilter = \"Linear\""));
    // The rest stays as it is, and one shader has each function once.
    CHECK(sharp.contains("[[ VS_OUTPUT main() { } ]]") && sharp.contains("[[ float4 main() : PDX_COLOR { return tex2D; } ]]"));
    CHECK(sharp.ends_with("Effect Up { PixelShader = \"PixelUp\" }"));
    CHECK(sharp.find("float4 Eu4cpSharpMask(") == sharp.rfind("float4 Eu4cpSharpMask("));
    CHECK(WithSharpPictures("PixelShader = { MainCode A [[ return Color; ]] }").empty());
    CHECK(WithSharpPictures("MainCode A [[ tex2D( B, c )").empty()); // cut off
    CHECK(WithSmoothPictures(R"(MagFilter = "Linear" MinFilter = "Point" [[ tex2D( A, b ) ]])") ==
          R"(MagFilter = "Linear" MinFilter = "Linear" [[ tex2D( A, b ) ]])");
    CHECK(WithSmoothPictures(R"(MinFilter = "Linear")").empty());
}

static void TestAccessibilityRow() {
    const auto text = [](const std::string& name, int y) {
        return "instantTextBoxType = { name = \"" + name + "\" position = { x = -68 y = " + std::to_string(y) +
               " } font = \"vic_18\" text = \"\" }\n";
    };
    const auto button = [](const std::string& name) {
        return "guiButtonType = { name = \"" + name + "\" position = { x = 221 y = 118 } tooltipText =\"\" }\n";
    };
    std::string gui = "guiTypes = { windowType = { name = \"settings\" windowType = { name = \"menu_settings_ACCESSIBILITY\"\n"
                      "iconType = { name = \"menu\" position = { x = -218 y = -68 } }\n";
    gui += text("visual_alerts_label", 125) + text("large_fonts_label", 162) + text("text_to_speech_label", 199) +
           text("speech_to_text_label", 239) + text("speech_to_text_shortcut_state_label", 276) +
           text("speech_to_text_shortcut_label", 312) + text("visual_alerts_value", 125) + button("next_visual_alerts_value") +
           button("prev_visual_alerts_value") + "} } }";
    AccessibilityRow row{.name = "font", .label = "FONT", .fonts = {"a", "b"}, .makeRoom = false};
    const std::string third = WithAccessibilityRow(gui, row);
    CHECK(AccessibilityFont(gui) == "vic_18" && AccessibilityFont("guiTypes = { }").empty());
    CHECK(third.contains(R"(name = "font_label" position = { x = -68 y = 199 } font = "vic_18" text = "FONT")"));
    CHECK(third.contains(R"(name = "font_value_1" position = { x = -68 y = 199 } font = "b" text = "")"));
    CHECK(third.contains(R"(name = "next_font" position = { x = 221 y = 192 } tooltipText ="")"));
    CHECK(third.contains(R"(name = "text_to_speech_label" position = { x = -68 y = 199 })"));
    row.makeRoom            = true;
    const std::string seven = WithAccessibilityRow(gui, row);
    CHECK(seven.contains(R"(name = "visual_alerts_label" position = { x = -68 y = 122 })"));
    CHECK(seven.contains(R"(name = "next_visual_alerts_value" position = { x = 221 y = 115 })"));
    CHECK(seven.contains(R"(name = "font_label" position = { x = -68 y = 186 })"));
    CHECK(seven.contains(R"(name = "text_to_speech_label" position = { x = -68 y = 218 })"));
    CHECK(seven.contains(R"(name = "speech_to_text_shortcut_label" position = { x = -68 y = 315 })"));
    CHECK(seven.contains(R"(name = "menu" position = { x = -218 y = -68 })"));
    CHECK(WithAccessibilityRow("guiTypes = { windowType = { name = \"menu_settings_ACCESSIBILITY\" } }", row).empty());
    const std::string gfx = R"(bitmapfonts = { bitmapfont = { name = "vic_18" path = "gfx/fonts/vic_18" color = 1 } })";
    CHECK(FontPath(gfx, "vic_18") == "gfx/fonts/vic_18" && FontPath(gfx, "vic_22").empty());
    CHECK(RenamedFont(gfx, "vic_18", "mine", "p@q") == R"(bitmapfont = { name = "mine" path = "p@q" color = 1 })");
}

static void TestTallWindows() {
    const std::string gui = R"(guiTypes = { # a "comment" with { braces
    windowType = {
        name = "other" size = { x=10 y=20 }
    }
    windowType = {
        name = "w" Orientation = "CENTER"
        position = { x=-50 y=-200 }
        size = { x=100 y=400 }
        iconType = { name = "bg" spriteType = "GFX_bg" position = { x=0 y=0 } }
        guiButtonType = { name = "above" position = { x=5 y=40 } }
        listboxType = { name = "list" position = { x=5 y=100 } size = { x=90 y=200 } }
        guiButtonType = { name = "below" position = { x=5 y=310 } }
        guiButtonType = { name = "middle" Orientation = "CENTER" position = { x=5 y=150 } }
        guiButtonType = { name = "corner" Orientation = "LOWER_LEFT" position = { x=5 y=-30 } }
        windowType = {
            name = "over" position = { x=0 y=50 } size = { x=9 y=9 }
            guiButtonType = { name = "over_below" position = { x=5 y=270 } }
        }
    }
}
positionType = { }
)";
    const TallWindow window{.name = "w", .list = "list", .second = "", .keepFree = 100};
    CHECK(!PlanTallWindow(gui, window, 520)); // hardly any room
    CHECK(!PlanTallWindow(gui, {.name = "none", .list = "list", .keepFree = 100}, 1000));
    CHECK(!PlanTallWindow(gui, {.name = "w", .list = "none", .second = "", .keepFree = 100}, 1000));
    CHECK(!PlanTallWindow("windowType = { name = \"w", window, 1000)); // cut off

    const auto plan = PlanTallWindow(gui, window, 750); // 250 rows to spare: steps of 8
    CHECK(plan && plan->growths.size() == 1 && plan->growths[0].by == 248 && plan->growths[0].bottom == 300);
    CHECK(plan && plan->backgrounds.size() == 1 && plan->backgrounds[0].sprite == "GFX_bg");
    // Nobody has to name a window's list. It grows as far as its background leaves room on the screen.
    auto found = FindTallWindows(gui);
    CHECK(found.size() == 1 && found[0].name == "w" && found[0].list == "list");
    CHECK(FindTallWindows("guiTypes = { windowType = { name = \"w\" Orientation = \"CENTER\" size = { x=9 y=400 } } }").empty());
    std::string narrow = gui;
    narrow.replace(narrow.find("x=90 y=200"), 4, "x=30");
    CHECK(FindTallWindows(narrow).empty());
    if (!plan || found.empty())
        return;
    CHECK(!Fit(gui, found[0], *plan, {0}, 1000) && !Fit(gui, found[0], *plan, {250}, 1000)); // not behind the whole list
    CHECK(Fit(gui, found[0], *plan, {400}, 1000));
    const auto fitted = PlanTallWindow(gui, found[0], 1000);
    CHECK(fitted && fitted->growths[0].by == 400); // 420 between the bars, but not more than twice its height
    std::string hanging = gui;
    hanging.replace(hanging.find("y=-30"), 5, "y=-300");
    CHECK(!Fit(hanging, found[0], *plan, {400}, 1000));
    const std::string tall = GrowWindow(gui, window, *plan, {"GFX_tall"});
    CHECK(tall.contains("spriteType = \"GFX_tall\"") && !tall.contains("GFX_bg"));
    CHECK(tall.contains("name = \"other\" size = { x=10 y=20 }"));
    CHECK(tall.contains("position = { x=-50 y=-324 }") && tall.contains("size = { x=100 y=648 }"));
    CHECK(tall.contains("position = { x=5 y=100 } size = { x=90 y=448 }"));
    CHECK(NumberAfter(tall, "above", "y=") == 40 && NumberAfter(tall, "below", "y=") == 558);
    CHECK(NumberAfter(tall, "middle", "y=") == 274); // 648 / 2 + 274 = 400 / 2 + 150 + 248
    CHECK(NumberAfter(tall, "corner", "y=") == -30);
    CHECK(NumberAfter(tall, "over", "y=") == 50 && NumberAfter(tall, "over_below", "y=") == 518);

    const std::string gfx = "spriteTypes = { spriteType = { name = \"GFX_bg\" texturefile = \"gfx//a.tga\" noOfFrames = 1 } }";
    const auto sprite     = FindSprite(gfx, "GFX_bg");
    CHECK(sprite && sprite->file == "gfx//a.tga" && !FindSprite(gfx, "GFX_b"));
    CHECK(sprite &&
          RenamedSprite(*sprite, "GFX_c", "b.tga") == "spriteType = { name = \"GFX_c\" texturefile = \"b.tga\" noOfFrames = 1 }");

    CHECK(WithPicture(gfx, "GFX_bg", "b.tga").contains("texturefile = \"b.tga\" noOfFrames") &&
          WithPicture(gfx, "x", "b") == gfx);
    CHECK(SpriteOfElement(gui, "bg").empty()); // inside a window: only elements of their own
    const std::string chart = "guiTypes = { iconType = { name = \"line\" spriteType = \"GFX_line\" } }";
    CHECK(SpriteOfElement(chart, "line") == "GFX_line" && WithSprite(chart, "line", "GFX_x").contains("\"GFX_x\""));
    CHECK(TallerChart("spriteTypes = { LineChartType = { name = \"GFX_line\" size = { x=6 y=4 } } }", "GFX_line", "GFX_x", 5) ==
          "LineChartType = { name = \"GFX_x\" size = { x=6 y=9 } }");

    // A window that slides in from below the screen stays on its lower edge, and one in the corner grows downwards. A
    // background inside a window inside it counts too.
    const std::string sliding = R"(guiTypes = { windowType = {
        name = "s" Orientation = "LOWER_LEFT"
        position = { x=0 y=30 } show_position = { x=0 y=-400 } size = { x=100 y=400 }
        listboxType = { name = "list" position = { x=5 y=100 } size = { x=90 y=200 } }
        windowType = { name = "in" position = { x=0 y=20 } iconType = { name = "bg" spriteType = "GFX_in" position = { x=0 y=-20 } } }
    } })";
    auto slides               = FindTallWindows(sliding);
    CHECK(slides.size() == 1);
    const auto up = slides.empty() ? std::nullopt : PlanTallWindow(sliding, slides[0], 900);
    CHECK(up && up->backgrounds.size() == 1 && up->backgrounds[0].y == 0);
    if (up) {
        CHECK(Fit(sliding, slides[0], *up, {400}, 700) && slides[0].keepFree == 90); // 210 above it, less the bar
        const std::string higher = GrowWindow(sliding, slides[0], *up, {"GFX_t"});
        CHECK(NumberAfter(higher, "s", "show_position = { x=0 y=") == -400 - up->growths[0].by);
        CHECK(NumberAfter(higher, "s", "y=") == 30 && higher.contains("\"GFX_t\""));
    }

    // A picture with stripes of 6 rows between two borders keeps its borders and its stripes.
    Picture striped(8, 100);
    for (int y = 0; y < striped.height; ++y)
        for (int x = 0; x < striped.width; ++x)
            striped.At(x, y) = y < 10 || y >= 90 ? Pixel{1, 0, 0, 1} : Pixel{0, 0, y % 6 < 3 ? 1.0F : 0.0F, 1};
    const auto grown = GrowPicture(striped, {.top = 10, .bottom = 90, .by = 48});
    CHECK(grown && grown->picture.height == 148 && grown->error < 0.001F);
    const auto astray = GrowPicture(striped, {.top = 10, .bottom = 90, .by = 50}); // not whole stripes
    CHECK(astray && astray->error > 0.01F);
    // Drawing rows out keeps what is above and below them, and the order of what is in them.
    const auto drawn = DrawOutPicture(striped, {.top = 10, .bottom = 90, .by = 80});
    CHECK(drawn && drawn->picture.height == 180 && drawn->picture.At(3, 9) == striped.At(3, 9) &&
          drawn->picture.At(3, 170) == striped.At(3, 90) && drawn->picture.At(3, 169) == striped.At(3, 89));
    if (grown) {
        const Picture& p = grown->picture;
        CHECK(p.At(0, 9) == striped.At(0, 9) && p.At(0, 138) == striped.At(0, 90) && p.At(0, 137) == striped.At(0, 89));
        bool even = true;
        for (int y = 10; y < 132; ++y)
            even = even && p.At(3, y) == p.At(3, y + 6);
        CHECK(even);
        const auto back = ReadPicture(WriteTga(p));
        CHECK(back && back->height == 148 && back->At(2, 20) == p.At(2, 20) && PictureHeight(WriteTga(p)) == 148);
    }
    CHECK(!GrowPicture(striped, {.top = 10, .bottom = 12, .by = 48}));

    // Plain pixels behind the long header of newer DDS files, as Anbennar has them: one of 1x1, blue first.
    std::string dds(152, '\0');
    dds.replace(0, 4, "DDS ");
    dds[12] = dds[16] = 1;
    dds[80]           = 4;
    dds.replace(84, 4, "DX10");
    dds[128] = 91;
    dds.replace(148, 4, "\x00\x00\xff\xff", 4);
    const auto plain = ReadPicture(dds);
    CHECK(plain && plain->At(0, 0) == Pixel({1, 0, 0, 1}) && !ReadPicture(dds.substr(0, 150)));
}

int main() {
    TestRedrawFont();
    TestNeededPatches();
    TestIcons();
    TestGuiScale();
    TestFontSheet();
    TestAccessibilityRow();
    TestTallWindows();
    TestSharpPictures();
    TestSettingsCode();
    TestCompanionMod();
    TestUpdate();
    TestSha256();
    TestConfig();
    TestSessionGates();
    TestHook();
    TestTranslations();
    if (std::strlen(EU4CP_GAME_DIR) > 0)
        TestGameBinary(EU4CP_GAME_DIR);
    else
        std::printf("skip: EU4CP_GAME_DIR not set\n");

    if (g_failures) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all tests passed\n");
    return 0;
}
