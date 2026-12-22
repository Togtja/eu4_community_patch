#pragma once
// Installing a newer version of the patch that the companion mod carries.
//
// The mod's folder has eu4cp/linux/ and eu4cp/windows/, each with the files of a release and SHA256SUMS over them, as
// install.sh and install.ps1 put them in place. Find() offers a package only if every file is there and matches, so one
// that Steam is still downloading is not. Install() puts the files beside the running library, all or none; they take
// effect at the next start.
//
// This is code that arrives through the Workshop, so it must be signed by the patch's author before it is installed.
// Signatures are not there yet: until then Trusted() says yes only with EU4CP_TEST_UPDATES=1 in the environment, for
// trying it out (tools/test/try_mod.sh), and players are sent to the install page instead.

#include <filesystem>
#include <optional>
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

// The mod's package for this platform, complete and of that version.
std::optional<Package> Find(const std::filesystem::path& modFolder, std::string_view platform, const std::string& version);

bool Trusted(const Package& package);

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
