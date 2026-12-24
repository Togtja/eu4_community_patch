// The game's files as the game sees them: through its PhysicsFS, a mod's in place of the game's.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "game/GameBinding.h"

namespace eu4cp::files {

// What a patch that uses this needs, in PatchDef::needs.
#define EU4CP_GAME_FILES_NEEDS                                                                                                   \
    GameFn::PHYSFS_mount, GameFn::PHYSFS_openRead, GameFn::PHYSFS_readBytes, GameFn::PHYSFS_close,                               \
        GameFn::PHYSFS_enumerateFiles, GameFn::PHYSFS_freeList

void Init(const GameBinding& game);

// A file's content; empty if there is none.
std::string Read(const std::string& path);

// The names of the files in a folder, sorted.
std::vector<std::string> Names(const std::string& folder);

// Has the game find a folder's files before (`inFront`) or after all others.
bool Mount(const std::filesystem::path& folder, bool inFront);

// Writes a file of our own, with the folders it needs.
bool Write(const std::filesystem::path& file, std::string_view text);

} // namespace eu4cp::files
