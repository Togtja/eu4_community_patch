// Windows field offsets: EU4CP_WINDOWS_FIELD(id, offset). The MSVC build lays out the game's classes differently
// from the Linux (GCC) one, so each offset is found again in eu4.exe.

// --- zip_libdeflate: PhysFS 3.0.1, only pointers and fixed-size integers, so as on Linux, except the miniz stream:
// its mz_ulong (total_in, total_out) is 4 bytes on Windows. Checked in ZIP_read: avail_in 0x40, next_out 0x48,
// avail_out 0x50, total_out 0x54 (32-bit).
EU4CP_WINDOWS_FIELD(PhysfsIo_Opaque, 0x08)
EU4CP_WINDOWS_FIELD(PhysfsIo_Read, 0x10)
EU4CP_WINDOWS_FIELD(PhysfsIo_Seek, 0x20)
EU4CP_WINDOWS_FIELD(PhysfsIo_Tell, 0x28)
EU4CP_WINDOWS_FIELD(PhysfsIo_Destroy, 0x48)
EU4CP_WINDOWS_FIELD(ZipFileInfo_Entry, 0x00)
EU4CP_WINDOWS_FIELD(ZipFileInfo_ArchiveIo, 0x08)
EU4CP_WINDOWS_FIELD(ZipFileInfo_CompressedPos, 0x10)
EU4CP_WINDOWS_FIELD(ZipFileInfo_UncompressedPos, 0x14)
EU4CP_WINDOWS_FIELD(ZipFileInfo_AvailIn, 0x40)
EU4CP_WINDOWS_FIELD(ZipFileInfo_TotalOut, 0x54)
EU4CP_WINDOWS_FIELD(ZipEntry_Offset, 0x38)
EU4CP_WINDOWS_FIELD(ZipEntry_GeneralBits, 0x44)
EU4CP_WINDOWS_FIELD(ZipEntry_CompressionMethod, 0x46)
EU4CP_WINDOWS_FIELD(ZipEntry_CompressedSize, 0x50)
EU4CP_WINDOWS_FIELD(ZipEntry_UncompressedSize, 0x58)

// CModifier (0xC0 bytes; operator+=, Clear, ~CModifier, GetValue at 0x1408E5E00): bool _bDense +0x10; the name, an
// MSVC string, +0x18; std::vector<const CModifier*> _Added +0x38; _Elements, a CPdxHybridArray with its vtable at
// +0x50, data +0x58, capacity +0x60, count +0x64 and 8 elements inline at +0x68; the owned list +0xA8.
EU4CP_WINDOWS_FIELD(CModifier_bDense, 0x10)
EU4CP_WINDOWS_FIELD(CModifier_AddedBegin, 0x38)
EU4CP_WINDOWS_FIELD(CModifier_AddedEnd, 0x40)
EU4CP_WINDOWS_FIELD(CModifier_AddedCap, 0x48)
EU4CP_WINDOWS_FIELD(CModifier_Elements, 0x50)
EU4CP_WINDOWS_FIELD(CModifier_ElementsData, 0x58)
EU4CP_WINDOWS_FIELD(CModifier_ElementsCapacity, 0x60)
EU4CP_WINDOWS_FIELD(CModifier_ElementsSize, 0x64)
// CCountryCachedData::GetModifiers: this + 8 is returned; its first int is 1 while being calculated (EU4Perf's
// CCD_Modifiers).
EU4CP_WINDOWS_FIELD(CCountryCachedData_Modifiers, 0x08)
EU4CP_WINDOWS_FIELD(CCountryModifiers_State, 0x00)
// CUnit::GetTotalNumOfCannons (0x140D52DB0): the call of operator+= at 0x140D52EB0 (the country's cached modifiers,
// GetModifiers() + 8), returning to 0x140D52EB5.
EU4CP_WINDOWS_FIELD(CUnit_GetTotalNumOfCannons_CountryMergeReturn, 0x105)
// CModifier::GetValue: _Definitions + type * 0x60 + 0x40 -> the value object (null = plain value), as on Linux.
EU4CP_WINDOWS_FIELD(ModifierDefinition_Size, 0x60)
EU4CP_WINDOWS_FIELD(ModifierDefinition_Transformer, 0x40)

// autotest. The game state's date (hours) +0x1DD0 (Linux +0x1DA0; TogglePauseCommon reads both at the same place);
// the idler's CGameSpeed* +0x408; AwaitPause's flag +0x18 (the inlined TogglePauseNoGUI at 0x140B78580); the
// application's quit flag +0x83 (the inlined DoQuitNextUpdate).
EU4CP_WINDOWS_FIELD(CGameState_Date, 0x1dd0)
EU4CP_WINDOWS_FIELD(CInGameIdler_GameSpeed, 0x408)
EU4CP_WINDOWS_FIELD(CGameSpeed_AwaitPause, 0x18)
EU4CP_WINDOWS_FIELD(CApplication_QuitNextUpdate, 0x83)

// session tracking. CInGameIdler::OnAltF4 (idler vtable slot +0x10) tests this flag, then disconnects the session with
// 3000, as Linux's tests +0x1B19.
EU4CP_WINDOWS_FIELD(CInGameIdler_Multiplayer, 0x19e1)

// trigger_ranks (MSVC containers). CTrigger: children +0x08, count +0x14, _nToken +0x50 (the node constructor).
// STriggerNode (0x48): _Token +0, _Children unordered_set +0x08 (max load, sentinel +0x10, size +0x18, buckets +0x20,
// mask +0x38); a set node holds the unique_ptr at +0x10. CTriggerOptimizer (0x90, GetInstance): _Profile +0x48
// (sentinel +0x50, size +0x58); a profile node holds the key at +0x10, the rank at +0x58 (GetProfileGuidedRank).
EU4CP_WINDOWS_FIELD(CTrigger_Children, 0x08)
EU4CP_WINDOWS_FIELD(CTrigger_ChildCount, 0x14)
EU4CP_WINDOWS_FIELD(CTrigger_Token, 0x50)
EU4CP_WINDOWS_FIELD(STriggerNode_Token, 0x00)
EU4CP_WINDOWS_FIELD(STriggerNode_ChildSet, 0x00) // ChildSetDestruct is ~STriggerNode here: it takes the node
EU4CP_WINDOWS_FIELD(STriggerNode_ChildListHead, 0x10)
EU4CP_WINDOWS_FIELD(STriggerNode_Size, 0x48)
EU4CP_WINDOWS_FIELD(TriggerSetNode_Child, 0x10)
EU4CP_WINDOWS_FIELD(TriggerOptimizer_Profile, 0x48)
EU4CP_WINDOWS_FIELD(TriggerOptimizer_ProfileListHead, 0x50)
EU4CP_WINDOWS_FIELD(TriggerOptimizer_ProfileCount, 0x58)
EU4CP_WINDOWS_FIELD(TriggerOptimizer_Size, 0x90)
EU4CP_WINDOWS_FIELD(TriggerProfileNode_Key, 0x10)
EU4CP_WINDOWS_FIELD(TriggerProfileNode_Rank, 0x58)

// music_parallel. AudioMusicCreate copies 0xe0 bytes of the desc to entity+0x10 (name at +0); AudioMusicOpen opens
// desc+0x40 and writes +0xc8 (PCM total), +0xd0 (ms), +0xd8 (channels), +0xdc (rate); it allocates its file with 0x350.
EU4CP_WINDOWS_FIELD(SMusicDesc_Path, 0x40)
EU4CP_WINDOWS_FIELD(SMusicDesc_Size, 0xe0)
EU4CP_WINDOWS_FIELD(SMusicDesc_ResultBegin, 0xc8)
EU4CP_WINDOWS_FIELD(SMusicDesc_ResultEnd, 0xe0)
EU4CP_WINDOWS_FIELD(AudioMusicFile_Size, 0x350)

// save_compress. The save's memory file (vtable 0x141da6c70): Read +0x20 (bool), WriteData +0x50, SeekStart +0x60
// (bool), GetSize +0x88 (int); CZipArchive's _pFile at +0. CGameStateSaveTask::operator() is 0x1405ce0c0..0x1405cf09c.
EU4CP_WINDOWS_FIELD(CFile_vRead, 0x20)
EU4CP_WINDOWS_FIELD(CFile_vWriteData, 0x50)
EU4CP_WINDOWS_FIELD(CFile_vSeekStart, 0x60)
EU4CP_WINDOWS_FIELD(CFile_vGetSize, 0x88)
EU4CP_WINDOWS_FIELD(CZipArchive_File, 0x00)
EU4CP_WINDOWS_FIELD(CGameStateSaveTask_RunSize, 0xfdc)

// speed5_frame_interval: RenderFrameIfNeeded indexes the interval table with this (speed - 1).
EU4CP_WINDOWS_FIELD(CGameState_GameSpeed, 0x1e08)

// fix_support_independence_crash (OnDisable's supporters loop).
EU4CP_WINDOWS_FIELD(CCountry_CachedData, 0x28c0)
EU4CP_WINDOWS_FIELD(CCountry_CasusBellis, 0x23c8)
EU4CP_WINDOWS_FIELD(CDependency_OnDisable_SubjectRefreshReturn, 0x134)

// autotest scenario (support_annex): OnDisable's supporters loop and the inlined GetTag lookups.
EU4CP_WINDOWS_FIELD(CCountry_IndependenceSupporters, 0x19a0)
EU4CP_WINDOWS_FIELD(CCountryDataBase_Countries, 0x118)
EU4CP_WINDOWS_FIELD(CCountryDataBase_TagBuckets, 0x148)
EU4CP_WINDOWS_FIELD(CDiplomaticAction_Response, 0x34)

// save_numbers: CToken, CWriter and CFile as eu4.pdb lists them (tools/reverse/winpdb.py --type).
EU4CP_WINDOWS_FIELD(CToken_Text, 0x04)
EU4CP_WINDOWS_FIELD(CToken_TextSize, 0x200)
EU4CP_WINDOWS_FIELD(CToken_Flag, 0x204)
EU4CP_WINDOWS_FIELD(CToken_Size, 0x208)
EU4CP_WINDOWS_FIELD(CWriter_File, 0x10)
EU4CP_WINDOWS_FIELD(CWriter_Binary, 0x18)
EU4CP_WINDOWS_FIELD(CWriter_Size, 0x20)
EU4CP_WINDOWS_FIELD(CFile_vWriteString, 0x38)
EU4CP_WINDOWS_FIELD(CFile_Type, 0x10)

// --- fix_subject_modifier_leak: CCountryModifiers::ModifiersFromSubjectToOverlord (CArray<CStaticModifier*>, an MSVC
// vector: first, last, end), filled by the overlord's modifier calculation (push_back, then CModifier::operator+= by
// reference into the total modifier at +8).
EU4CP_WINDOWS_FIELD(CCountryModifiers_SubjectModifiers, 0x6440)

// --- settings_menu (eu4.pdb layouts; slots from the vtables). MSVC has one destructor slot and puts overloads in
// reverse order, so the vtable offsets differ from Linux. TWindow: CWindowObservable at +0 (its vtable holds TWindow's
// own virtuals), CGuiObject at +0x30; CFixedWindow, CEU3DialogGui start with TWindow, CCheckBox and CInstantTextBox
// with CGuiObject. CSettingsScreen::SetupGamePane: (*(this+0x8e8))->vtable[0x180]("menu_settings_GAME", true).
// CGui::CreateButtonStandard: type = (gui+0xc8)->vtable[0x8](name); type->vtable[0x70](*(gui+0xc0), gui, 0,
// *(*(gui+0xc0)+0x490)). CEU3Dialog::Recreate: TryGetButton (0x78), then button+0xc8 vtable[0x8] attaches the
// observer. sizeof(CEU3Dialog) 0x1b8. CCheckBox::SetDown writes the state at +0x100.
EU4CP_WINDOWS_FIELD(CSettingsScreen_Idler, 0x408)
// SetupVideoPane, as on Linux: vtable[0x180], vtable[0x1a8], new(0x240), listbox->vtable[0x20](item, true).
// CSettingsItem: _nValue +0x58, _nOriginalValue, _Type +0x60; its CTooltipHandler base +0x50.
EU4CP_WINDOWS_FIELD(CSettingsScreen_Window, 0x8e8)
EU4CP_WINDOWS_FIELD(TWindow_vGetWindow, 0x180)
EU4CP_WINDOWS_FIELD(TWindow_vGetListbox, 0x1a8)
EU4CP_WINDOWS_FIELD(CListbox_vAddItem, 0x20)
EU4CP_WINDOWS_FIELD(CSettingsItem_Size, 0x240)
EU4CP_WINDOWS_FIELD(CSettingsItem_Window, 0x40)
EU4CP_WINDOWS_FIELD(CSettingsItem_Value, 0x58)
EU4CP_WINDOWS_FIELD(CSettingsItem_Type, 0x60)
EU4CP_WINDOWS_FIELD(CSettingsItem_TooltipHandler, 0x50)
EU4CP_WINDOWS_FIELD(CGui_TypeMap, 0xc8)
EU4CP_WINDOWS_FIELD(CGuiTypeMap_vFind, 0x08)
EU4CP_WINDOWS_FIELD(CGui_Graphics, 0xc0)
EU4CP_WINDOWS_FIELD(CGraphics_InstantiateArg, 0x490)
EU4CP_WINDOWS_FIELD(CGuiType_vInstantiate, 0x70)
EU4CP_WINDOWS_FIELD(TButton_Observable, 0xc8)
EU4CP_WINDOWS_FIELD(CButtonObservable_vAttach, 0x08)
EU4CP_WINDOWS_FIELD(CEU3Dialog_Window, 0x08)
EU4CP_WINDOWS_FIELD(CEU3Dialog_Size, 0x1b8)
EU4CP_WINDOWS_FIELD(CGuiObject_vGetName, 0xa0)
EU4CP_WINDOWS_FIELD(TWindow_vTryGetInstantTextBox, 0xa8)
EU4CP_WINDOWS_FIELD(CGuiObject_TooltipHandler, 0x58)
// CButtonStandard::_position; its CGuiObject vftable (0x141d82390) has MoveTo(CVector2<int>) at +0x288, as on Linux.
EU4CP_WINDOWS_FIELD(CButtonStandard_Position, 0x178)
EU4CP_WINDOWS_FIELD(CButtonStandard_vMoveTo, 0x288)
EU4CP_WINDOWS_FIELD(CCheckBox_State, 0x100)

// --- autotest ui steps: CGui::_guiObject (CArray<CGuiObject*>) at +0x110, CGuiObject::_ToBeKilled at +0xc4, CEditBox's
// CTextBuffer base at +0xc8 (eu4.pdb).
EU4CP_WINDOWS_FIELD(CGui_Objects, 0x110)
EU4CP_WINDOWS_FIELD(CGuiObject_ToBeKilled, 0xc4)
// No RTTI for these classes: a list entry that IsWindow (CGuiObject vtable +0x70) is TWindow's CGuiObject base (+0x30).
EU4CP_WINDOWS_FIELD(CGuiObject_vIsWindow, 0x70)
EU4CP_WINDOWS_FIELD(TWindow_GuiObject, 0x30)
// CFixedWindow::AttachObject pushes onto _AttachedObjects (+0x768); GetButton and GetGuiObject do not search it.
// GetGuiObject (a CGuiObject virtual) takes the window's CGuiObject part as this: its +0x768 is the window's +0x798.
EU4CP_WINDOWS_FIELD(CFixedWindow_AttachedObjects, 0x768)
EU4CP_WINDOWS_FIELD(CEditBox_TextBuffer, 0xc8)
EU4CP_WINDOWS_FIELD(CEditBox_HasFocus, 0x260)
EU4CP_WINDOWS_FIELD(CTextBuffer_Text, 0x30)
EU4CP_WINDOWS_FIELD(CTextBuffer_SelectionMode, 0x90)

// --- autotest desync: CCountry::_vPrestige (eu4.pdb).
EU4CP_WINDOWS_FIELD(CCountry_Prestige, 0xcf8)

// --- menu_no_restart's own exit (eu4.pdb layouts). CInGameIdler::Idle's Restart call returns at Idle + 0x2538. The
// Linux exit's fields are 8 bytes further on there (alert manager 0x13f8, war overview 0x10b0, minimap panel 0x10d8,
// war list 0x11a0, graphics 0x11b8, tutorial 0x1438); CGui::KillAll is inlined (each object's KillObject, then OnKillAll);
// CProvinceGraphics is 0x1400 bytes with its map icons at +0x848 (Linux 0x13d8, +0x818); new CFrontEnd: 0xb38 bytes.
EU4CP_WINDOWS_FIELD(CInGameIdler_Idle_RestartReturn, 0x2538)
EU4CP_WINDOWS_FIELD(CInGameIdler_AlertManager, 0x13f0)
EU4CP_WINDOWS_FIELD(CInGameIdler_WarOverview, 0x10a8)
EU4CP_WINDOWS_FIELD(CInGameIdler_MinimapPanel, 0x10d0)
EU4CP_WINDOWS_FIELD(CInGameIdler_WarList, 0x1198)
EU4CP_WINDOWS_FIELD(CInGameIdler_Graphics, 0x11b0)
EU4CP_WINDOWS_FIELD(CInGameIdler_Tutorial, 0x1430)
EU4CP_WINDOWS_FIELD(CEU3Idler_Gui, 0x50)
EU4CP_WINDOWS_FIELD(CEU3Idler_App, 0x328)
EU4CP_WINDOWS_FIELD(CApplication_Idler, 0x40)
EU4CP_WINDOWS_FIELD(CMinimapPanel_Minimap, 0x778)
EU4CP_WINDOWS_FIELD(CEU4Application_Map, 0x360)
EU4CP_WINDOWS_FIELD(CEU4Application_Graphics, 0x350)
EU4CP_WINDOWS_FIELD(CEU4Application_Gui, 0x358)
EU4CP_WINDOWS_FIELD(CEU3GraphicalMap_ProvinceGraphics, 0x70)
EU4CP_WINDOWS_FIELD(CProvinceGraphics_Size, 0x1400)
EU4CP_WINDOWS_FIELD(CProvinceGraphics_MapIcons, 0x848)
EU4CP_WINDOWS_FIELD(CGameState_MapRandomize, 0x2260)
EU4CP_WINDOWS_FIELD(CGameState_RandomWorldSeed, 0x2268)
EU4CP_WINDOWS_FIELD(CMapRandomize_Seed, 0xb0)
EU4CP_WINDOWS_FIELD(CFrontEnd_ViewState, 0x8f0)
EU4CP_WINDOWS_FIELD(CFrontEnd_Size, 0xb38)
EU4CP_WINDOWS_FIELD(CAlertManager_Size, 0x7000)
EU4CP_WINDOWS_FIELD(CGui_vOnKillAll, 0xc8)
EU4CP_WINDOWS_FIELD(CGuiObject_vKillObject, 0x78)

// --- menu_no_restart: the old game's commands. CSession::Update: (session+0x58)->vtable[0x38](false); ProcessCommands:
// (session+0x58)->vtable[0x48]() and [0x88]() lists (node: command +0, next +0x10) appended to _OrderList (+0x140).
// The application's session: _pSession at +0x370.
EU4CP_WINDOWS_FIELD(CEU4Application_Session, 0x370)
EU4CP_WINDOWS_FIELD(CSession_Server, 0x58)
EU4CP_WINDOWS_FIELD(CSession_Pending, 0x140)
EU4CP_WINDOWS_FIELD(CServer_vUpdate, 0x38)
EU4CP_WINDOWS_FIELD(CServer_vCollect, 0x48)
EU4CP_WINDOWS_FIELD(CServer_vAsyncCommands, 0x88)

// --- menu_no_restart's fixes (eu4.pdb): CGameState::_PotentialCorruption (the multiplayer lock's reason),
// CCurrentGameState::_bIsCloudSave, CAchievementsManager's _CompletedIds, _LastLoadedIndexes and
// _OriginalPlayerCountry (the Continue save's tag), CEU4Application::_pContinueSave (an SSaveInfo: CBasicSaveInfo,
// then CSaveHeaderInfo at +0x88); CFrontEndState::Update's availability call returns at +0x50.
EU4CP_WINDOWS_FIELD(CGameState_MultiplayerLock, 0x23b4)
EU4CP_WINDOWS_FIELD(CCurrentGameState_CloudSave, 0x7481)
EU4CP_WINDOWS_FIELD(CAchievementsManager_Completed, 0x50)
EU4CP_WINDOWS_FIELD(CAchievementsManager_LastLoaded, 0x88)
EU4CP_WINDOWS_FIELD(CAchievementsManager_ExpectedTag, 0x80)
EU4CP_WINDOWS_FIELD(CEU4Application_ContinueInfo, 0x5d8)
EU4CP_WINDOWS_FIELD(UpdateMultiplayerButton_AvailabilityReturn, 0x50)

// --- menu_no_restart's Back (eu4.pdb): CSession::_bIsDummy, CApplication::_bDoQuit and _bRestart (Back sets both,
// its Restart inlined).
EU4CP_WINDOWS_FIELD(CSession_IsDummy, 0x55)
EU4CP_WINDOWS_FIELD(CApplication_QuitFlags, 0x83)

// --- fix_reset_leaks (eu4.pdb layouts): CCountry::_HasIdeaGroup, _Estates (CEstate 0xa8 bytes, its temporary influence
// and loyalty modifiers at +0x58 and +0x70); the history entries' _pBattleResult and _pNew (+0x40); CLeader::_pUnit and
// its _CountryTag's valid flag (+0x70 + 7); CRebelFaction's _Units, _RebelLeaders, _PossibleRevoltProvinces,
// _OccupiedProvinces, _bInDelete; CReferenceObject::_ID (CID: type first, at +0x10; Destroy writes 0xFFFE there) and
// _bIsCreated; CAIKing::_ArmyAgents, _KillList; CAIAgent::_pOwner, _AgentList; CTextureHandler::_TextureAlphas (a
// CPdxArray of 32-byte vector<bool>: data +0x50, size +0x5c); UpdateCenterOfTradeGlobalModifier is 0x200 bytes (one
// AddTemporaryModifier call); CInstantTextBox::_pPanGesture, its CGestureObserver base;
// CGuiObject::_GestureRecognizers; CGestureRecognizer's _TrackedFingers and _Observers. ResetGame deletes the old game
// state at +0x302, its return at +0x31d.
EU4CP_WINDOWS_FIELD(CCountry_IdeaGroupTable, 0x10a0)
EU4CP_WINDOWS_FIELD(CBattleResultChange_Battle, 0x40)
EU4CP_WINDOWS_FIELD(CMonarchChange_Character, 0x40)
EU4CP_WINDOWS_FIELD(CCountry_Estates, 0x21b0)
EU4CP_WINDOWS_FIELD(CEstate_Size, 0xa8)
EU4CP_WINDOWS_FIELD(CEstate_TemporaryValues1, 0x58)
EU4CP_WINDOWS_FIELD(CEstate_TemporaryValues2, 0x70)
EU4CP_WINDOWS_FIELD(CLeader_Unit, 0x58)
EU4CP_WINDOWS_FIELD(CLeader_TagValid, 0x77)
EU4CP_WINDOWS_FIELD(CRebelFaction_Units, 0xe8)
EU4CP_WINDOWS_FIELD(CRebelFaction_Leaders, 0x150)
EU4CP_WINDOWS_FIELD(CRebelFaction_RevoltProvinces, 0x168)
EU4CP_WINDOWS_FIELD(CRebelFaction_Occupied, 0x118)
EU4CP_WINDOWS_FIELD(CRebelFaction_InDelete, 0x188)
EU4CP_WINDOWS_FIELD(CReferenceObject_IdType, 0x10)
EU4CP_WINDOWS_FIELD(CReferenceObject_Registered, 0x18)
EU4CP_WINDOWS_FIELD(CAIKing_ArmyAgents, 0xc50)
EU4CP_WINDOWS_FIELD(CAIKing_KillList, 0xac8)
EU4CP_WINDOWS_FIELD(CAIAgent_Owner, 0x38)
EU4CP_WINDOWS_FIELD(CAIAgent_Children, 0x40)
EU4CP_WINDOWS_FIELD(CTextureHandler_MaskData, 0x50)
EU4CP_WINDOWS_FIELD(CTextureHandler_MaskCount, 0x5c)
EU4CP_WINDOWS_FIELD(UpdateCenterOfTradeGlobalModifier_Size, 0x200)
EU4CP_WINDOWS_FIELD(CInstantTextBox_PanGesture, 0x210)
EU4CP_WINDOWS_FIELD(CInstantTextBox_GestureObserver, 0xc8)
EU4CP_WINDOWS_FIELD(CGuiObject_Gestures, 0x90)
EU4CP_WINDOWS_FIELD(CGestureRecognizer_Fingers, 0x8)
EU4CP_WINDOWS_FIELD(CGestureRecognizer_Observers, 0x28)
EU4CP_WINDOWS_FIELD(CEU4Application_ResetGame_GameStateDeleteReturn, 0x31d)
// CMonarch (eu4.pdb): _pReligion, _pCulture, _pDynasty, _RulerFlags
EU4CP_WINDOWS_FIELD(CMonarch_Religion, 0x58)
EU4CP_WINDOWS_FIELD(CMonarch_Culture, 0x60)
EU4CP_WINDOWS_FIELD(CMonarch_Dynasty, 0x68)
EU4CP_WINDOWS_FIELD(CMonarch_RulerFlags, 0xa0)
// Gameplay patches (eu4.pdb; the code offsets are return addresses of calls, checked by each patch at install)
EU4CP_WINDOWS_FIELD(CGameState_Loader, 0x74c8)
EU4CP_WINDOWS_FIELD(CCountry_Tag, 0x20)
EU4CP_WINDOWS_FIELD(CCountry_TagType, 0x26)             // CCountryTag::_Type
EU4CP_WINDOWS_FIELD(CCountry_NumOwnedProvinces, 0x1344) // _OwnedProvinces (+0x1330), a CPdxArray: _nSize
EU4CP_WINDOWS_FIELD(CCountry_NeedsRefresh, 0x2882)
EU4CP_WINDOWS_FIELD(CCountry_NeedsRefreshFileline, 0x2858)
EU4CP_WINDOWS_FIELD(CGameState_MonthlyUpdate_CountryReturn, 0x6b8)
EU4CP_WINDOWS_FIELD(CCountry_DailyUpdateSerial_EstatesReturn, 0x12f0)
EU4CP_WINDOWS_FIELD(CCountry_MonthlyUpdate_ArmyTraditionReturn, 0x2cff)
EU4CP_WINDOWS_FIELD(CCountry_MonthlyUpdate_NavyTraditionReturn, 0x2d1a)
EU4CP_WINDOWS_FIELD(CCountry_MonthlyUpdate_CalculateModifierReturn, 0x2dc5)
// The multiplayer handshake (eu4.pdb): CSession::_Version; CVersion::_HexExeDigest, which CVersion::operator== compares
EU4CP_WINDOWS_FIELD(CSession_Version, 0x488)
EU4CP_WINDOWS_FIELD(CSession_BadVersion, 0x620)
EU4CP_WINDOWS_FIELD(CVersion_Name, 0xf0)
EU4CP_WINDOWS_FIELD(CVersion_DataChecksum, 0x118)
EU4CP_WINDOWS_FIELD(CVersion_ExeChecksum, 0x138)
// Names and offsets from eu4.pdb.
EU4CP_WINDOWS_FIELD(CGraphicsSettings_Resolution, 0xe0)
EU4CP_WINDOWS_FIELD(CGraphicsSettings_GuiScale, 0xf8)
EU4CP_WINDOWS_FIELD(CBitmapFont_Graphics, 0x48)
EU4CP_WINDOWS_FIELD(CBitmapFont_AssetPath, 0xe0)
EU4CP_WINDOWS_FIELD(CBitmapFont_ScaledAssetPath, 0x100)
EU4CP_WINDOWS_FIELD(CBitmapFont_CharacterScale, 0x968) // _CharacterSet 0x120 + _vScale 0x848; _vFontScale (0x974) is never read
EU4CP_WINDOWS_FIELD(CGraphics_GuiScale, 0x32600)
EU4CP_WINDOWS_FIELD(CBitmapFont_CharacterSet, 0x120)
EU4CP_WINDOWS_FIELD(CBitmapFont_LostDevice, 0x40)
EU4CP_WINDOWS_FIELD(CGraphics_TextureHandler, 0x480)
EU4CP_WINDOWS_FIELD(CGraphics_LostDeviceInterfaces, 0x518)
EU4CP_WINDOWS_FIELD(CLostDeviceInterface_vOnLostDevice, 0x8)
