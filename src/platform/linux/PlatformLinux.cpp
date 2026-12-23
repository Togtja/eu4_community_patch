#include <dlfcn.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <string>
#include <system_error>
#include <thread>

#include "platform/Platform.h"

namespace eu4cp::platform {

std::string_view Name() {
    return "linux";
}

std::filesystem::path GameExecutable() {
    std::error_code ec;
    return std::filesystem::read_symlink("/proc/self/exe", ec);
}

bool IsGameProcess() {
    // The Linux build's executable is called "eu4". Steam's launch option also loads us into the Paradox launcher,
    // the Steam runtime helpers and the crash reporter: those must stay untouched.
    return GameExecutable().filename() == "eu4";
}

std::filesystem::path ModuleDirectory() {
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(&ModuleDirectory), &info) && info.dli_fname)
        return std::filesystem::path(info.dli_fname).parent_path();
    return std::filesystem::current_path();
}

namespace {

// $LINUX_DATA_HOME as the game reads it: XDG_DATA_HOME, else ~/.local/share.
std::filesystem::path LinuxDataHome() {
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
        return xdg;
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".local/share";
    return {};
}

} // namespace

std::vector<std::string> CommandLine() {
    std::vector<std::string> arguments;
    if (std::ifstream cmdline("/proc/self/cmdline", std::ios::binary); cmdline) {
        std::string arg;
        for (bool program = true; std::getline(cmdline, arg, '\0'); program = false)
            if (!program)
                arguments.push_back(arg);
    }
    return arguments;
}

// The game's user folder: -userdir=<folder> on its command line, else "gameDataPath" in the launcher-settings.json
// next to the executable (Steam: ".../Europa Universalis IV", GOG: ".../Europa Universalis IV GOG"), else the Steam one.
std::filesystem::path GameUserDirectory() {
    for (const std::string& arg : CommandLine())
        if (arg.starts_with("-userdir=") && arg.size() > 9) // the game adds a space to it when it restarts itself
            return arg.substr(9, arg.find_last_not_of(' ') - 8);
    const auto home = LinuxDataHome();
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        if (std::ifstream settings(exe.parent_path() / "launcher-settings.json"); settings) {
            const std::string text((std::istreambuf_iterator<char>(settings)), std::istreambuf_iterator<char>());
            const std::regex key(R"re("gameDataPath"\s*:\s*"([^"]+)")re");
            if (std::smatch m; std::regex_search(text, m, key)) {
                std::string path = m[1];
                if (const auto at = path.find("$LINUX_DATA_HOME"); at != std::string::npos) {
                    if (home.empty())
                        return {};
                    path.replace(at, 16, home.string());
                }
                if (!path.empty() && path[0] == '/')
                    return path;
            }
        }
    }
    if (home.empty())
        return {};
    return home / "Paradox Interactive" / "Europa Universalis IV";
}

std::filesystem::path DataDirectory() {
    // <the game's user folder>/eu4cp, so two games with their own folders (Steam and GOG, or -userdir) keep their own
    // settings, log and test files.
    static const std::filesystem::path cached = [] {
        if (const auto user = GameUserDirectory(); !user.empty()) {
            const auto dir = user / "eu4cp";
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            if (std::filesystem::is_directory(dir, ec))
                return dir;
        }
        return ModuleDirectory();
    }();
    return cached;
}

std::FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
    return std::fopen(path.c_str(), mode);
}

MemoryUse CurrentMemory() {
    // statm: size resident shared text lib data dirty, in pages
    uint64_t size = 0, resident = 0, shared = 0, text = 0, lib = 0, data = 0;
    std::ifstream statm("/proc/self/statm");
    if (!(statm >> size >> resident >> shared >> text >> lib >> data))
        return {};
    const auto page = uint64_t(sysconf(_SC_PAGESIZE));
    return {resident * page, data * page};
}

bool PatchCode(void* address, const void* bytes, size_t size) {
    const long page  = sysconf(_SC_PAGESIZE);
    const auto begin = reinterpret_cast<uintptr_t>(address) & ~uintptr_t(page - 1);
    const auto end   = (reinterpret_cast<uintptr_t>(address) + size + page - 1) & ~uintptr_t(page - 1);
    void* first      = reinterpret_cast<void*>(begin);
    // Writable and executable only while the bytes are written: other threads may run code on the same page.
    if (mprotect(first, end - begin, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) // NOLINT(clang-analyzer-security.MmapWriteExec)
        return false;
    std::memcpy(address, bytes, size);
    __builtin___clear_cache(static_cast<char*>(address), static_cast<char*>(address) + size);
    return mprotect(first, end - begin, PROT_READ | PROT_EXEC) == 0;
}

bool MakeWritable(void* address, size_t size) {
    const auto page  = uintptr_t(sysconf(_SC_PAGESIZE));
    const auto begin = reinterpret_cast<uintptr_t>(address) & ~(page - 1);
    const auto end   = (reinterpret_cast<uintptr_t>(address) + size + page - 1) & ~(page - 1);
    return mprotect(reinterpret_cast<void*>(begin), end - begin, PROT_READ | PROT_WRITE) == 0;
}

bool OpenWebPage(const std::string& url) {
    if (!url.starts_with("https://"))
        return false;
    std::string program = "xdg-open", address = url;
    char* arguments[] = {program.data(), address.data(), nullptr};
    pid_t child       = 0;
    if (posix_spawnp(&child, "xdg-open", nullptr, nullptr, arguments, environ) != 0)
        return false;
    std::thread([child] { waitpid(child, nullptr, 0); }).detach(); // it can stay for as long as the browser runs
    return true;
}

} // namespace eu4cp::platform
