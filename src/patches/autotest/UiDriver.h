#pragma once
// Drives the game's own menus for the autotest (UiDriver.cpp): finds widgets by path and presses, types or waits.

#include <string>

#include "game/GameBinding.h"

namespace eu4cp::autotest::ui {

using ConsoleFn = void (*)(const std::string& command);

// Parses the steps (separated by ';') and binds what they need; false (logged) when the game lacks a function. `console`
// runs a console command, for the steps that do; null if that is not possible.
bool Configure(const std::string& steps, const GameBinding& g, ConsoleFn console);
bool Configured();
// Runs the next step if it can, on the main thread (from the menu's and the game's idle). Each step is retried every
// frame until it succeeds or its time runs out.
void Tick();
bool Done();
// True after a "pause" step: the game stays paused.
bool Hold();
// Called when the game has connected to the multiplayer service (any thread); the "online" step waits for it.
void SetOnline();
// The game name a "select NAME" step is waiting for (empty when none); the server list calls Selected() once it has
// selected that game.
std::string WantedServer();
void Selected();
// Empty while no step has failed; else what failed.
const std::string& Failure();

} // namespace eu4cp::autotest::ui
