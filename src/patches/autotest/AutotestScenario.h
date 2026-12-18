#pragma once
// Test scenarios for the autotest (AutotestScenario.cpp), started by Autotest.cpp.

#include <string>

#include "game/GameBinding.h"

namespace eu4cp::autotest {

bool ScenarioRequested();
void SetScenario(const std::string& text, const GameBinding& g);
void RunScenario();

} // namespace eu4cp::autotest
