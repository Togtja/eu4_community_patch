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
bool HandshakeOk();  // not implemented yet: always false

}  // namespace eu4cp::session
