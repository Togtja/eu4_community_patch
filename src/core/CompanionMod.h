#pragma once
// The companion mod (mod/ in the source): a launcher mod with a version file and a message, so it keeps the game's
// checksum. Through it the launcher switches the patch: once the mod has been enabled, the patch runs only while it is.
// Steam keeps the mod up to date, so its version file says which version of the patch is the newest.
//
// The mod is recognised by its version file, eu4cp/release.txt ("version = 1.2.3") in the mod's folder, not by a
// Workshop number, so a copy installed by hand works too. Enabled mods are those in dlc_load.json, which the launcher
// writes when Play is pressed, and those named with -mod= on the game's command line. What was seen before is kept in
// companion_mod.txt in the patch's data folder.

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace eu4cp::companion {

struct Mod {
    bool enabled = false;         // now
    bool seen    = false;         // now or at an earlier start
    std::string newest;           // the newest version of the patch, as the enabled mod says it; empty if it says none
    std::filesystem::path folder; // the enabled mod's files; empty if they cannot be read
};

// The folders of all enabled mods whose descriptor can be read.
std::vector<std::filesystem::path> EnabledFolders(const std::filesystem::path& userDir,
                                                  const std::vector<std::string>& commandLine);

// Looks for the mod among the enabled ones and remembers it.
Mod Look(const std::filesystem::path& userDir, const std::vector<std::string>& commandLine, const std::filesystem::path& dataDir);

// The mod says in the main menu that the patch is not running (interface/00_eu4cp_not_running.gui). A running patch hides
// that: this writes an empty file of that name into `cover`, a folder to be put in front of the mod's in the game's file
// system. False if the mod has no such file or it cannot be written.
bool WriteCover(const Mod& mod, const std::filesystem::path& cover);

// Whether the patch must stay off: the mod was enabled once and is not now.
inline bool SwitchedOff(const Mod& mod) {
    return mod.seen && !mod.enabled;
}

// Whether version a ("1.2.3", missing parts are 0) is older than b. False if either is not a version.
bool Older(std::string_view a, std::string_view b);

// The newer version there is, or empty if this one is the newest as far as known. Set by Start(), read by patches.
const std::string& NewerVersion();
void SetNewerVersion(std::string version);

// For Look and the tests.
std::vector<std::string> EnabledMods(std::string_view dlcLoadJson);
std::string DescriptorValue(std::string_view descriptor, std::string_view key); // key="value" in a .mod file

} // namespace eu4cp::companion
