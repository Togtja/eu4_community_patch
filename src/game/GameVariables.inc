// Game globals the patches read or write, by a platform-neutral id.
// EU4CP_GAME_VAR(id, size in bytes, readable declaration)
// The size is checked against the platform's symbol or signature, so a wrong match is refused.

EU4CP_GAME_VAR(gGameSpeedRenderInterval, 20, "float gGameSpeedRenderInterval[5] (seconds between frames in a tick, by speed)")
EU4CP_GAME_VAR(NFrontend_TIME_FROZEN, 4, "float NDefines::NFrontend::TIME_FROZEN (menu intro: camera holds still)")
EU4CP_GAME_VAR(NFrontend_GUI_START_MOVE_TIME, 4, "float NDefines::NFrontend::GUI_START_MOVE_TIME (menu intro: panels start sliding in)")
EU4CP_GAME_VAR(NFrontend_FADE_IN_DONE_TIME, 4, "float NDefines::NFrontend::FADE_IN_DONE_TIME (menu intro: fade-in ends)")
EU4CP_GAME_VAR(CCountryDataBase_pInstance, 8, "CCountryDataBase* CCountryDataBase::_pInstance")
EU4CP_GAME_VAR(CCurrentGameState_pInstance, 8, "CCurrentGameState* CCurrentGameState::_pInstance (the game state; null outside a game)")
EU4CP_GAME_VAR(CGui_pGui, 8, "CGui* CGui::_pGui")
EU4CP_GAME_VAR(g_bContinue, 1, "bool g_bContinue: -continuelastsave; the main menu continues the last save while it is set (CFrontEndState::CheckContinueGame clears it)")
EU4CP_GAME_VAR(g_bBlockMultiplayer, 1, "bool g_bBlockMultiplayer: multiplayer blocked until a restart (CEU4Application::ResetGame sets it after a Random New World or custom nation game)")
