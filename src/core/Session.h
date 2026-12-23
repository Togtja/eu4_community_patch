#pragma once
// Which kind of game is running, and whether each simulation patch may act in it.
//
// A simulation patch (PatchClass::Simulation) changes game results or their timing. It acts only through
// its gate: in single player when its own switch is on; in multiplayer only when [multiplayer] multiplayer = 1, its
// multiplayer.<patch> switch is on and every player was checked to run the same eu4cp version and settings (the
// handshake). By default a multiplayer game therefore runs every simulation patch as vanilla, so players without
// eu4cp can join. Before any game starts (main menu, loading) every gate is closed.
//
// The session is set when the game builds its in-game idler (once per game started, single or multiplayer).

#include <atomic>
#include <optional>
#include <string>
#include <vector>

namespace eu4cp::session {

enum class Kind : uint8_t { None, Single, Multi };

// One per installed simulation patch. `active` is what the patch's detours check (relaxed load, cheap).
struct Gate {
    std::string key;
    bool single = false; // its single-player switch
    bool multi  = false; // its multiplayer switch
    bool agreed = false; // that switch as in the fingerprint of the current multiplayer session
    std::atomic<bool> active{false};
};

// The pure rule (tested offline).
bool GateOpen(Kind kind, bool single, bool agreed, bool handshakeOk);

// Runtime side.
void SetMultiplayerMode(bool on); // [multiplayer] multiplayer
Gate* AddGate(const std::string& key, bool single, bool multi);
// Changed settings, main thread. The single-player switch acts at once in a running single-player game; the multiplayer
// ones from the next session on (see AgreeOnSwitches).
void SetGate(Gate* gate, bool single, bool multi);
void StartGame(bool multiplayer); // recomputes every gate and logs them
void EndGame();                   // back in the main menu in the same process: every gate closed
Kind Current();

// The multiplayer handshake. With [multiplayer] multiplayer = 1 the patch appends a fingerprint to the version the
// game exchanges when a player joins (the session's own copy of CVersion, compared with CVersion::operator== by
// both sides). Players whose patch version or multiplayer.* settings differ, or who have no patch or
// multiplayer = 0, then get the game's own version-mismatch refusal, so every multiplayer game that starts has
// matching settings.
//
// The switches can change while the game runs, so a session keeps those it was made with: AgreeOnSwitches() is called
// whenever a session takes its version, notes the multiplayer switches and returns the fingerprint for it (empty with
// multiplayer = 0). During a multiplayer game it keeps what that game runs with. HandshakeOk(): the session has one.
//
// The fingerprint is "+eu4cp-<patch version>-<multiplayer code>" (core/SettingsCode.h), of the multiplayer.* switches as
// installed (a switch whose patch did not install counts as off). It is readable, so a refused player's patch can say
// what the host has.
std::string Fingerprint(); // of the switches as they are now
std::string AgreeOnSwitches();
bool HandshakeOk();

// The strings CVersion::operator== compares.
struct GameVersion {
    std::string name, dataChecksum, exeChecksum;
};
// Why this player could not join, if it is about the patch; the game itself only knows "another version".
struct Refusal {
    std::string hostVersion, hostCode; // of the patch; empty: the host plays without the multiplayer switches
    std::string ownVersion, ownCode;   // the same for this player
};
// None if the game itself differs too (its version, its files): then the game's own message is the right one.
std::optional<Refusal> CompareVersions(const GameVersion& host, const GameVersion& own);
void SetRefusal(Refusal refusal);
std::optional<Refusal> TakeRefusal(); // the last one, once

} // namespace eu4cp::session
