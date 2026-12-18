// Linux entry point: runs when the dynamic loader maps libeu4cp.so (LD_PRELOAD), before the game's main().

#include "core/Runtime.h"
#include "platform/Platform.h"

namespace {

__attribute__((constructor)) void Eu4cpLoad() {
    if (!eu4cp::platform::IsGameProcess())
        return;
    eu4cp::Start();
}

} // namespace
