#pragma once
// Identifies the game executable by SHA-256 against KnownBuilds.inc. The hash is cached (size + mtime) so the
// 60 MB executable is hashed once per update, not on every start.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace eu4cp {

struct KnownBuild {
    std::string_view platform;
    std::string_view sha256;
    std::string_view store; // "steam" or "gog": on Windows the Steam build lays some classes out differently
    std::string_view label;
};

struct BuildCheck {
    std::string sha256;              // empty if the executable could not be read
    std::optional<KnownBuild> known; // set when the hash is in KnownBuilds.inc for this platform
};

BuildCheck
IdentifyBuild(const std::filesystem::path& executable, const std::filesystem::path& cacheFile, std::string_view platform);

std::optional<KnownBuild> FindKnownBuild(std::string_view platform, std::string_view sha256);

} // namespace eu4cp
