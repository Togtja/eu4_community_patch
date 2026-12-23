// Game globals the patches read or write, by a platform-neutral id.
// EU4CP_GAME_VAR(id, size in bytes, readable declaration)
// The size is checked against the platform's symbol or signature, so a wrong match is refused.

EU4CP_GAME_VAR(gGameSpeedRenderInterval, 20, "float gGameSpeedRenderInterval[5] (seconds between frames in a tick, by speed)")
EU4CP_GAME_VAR(NFrontend_TIME_FROZEN, 4, "float NDefines::NFrontend::TIME_FROZEN (menu intro: camera holds still)")
EU4CP_GAME_VAR(NFrontend_GUI_START_MOVE_TIME,
               4,
               "float NDefines::NFrontend::GUI_START_MOVE_TIME (menu intro: panels start sliding in)")
EU4CP_GAME_VAR(NFrontend_FADE_IN_DONE_TIME, 4, "float NDefines::NFrontend::FADE_IN_DONE_TIME (menu intro: fade-in ends)")
EU4CP_GAME_VAR(CCountryDataBase_pInstance, 8, "CCountryDataBase* CCountryDataBase::_pInstance")
// Where CSupportIndependenceAction's constructor is inlined (autotest scenario only): its vtable.
EU4CP_GAME_VAR(CSupportIndependenceAction_Vtable, 8, "CSupportIndependenceAction's vtable")
EU4CP_GAME_VAR(pApplicationInstance, 8, "CApplication* pApplicationInstance (CApplication::AccessInstance returns it)")
EU4CP_GAME_VAR(CCurrentGameState_pInstance,
               8,
               "CCurrentGameState* CCurrentGameState::_pInstance (the game state; null outside a game)")
EU4CP_GAME_VAR(CGui_pGui, 8, "CGui* CGui::_pGui")
EU4CP_GAME_VAR(g_bContinue,
               1,
               "bool g_bContinue: -continuelastsave; the main menu continues the last save while it is set "
               "(CFrontEndState::CheckContinueGame clears it)")
EU4CP_GAME_VAR(g_bBlockMultiplayer,
               1,
               "bool g_bBlockMultiplayer: multiplayer blocked until a restart (CEU4Application::ResetGame sets it after a Random "
               "New World or custom nation game)")
EU4CP_GAME_VAR(g_bInfiniteCombat, 1, "bool g_bInfiniteCombat: console infinite_combat")
EU4CP_GAME_VAR(g_bInstantBuild, 1, "bool g_bInstantBuild: set by the tutorial (CTutorialEffect::Execute)")
EU4CP_GAME_VAR(g_bInstantColonyBuild, 1, "bool g_bInstantColonyBuild: set by the tutorial (CTutorialEffect::Execute)")
EU4CP_GAME_VAR(g_nRunYear, 4, "int g_nRunYear: console run_year target (0 = none)")
EU4CP_GAME_VAR(nFixedDice, 4, "int nFixedDice: console fixed_dice (-1 = none, the start value)")
EU4CP_GAME_VAR(s_bDisableDLC, 1, "bool s_bDisableDLC: console disable_dlc")
EU4CP_GAME_VAR(CStaticModifier_vtable,
               0xb0,
               "vtable for CStaticModifier (Linux: objects point at +0x10, slot 1 is the deleting destructor; Windows: "
               "the vftable objects point at, slot 0 the scalar deleting destructor)")
EU4CP_GAME_VAR(CModifier_ElementsVtable,
               0x20,
               "the vtable of CModifier::_Elements (CPdxHybridArray, 8 elements inline), set by the constructor; "
               "slot 2 frees the element data (self-test only, where the constructor is inlined: Windows)")
EU4CP_GAME_VAR(CModifier_Definitions,
               0x18,
               "CModifier::_Definitions: a vector of the modifier types (0x60 bytes each); its first word is the array")
EU4CP_GAME_VAR(CConsoleCmdManager_pInstance, 8, "CConsoleCmdManager* CConsoleCmdManager::_pInstance")
EU4CP_GAME_VAR(g_bEnableFrameSmoothLogging, 1, "console smoothframelog: a debug or display switch")
EU4CP_GAME_VAR(g_bShowDebugModifierView, 1, "console modifiers_debug: a debug or display switch")
EU4CP_GAME_VAR(g_nForceSpriteLevel, 4, "console spritelevel: a debug or display switch")
EU4CP_GAME_VAR(g_bEnableDebugDraw, 1, "console collision: a debug or display switch")
EU4CP_GAME_VAR(g_bAssertsEnabled, 1, "console debug_assert: a debug or display switch")
EU4CP_GAME_VAR(g_bFrameSmoothing, 1, "console debug_smooth: a debug or display switch")
EU4CP_GAME_VAR(g_bNoGUI, 1, "console debug_nogui: a debug or display switch")
EU4CP_GAME_VAR(g_pShowDebugBudgetAI, 8, "console debug_ai_budget: a debug or display switch")
EU4CP_GAME_VAR(g_bDebugGuiBounds, 1, "console guibounds: a debug or display switch")
EU4CP_GAME_VAR(g_bEnableGameController, 1, "console enable_game_controller: a debug or display switch")
EU4CP_GAME_VAR(g_bCrownLandLogTag, 8, "console debug_crownland: a debug or display switch")
EU4CP_GAME_VAR(g_BudgetingLogTag, 8, "console debug_budgettag: a debug or display switch")
EU4CP_GAME_VAR(g_bLogAllBudgets, 1, "console debug_budgetall: a debug or display switch")
EU4CP_GAME_VAR(g_bAddToHistory, 1, "console run_commands: a debug or display switch")
EU4CP_GAME_VAR(CMonarch_vtable, 0xb0, "vtable for CMonarch (objects point at +0x10; slot 1 is the deleting destructor)")
EU4CP_GAME_VAR(CHeir_vtable, 0xd0, "vtable for CHeir")
EU4CP_GAME_VAR(CForeignHeir_vtable, 0xd0, "vtable for CForeignHeir")
EU4CP_GAME_VAR(CQueen_vtable, 0xc8, "vtable for CQueen")
EU4CP_GAME_VAR(CLeader_vtable, 0x78, "vtable for CLeader")
EU4CP_GAME_VAR(CRebelFaction_vtable, 0x68, "vtable for CRebelFaction")
EU4CP_GAME_VAR(CAIArmy_vtable, 0x380, "vtable for CAIArmy (an AI army agent)")
EU4CP_GAME_VAR(g_ContinueSave, 32, "CString g_ContinueSave: the save -continuelastsave named (continue_game.json), else empty")
EU4CP_GAME_VAR(CBasicChecksum_vtable, 0x58, "vtable for CBasicChecksum (one of the 140 sync checksum parts)")
EU4CP_GAME_VAR(CLexer_nBase, 4, "int CLexer::_nBase (IsDynamic, inlined on Windows: _nBase < token < _nUsedLookupIndicies)")
EU4CP_GAME_VAR(CLexer_nUsedLookupIndicies, 4, "int CLexer::_nUsedLookupIndicies")
EU4CP_GAME_VAR(CButtonMenu_pMainButtonMenu, 8, "CButtonMenu* CButtonMenu::_pMainButtonMenu (made again when null)")
EU4CP_GAME_VAR(StrengthCache_Mutex, 8, "the AI strength caches' mutex (a pointer; Windows, where ClearCaches is inlined)")
EU4CP_GAME_VAR(StrengthCache_ListData, 8, "the AI strength caches' list: its data (an array of cache pointers)")
EU4CP_GAME_VAR(StrengthCache_ListSize, 4, "the AI strength caches' list: its size")
EU4CP_GAME_VAR(CApplication_pInstance, 8, "CApplication* - the application (Windows: what AccessInstance, inlined there, reads)")
EU4CP_GAME_VAR(CBattleResultChange_vtable, 8, "vtable for CBattleResultChange (Windows: its deleting destructor is shared)")
EU4CP_GAME_VAR(CMonarchChange_vtable, 8, "vtable for CMonarchChange (Windows)")
EU4CP_GAME_VAR(CHeirChange_vtable, 8, "vtable for CHeirChange (Windows: its deleting destructor is shared)")
EU4CP_GAME_VAR(CQueenChange_vtable, 8, "vtable for CQueenChange (Windows: its deleting destructor is shared)")
EU4CP_GAME_VAR(CNullMonarch_pNullMonarch, 8, "CNullMonarch* CNullMonarch::_pNullMonarch (the ruler of a country without one)")
EU4CP_GAME_VAR(CNullHeir_pNullHeir, 8, "CNullHeir* CNullHeir::_pNullHeir (the heir of a country without one)")
EU4CP_GAME_VAR(CNullQueen_pNullQueen, 8, "CNullQueen* CNullQueen::_pNullQueen (the consort of a country without one)")
EU4CP_GAME_VAR(CTooltipViewController_Offset,
               8,
               "CVector2<int> ToolTipOffset: how far tooltips are from the mouse pointer (0, 0 until the first one shows)")
EU4CP_GAME_VAR(CTooltipViewController_BigOffsetAbove,
               4,
               "int nResChangeThreshold: the screen height above which that is tooltip_offset_big (0 until the first one)")
