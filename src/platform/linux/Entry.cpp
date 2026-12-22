// Linux entry point: runs when the dynamic loader maps libeu4cp.so (from the installed loader, src/loader/linux, or
// LD_PRELOAD), before the game's main().

#include <cstdlib>
#include <string>
#include <unistd.h>

#include "core/Runtime.h"
#include "platform/Platform.h"

namespace {

// Installed and also named in a launch option from before the installer, the library is loaded twice (two files, two
// copies): only the first one may patch the game.
bool FirstInThisProcess() {
    static constexpr char kLoaded[] = "EU4CP_LOADED_IN";
    const std::string pid           = std::to_string(getpid());
    if (const char* loaded = std::getenv(kLoaded); loaded && pid == loaded)
        return false;
    setenv(kLoaded, pid.c_str(), 1);
    return true;
}

__attribute__((constructor)) void Eu4cpLoad() {
    if (!eu4cp::platform::IsGameProcess() || !FirstInThisProcess())
        return;
    eu4cp::Start();
}

} // namespace
