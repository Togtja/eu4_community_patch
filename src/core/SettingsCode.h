#pragma once
// Settings as a short code to share:
//
//   7zz1-2   everything: the patches' own switches (7zz), those only one system has (1: borderless_fullscreen), and after
//            the dash the multiplayer switches ("use the multiplayer switches" and every multiplayer.<patch>)
//   2        the multiplayer switches alone
//
// Every switch is one bit, 0 is off, and every character is five of them: 0-9 and a-z without i, l, o (read as 1, 1, 0)
// and u (too much like v). Zeros in front are left out, so a code is as long as its highest switch needs; "0-0" is
// nothing on. A switch keeps its bit for good (the lists in SettingsCode.cpp only grow at the end), so codes stay valid.
// They hold the switches of the settings window, not the options in eu4cp.ini, and not settings_menu itself: without it
// nobody could enter a code. There is no check: another player's game compares the multiplayer code anyway.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Runtime.h"

namespace eu4cp::code {

// Whether a switch is on: section "patches" or "multiplayer", and its key.
using IsOn = std::function<bool(const std::string& section, const std::string& key)>;

std::string Everything(const IsOn& on);
std::string Multiplayer(const IsOn& on);

// The switches a code stands for. None if it is not a code: it has another character, or a switch this version does not
// know. Case, spaces and zeros in front do not matter. ParseMultiplayer also takes that part of a whole code.
std::optional<std::vector<SettingValue>> ParseEverything(std::string_view text);
std::optional<std::vector<SettingValue>> ParseMultiplayer(std::string_view text);

// A switch only another system has. It counts as on, so that the same settings give the same code everywhere, and a code
// from here does not turn it off there.
bool OnlyElsewhere(const std::string& key);

// The keys that have a bit, for the test that no patch is forgotten.
bool Has(const std::string& section, const std::string& key);

} // namespace eu4cp::code
