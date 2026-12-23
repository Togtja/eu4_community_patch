#pragma once
// Installing a newer version of the patch that the companion mod carries.
//
// The mod's folder has eu4cp/linux/ and eu4cp/windows/, each with the files of a release as install.sh and install.ps1
// put them in place, eu4cp/SHA256SUMS over both and eu4cp/SHA256SUMS.sig (tools/release/package_mod.sh makes them).
//
// This is code that arrives through the Workshop, so the list must be signed by the patch's author (Ed25519; the public
// keys are in UpdateKeys.inc). Find() offers a package only with that signature and if every file is there and matches,
// so one that Steam is still downloading is not; players are then sent to the install page instead. Install() puts the
// files beside the running library, all or none; they take effect at the next start.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eu4cp::update {

struct Package {
    struct File {
        std::string name; // relative, with '/'
        std::string sha256;
    };
    std::filesystem::path folder;
    std::vector<File> files;
};

using Key = std::array<uint8_t, 32>;
std::span<const Key> AuthorKeys();

// The mod's package for this platform, signed with one of the keys, complete and of that version.
std::optional<Package> Find(const std::filesystem::path& modFolder,
                            std::string_view platform,
                            const std::string& version,
                            std::span<const Key> keys = AuthorKeys());

// Puts the package's files into `target` (the running library's folder). On failure everything is as before, and `error`
// says why.
bool Install(const Package& package, const std::filesystem::path& target, std::string& error);

// Deletes what an earlier Install left: on Windows the library it replaced could not be deleted while it was in use.
// False if something is still there.
bool RemoveOld(const std::filesystem::path& target);

// Set by Start() when the mod carries a newer version that may be installed; read by update_notice.
const std::optional<Package>& Available();
void SetAvailable(std::optional<Package> package);

} // namespace eu4cp::update
