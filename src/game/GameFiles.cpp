#include "game/GameFiles.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <fstream>
#include <system_error>

namespace eu4cp::files {
namespace {

constexpr int64_t kLargest = int64_t{64} << 20;

struct {
    int (*mount)(const char* dir, const char* mountPoint, int append) = nullptr;
    void* (*open)(const char* path)                                   = nullptr;
    int64_t (*read)(void* file, void* to, uint64_t size)              = nullptr;
    int (*close)(void* file)                                          = nullptr;
    char** (*enumerate)(const char* dir)                              = nullptr;
    void (*freeList)(void* list)                                      = nullptr;
} fs;

template<typename Fn>
void Bind(Fn& to, const GameBinding& game, GameFn from) {
    to = reinterpret_cast<Fn>(game.Get(from));
}

} // namespace

void Init(const GameBinding& game) {
    Bind(fs.mount, game, GameFn::PHYSFS_mount);
    Bind(fs.open, game, GameFn::PHYSFS_openRead);
    Bind(fs.read, game, GameFn::PHYSFS_readBytes);
    Bind(fs.close, game, GameFn::PHYSFS_close);
    Bind(fs.enumerate, game, GameFn::PHYSFS_enumerateFiles);
    Bind(fs.freeList, game, GameFn::PHYSFS_freeList);
}

std::string Read(const std::string& path) {
    void* file = fs.open(path.c_str());
    if (!file)
        return {};
    std::string text;
    std::array<char, 16384> block{};
    for (int64_t n = fs.read(file, block.data(), block.size()); n > 0 && std::ssize(text) < kLargest;
         n         = fs.read(file, block.data(), block.size()))
        text.append(block.data(), static_cast<size_t>(n));
    fs.close(file);
    return text;
}

std::vector<std::string> Names(const std::string& folder) {
    std::vector<std::string> names;
    char** list = fs.enumerate(folder.c_str());
    for (char** name = list; name && *name; ++name)
        names.emplace_back(*name);
    if (list)
        fs.freeList(static_cast<void*>(list));
    std::ranges::sort(names);
    return names;
}

bool Mount(const std::filesystem::path& folder, bool inFront) {
    return fs.mount(folder.string().c_str(), nullptr, inFront ? 0 : 1) != 0;
}

bool Write(const std::filesystem::path& file, std::string_view text) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    // Under another name first: a second game may be reading the folder.
    auto part = file;
    part += std::format(".{:x}", reinterpret_cast<uintptr_t>(&part));
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!(out && (out << text) && out.flush()))
            return false;
    }
    std::filesystem::rename(part, file, ec);
    return !ec;
}

} // namespace eu4cp::files
