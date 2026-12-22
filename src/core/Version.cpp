#include "core/Version.h"

#include <fstream>

#include "core/Log.h"
#include "core/Sha256.h"

namespace eu4cp {
namespace {

constexpr KnownBuild kKnownBuilds[] = {
#define EU4CP_KNOWN_BUILD(platform, sha256, store, label) {platform, sha256, store, label},
#include "game/KnownBuilds.inc"
#undef EU4CP_KNOWN_BUILD
};

} // namespace

std::optional<KnownBuild> FindKnownBuild(std::string_view platform, std::string_view sha256) {
    for (const auto& b : kKnownBuilds)
        if (b.platform == platform && b.sha256 == sha256)
            return b;
    return std::nullopt;
}

BuildCheck
IdentifyBuild(const std::filesystem::path& executable, const std::filesystem::path& cacheFile, std::string_view platform) {
    BuildCheck result;
    std::error_code ec;
    const auto size       = std::filesystem::file_size(executable, ec);
    const auto mtime      = ec ? 0 : std::filesystem::last_write_time(executable, ec).time_since_epoch().count();
    const std::string key = std::format("{} {} {}", executable.string(), size, mtime);

    // Cache file: line 1 = "<path> <size> <mtime>", line 2 = sha256.
    if (std::ifstream in(cacheFile); in && !ec) {
        std::string cachedKey, cachedSha;
        if (std::getline(in, cachedKey) && std::getline(in, cachedSha) && cachedKey == key && cachedSha.size() == 64)
            result.sha256 = cachedSha;
    }
    if (result.sha256.empty()) {
        if (auto sha = Sha256File(executable)) {
            result.sha256 = *sha;
            if (!ec)
                std::ofstream(cacheFile, std::ios::trunc) << key << '\n' << result.sha256 << '\n';
        }
        else {
            log::Error("version: cannot read {}", executable.string());
            return result;
        }
    }
    result.known = FindKnownBuild(platform, result.sha256);
    return result;
}

} // namespace eu4cp
