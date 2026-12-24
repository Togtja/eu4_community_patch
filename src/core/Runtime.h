#pragma once

#include <string>
#include <vector>

namespace eu4cp {

// Called once by the platform entry point, inside the game process, before the game's main().
// Never throws; on any problem it logs and leaves the game vanilla.
void Start();

// Changes settings in eu4cp.ini (read again from the file first, so nothing else in it changes). Used by the in-game
// settings window, on the main thread. What can change while the game runs changes at once (PatchDef::live), the rest at
// the next start. Returns false, and changes nothing, if the file cannot be written.
struct SettingValue {
    std::string section, key, value;
};
bool SaveSettings(const std::vector<SettingValue>& values);
// Whether the last SaveSettings changed something that acts from the next start of the game only.
bool RestartWanted();

} // namespace eu4cp
