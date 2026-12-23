#pragma once
// The OS-specific services the shared code needs. Each platform folder (linux/, windows/) implements these.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace eu4cp::platform {

// "linux" or "windows": selects the rows of KnownBuilds.inc that apply.
std::string_view Name();

// True when the current process is the game (the library is also loaded into launchers and helper processes).
bool IsGameProcess();

// Path of the running game executable.
std::filesystem::path GameExecutable();

// Folder holding this library.
std::filesystem::path ModuleDirectory();

// The game's command line, without the program name.
std::vector<std::string> CommandLine();

// The game's user data folder (saves, settings, dlc_load.json); empty if unknown.
std::filesystem::path GameUserDirectory();

// Writable folder for eu4cp.ini, eu4cp.log and caches: "eu4cp" inside the game's user data folder (where saves
// go), which the game can always write to - unlike the library's folder, which Steam's runtime container may mount
// read-only. Created if missing; falls back to ModuleDirectory() if it cannot be created.
std::filesystem::path DataDirectory();

// std::fopen for a path; mode as fopen's ("ab", "wb"). On Windows the path is passed as wide text, so a user
// folder with non-ASCII letters works.
std::FILE* OpenFile(const std::filesystem::path& path, const char* mode);

// Overwrites `size` bytes of the game's code at `address` (made writable for the write, then read-only and
// executable again). False if the protection cannot be changed.
bool PatchCode(void* address, const void* bytes, size_t size);

// Makes the game's data at `address` writable from now on (on Windows a constant table can be in read-only memory).
bool MakeWritable(void* address, size_t size);

// Memory the process uses now: resident (Linux /proc/self/statm; Windows the working set) and committed private
// memory (Linux: the data segment, statm's 6th field; Windows: PrivateUsage), in bytes.
struct MemoryUse {
    uint64_t resident = 0, committed = 0;
};
MemoryUse CurrentMemory();

// Opens an https:// address in the player's web browser. False if that could not be started.
bool OpenWebPage(const std::string& url);

} // namespace eu4cp::platform
