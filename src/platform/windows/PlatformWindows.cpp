#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
// after windows.h
#include <psapi.h>

#include <cstring>
#include <fstream>
#include <regex>
#include <string>
#include <system_error>

#include "platform/Platform.h"

namespace eu4cp::platform {

std::string_view Name() {
    return "windows";
}

std::filesystem::path GameExecutable() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
        if (n == 0)
            return {};
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

bool IsGameProcess() {
    // As version.dll we are loaded by every program in the game's folder that uses it (the Paradox launcher, the
    // crash reporter): only eu4.exe is patched.
    std::wstring name = GameExecutable().filename().wstring();
    for (auto& c : name)
        c = wchar_t(towlower(c));
    return name == L"eu4.exe";
}

std::filesystem::path ModuleDirectory() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&ModuleDirectory),
                            &self))
        return std::filesystem::current_path();
    std::wstring path(MAX_PATH, L'\0');
    const DWORD n = GetModuleFileNameW(self, path.data(), DWORD(path.size()));
    path.resize(n);
    return std::filesystem::path(path).parent_path();
}

namespace {

std::filesystem::path Documents() {
    PWSTR path = nullptr;
    std::filesystem::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path)))
        result = path;
    CoTaskMemFree(path);
    return result;
}

} // namespace

std::vector<std::string> CommandLine() {
    std::vector<std::string> arguments;
    int argc     = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i) {
        const std::u8string arg = std::filesystem::path(argv[i]).u8string();
        arguments.emplace_back(arg.begin(), arg.end());
    }
    LocalFree(argv);
    return arguments;
}

// The game's user folder: -userdir=<folder> on its command line, else "gameDataPath" in the launcher-settings.json
// next to the executable ("%USER_DOCUMENTS%/Paradox Interactive/Europa Universalis IV"), else that folder.
std::filesystem::path GameUserDirectory() {
    for (const std::string& arg : CommandLine())
        if (arg.starts_with("-userdir=") && arg.size() > 9) { // UTF-8; as on Linux without spaces at the end
            const std::string dir = arg.substr(9, arg.find_last_not_of(' ') - 8);
            return {std::u8string(dir.begin(), dir.end())};
        }
    const auto documents = Documents();
    if (std::ifstream settings(GameExecutable().parent_path() / "launcher-settings.json"); settings) {
        const std::string text((std::istreambuf_iterator<char>(settings)), std::istreambuf_iterator<char>());
        const std::regex key(R"re("gameDataPath"\s*:\s*"([^"]+)")re");
        if (std::smatch m; std::regex_search(text, m, key)) {
            std::string path = m[1];
            if (const auto at = path.find("%USER_DOCUMENTS%"); at != std::string::npos) {
                if (documents.empty())
                    return {};
                path.replace(at, 16, documents.string());
            }
            if (!path.empty())
                return std::filesystem::path(path);
        }
    }
    if (documents.empty())
        return {};
    return documents / "Paradox Interactive" / "Europa Universalis IV";
}

std::filesystem::path DataDirectory() {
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
    const std::wstring wide(mode, mode + std::strlen(mode));
    return _wfopen(path.c_str(), wide.c_str());
}

MemoryUse CurrentMemory() {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof counters;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof counters))
        return {};
    // Wine leaves PrivateUsage at 0; the commit charge is the same figure on Windows.
    return {counters.WorkingSetSize, counters.PrivateUsage ? counters.PrivateUsage : counters.PagefileUsage};
}

bool PatchCode(void* address, const void* bytes, size_t size) {
    DWORD old = 0;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(address, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), address, size);
    DWORD ignored = 0;
    return VirtualProtect(address, size, old, &ignored) != 0;
}

bool MakeWritable(void* address, size_t size) {
    DWORD old = 0;
    return VirtualProtect(address, size, PAGE_READWRITE, &old) != 0;
}

bool OpenWebPage(const std::string& url) {
    if (!url.starts_with("https://"))
        return false;
    const std::wstring wide(url.begin(), url.end()); // an address is plain ASCII
    // ShellExecute's result is an error code up to 32, not a handle.
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

} // namespace eu4cp::platform
