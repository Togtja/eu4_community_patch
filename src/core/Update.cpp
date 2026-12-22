#include "core/Update.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

#include "core/Log.h"
#include "core/Sha256.h"

namespace eu4cp::update {
namespace {

namespace fs = std::filesystem;

constexpr char kList[] = "SHA256SUMS";
constexpr char kNew[]  = ".eu4cp-new";
constexpr char kOld[]  = ".eu4cp-old";

std::optional<Package>& Stored() { // made on first use: no dynamic initialisers in this library
    static std::optional<Package> package;
    return package;
}

// A name that stays inside the folder: parts of letters, digits and "._-", none starting with a dot.
bool SafeName(const std::string& name) {
    bool startOfPart = true;
    for (const char c : name) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (startOfPart ? !plain : !plain && c != '.' && c != '/')
            return false;
        startOfPart = c == '/';
    }
    return !startOfPart; // not empty, no '/' at the end
}

fs::path With(fs::path file, const char* ending) {
    file += ending;
    return file;
}

// The loader has the name of a library of the game (src/loader/linux/loader.c), so it goes only where the installer has
// put one: anywhere else that name could be the game's own file.
bool Skip(const std::string& name, const fs::path& target) {
    std::error_code ec;
    return name == "libpops_api.so" && !fs::is_symlink(target / "libpops_api_game.so", ec);
}

} // namespace

std::optional<Package> Find(const fs::path& modFolder, std::string_view platform, const std::string& version) {
    Package package{modFolder / "eu4cp" / platform, {}};
    std::ifstream list(package.folder / kList);
    if (!list)
        return std::nullopt;
    for (std::string line; std::getline(list, line);) {
        std::istringstream in(line); // "<64 hex digits>  <name>"
        Package::File file;
        if (!(in >> file.sha256 >> file.name))
            continue;
        if (!SafeName(file.name)) {
            log::Warn("update: the mod's {} names \"{}\"; not used", kList, file.name);
            return std::nullopt;
        }
        if (Sha256File(package.folder / file.name) != file.sha256) {
            log::Info("update: {} of the mod is missing or not as listed; the update is not offered", file.name);
            return std::nullopt;
        }
        package.files.push_back(std::move(file));
    }
    std::string carried;
    std::ifstream(package.folder / "eu4cp_version.txt") >> carried;
    if (package.files.empty() || carried != version) {
        log::Info("update: the mod carries version \"{}\", not {}; the update is not offered", carried, version);
        return std::nullopt;
    }
    return package;
}

bool Trusted(const Package& package) {
    if (const char* test = std::getenv("EU4CP_TEST_UPDATES"); test && std::string_view(test) == "1") {
        log::Warn("update: EU4CP_TEST_UPDATES=1: {} would be installed without a signature", package.folder.string());
        return true;
    }
    log::Info("update: the mod carries the update, but it is not signed; it will not be installed from there");
    return false;
}

bool Install(const Package& package, const fs::path& target, std::string& error) {
    std::vector<fs::path> written, replaced; // targets with a .new beside them; targets whose old file is a .old now
    std::error_code ec;
    const auto undo = [&](const std::string& why) {
        error = why;
        std::error_code ignored;
        for (const fs::path& file : replaced) {
            fs::remove(file, ignored);
            fs::rename(With(file, kOld), file, ignored);
        }
        for (const fs::path& file : written)
            fs::remove(With(file, kNew), ignored);
        return false;
    };

    // Everything beside its place first, checked again as it arrived there: until all of it is, nothing changes.
    for (const Package::File& file : package.files) {
        if (Skip(file.name, target))
            continue;
        const fs::path to = target / file.name;
        fs::create_directories(to.parent_path(), ec);
        written.push_back(to);
        if (!fs::copy_file(package.folder / file.name, With(to, kNew), fs::copy_options::overwrite_existing, ec))
            return undo("cannot write " + With(to, kNew).string() + ": " + ec.message());
        if (Sha256File(With(to, kNew)) != file.sha256)
            return undo(file.name + " changed while it was copied");
    }
    // Then into place, the library last. A library in use can be renamed but, on Windows, not replaced or deleted.
    std::ranges::stable_partition(written,
                                  [](const fs::path& file) { return file.extension() != ".so" && file.extension() != ".dll"; });
    for (const fs::path& file : written) {
        if (fs::exists(file, ec)) {
            fs::remove(With(file, kOld), ec);
            fs::rename(file, With(file, kOld), ec);
            if (ec)
                return undo("cannot replace " + file.string() + ": " + ec.message());
            replaced.push_back(file);
        }
        fs::rename(With(file, kNew), file, ec);
        if (ec)
            return undo("cannot write " + file.string() + ": " + ec.message());
    }
    RemoveOld(target);
    return true;
}

bool RemoveOld(const fs::path& target) {
    std::error_code ec;
    bool gone = true;
    for (const fs::path& folder : {target, target / "eu4cp_localisation"})
        for (const auto& entry : fs::directory_iterator(folder, ec)) {
            const std::string name = entry.path().filename().string();
            std::error_code failed; // still in use: the next start tries again
            if ((name.ends_with(kOld) || name.ends_with(kNew)) && !fs::remove(entry.path(), failed))
                gone = false;
        }
    return gone;
}

const std::optional<Package>& Available() {
    return Stored();
}
void SetAvailable(std::optional<Package> package) {
    Stored() = std::move(package);
}

} // namespace eu4cp::update
