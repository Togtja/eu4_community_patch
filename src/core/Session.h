#pragma once
// Which kind of game is running, and whether each simulation patch may act in it.
//
// A simulation patch (PatchClass::Simulation or HostPace) changes game results or their timing. It acts only through
// its gate: in single player when its own switch is on; in multiplayer only when [multiplayer] multiplayer = 1, its
// multiplayer.<patch> switch is on and every player was checked to run the same eu4cp version and settings (the
// handshake). By default a multiplayer game therefore runs every simulation patch as vanilla, so players without
// eu4cp can join. Before any game starts (main menu, loading) every gate is closed.
//
// The session is set when the game builds its in-game idler (once per game started, single or multiplayer).

#include <atomic>
#include <string>
#include <vector>

namespace eu4cp::session {

enum class Kind : uint8_t { None, Single, Multi };

// One per installed simulation patch. `active` is what the patch's detours check (relaxed load, cheap).
struct Gate {
  std::string key;
  bool single = false;     // its single-player switch
  bool multi = false;      // its multiplayer switch (always false for host-pace patches)
  std::atomic<bool> active{false};
};

// The pure rule (tested offline).
bool GateOpen(Kind kind, bool single, bool multi, bool multiplayerMode, bool handshakeOk);

// Runtime side.
void SetMultiplayerMode(bool on);  // [multiplayer] multiplayer
Gate* AddGate(const std::string& key, bool single, bool multi);
void StartGame(bool multiplayer);  // recomputes every gate and logs them
Kind Current();

// The multiplayer handshake. With [multiplayer] multiplayer = 1 the patch appends a fingerprint to the version the
// game exchanges when a player joins (the session's own copy of CVersion, compared with CVersion::operator== by
// both sides). Players whose patch version or multiplayer.* settings differ, or who have no patch or
// multiplayer = 0, then get the game's own version-mismatch refusal, so every multiplayer game that starts has
// matching settings. HandshakeOk() is true once the session's version carries the fingerprint.
//
// The fingerprint covers the patch version and the multiplayer.* switches as installed (a switch whose patch did
// not install counts as off). Text form for tests: FingerprintText(); short form appended: Fingerprint().
std::string FingerprintText(const std::string& version, const std::vector<std::string>& multiKeysOn);
std::string Fingerprint();  // "+eu4cp-<12 hex>" from the current gates and EU4CP_VERSION
void SessionVersionStamped();
bool HandshakeOk();

}  // namespace eu4cp::session
