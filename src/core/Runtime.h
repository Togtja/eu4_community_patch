#pragma once

namespace eu4cp {

// Called once by the platform entry point, inside the game process, before the game's main().
// Never throws; on any problem it logs and leaves the game vanilla.
void Start();

}  // namespace eu4cp
