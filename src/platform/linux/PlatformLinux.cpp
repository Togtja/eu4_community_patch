#include <dlfcn.h>
#include <unistd.h>

#include <cstdlib>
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

}  // namespace eu4cp::platform
