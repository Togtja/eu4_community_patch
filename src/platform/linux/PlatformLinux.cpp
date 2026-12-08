#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <system_error>

#include "platform/Platform.h"

namespace eu4cp::platform {

std::string_view Name() { return "linux"; }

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

std::filesystem::path DataDirectory() {
  // The game's user folder, as in launcher-settings.json: $LINUX_DATA_HOME/Paradox Interactive/Europa Universalis IV
  std::filesystem::path base;
  if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) base = xdg;
  else if (const char* home = std::getenv("HOME"); home && *home) base = std::filesystem::path(home) / ".local/share";
  if (!base.empty()) {
    const auto dir = base / "Paradox Interactive" / "Europa Universalis IV" / "eu4cp";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (std::filesystem::is_directory(dir, ec)) return dir;
  }
  return ModuleDirectory();
}

bool PatchCode(void* address, const void* bytes, size_t size) {
  const long page = sysconf(_SC_PAGESIZE);
  const auto begin = reinterpret_cast<uintptr_t>(address) & ~uintptr_t(page - 1);
  const auto end = (reinterpret_cast<uintptr_t>(address) + size + page - 1) & ~uintptr_t(page - 1);
  void* first = reinterpret_cast<void*>(begin);
  if (mprotect(first, end - begin, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) return false;
  std::memcpy(address, bytes, size);
  __builtin___clear_cache(static_cast<char*>(address), static_cast<char*>(address) + size);
  return mprotect(first, end - begin, PROT_READ | PROT_EXEC) == 0;
}

}  // namespace eu4cp::platform
