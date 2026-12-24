// Game functions the patches use, by a platform-neutral id.
// EU4CP_GAME_FN(id, readable signature)
// Every platform maps each id to an address: Linux by symbol name (linux/LinuxSymbols.inc), Windows by signature.
// An id a platform cannot resolve disables only the patches that require it.

EU4CP_GAME_FN(CGameState_HandleDailyTick, "void CGameState::HandleDailyTick()")
EU4CP_GAME_FN(CGameState_MonthlyUpdate, "void CGameState::MonthlyUpdate(bool)")

// CModifier (modifiers_fast). CFixedPoint is passed by pointer (it is not trivially copyable).
EU4CP_GAME_FN(CModifier_AddAssign, "CModifier& CModifier::operator+=(const CModifier&)")
EU4CP_GAME_FN(CModifier_ElementsEmplaceBack,
              "void CPdxArray<CModifier::SModifierElement,int>::EmplaceBack(ModifierType&, CFixedPoint&)")
EU4CP_GAME_FN(CModifier_AddedGrowInsert,
              "the slow path of _Added.push_back(const CModifier*) (libstdc++: vector::_M_realloc_insert)")
EU4CP_GAME_FN(CModifier_Construct, "CModifier::CModifier() (self-test only)")
EU4CP_GAME_FN(CModifier_Destruct, "CModifier::~CModifier(), non-deleting (self-test only)")
EU4CP_GAME_FN(CModifier_MakeDenseAndClear, "void CModifier::MakeDenseAndClear() (self-test only)")
EU4CP_GAME_FN(CModifier_SetValue, "void CModifier::SetValue(ModifierType, CFixedPoint) (self-test only)")
// Where MSVC inlined EmplaceBack, the constructor, MakeDenseAndClear and SetValue (Windows), the patch does their
// part itself with these.
EU4CP_GAME_FN(CModifier_Clear, "void CModifier::Clear() (self-test only)")
EU4CP_GAME_FN(Game_OperatorNewArray, "void* operator new[](size_t), the game's (what the inlined EmplaceBack grows with)")
EU4CP_GAME_FN(CCountryCachedData_GetModifiers, "const CCountryModifiers* CCountryCachedData::GetModifiers() const")

// Start-up phases (measure: time to the main menu)
EU4CP_GAME_FN(CApplication_Init, "void CApplication::Init()")
EU4CP_GAME_FN(CEU4Application_LoadDatabases, "void CEU4Application::LoadDatabases()")
EU4CP_GAME_FN(CApplication_LoadAssets, "void CApplication::LoadAssets(bool, bool, const char*)")
EU4CP_GAME_FN(CApplication_InitPostRead, "void CApplication::InitPostRead()")
EU4CP_GAME_FN(CDLCManager_VerifyAllDLCOwnership,
              "void CDLCManager::VerifyAllDLCOwnership(bool) (timed by measure only; never patched)")
EU4CP_GAME_FN(CFrontEndState_Show, "void CFrontEndState::Show() (the main menu is shown)")

// PhysFS 3.0.1 (statically linked into the game; its zip archiver inflates with miniz)
EU4CP_GAME_FN(PhysFS_ZIP_read, "PHYSFS_sint64 ZIP_read(PHYSFS_Io*, void*, PHYSFS_uint64) (physfs_archiver_zip.c)")
EU4CP_GAME_FN(PhysFS_ZIP_destroy, "void ZIP_destroy(PHYSFS_Io*) (physfs_archiver_zip.c)")
EU4CP_GAME_FN(PHYSFS_setErrorCode, "void PHYSFS_setErrorCode(PHYSFS_ErrorCode)")
EU4CP_GAME_FN(PHYSFS_init, "int PHYSFS_init(const char*) (self-test only)")
EU4CP_GAME_FN(PHYSFS_deinit, "int PHYSFS_deinit() (self-test only)")
EU4CP_GAME_FN(PHYSFS_isInit, "int PHYSFS_isInit() (self-test only)")
EU4CP_GAME_FN(PHYSFS_mount, "int PHYSFS_mount(const char*, const char*, int) (self-test only)")
EU4CP_GAME_FN(PHYSFS_openRead, "PHYSFS_File* PHYSFS_openRead(const char*) (self-test only)")
EU4CP_GAME_FN(PHYSFS_readBytes, "PHYSFS_sint64 PHYSFS_readBytes(PHYSFS_File*, void*, PHYSFS_uint64) (self-test only)")
EU4CP_GAME_FN(PHYSFS_close, "int PHYSFS_close(PHYSFS_File*) (self-test only)")
EU4CP_GAME_FN(PHYSFS_enumerateFiles, "char** PHYSFS_enumerateFiles(const char*) (self-test only)")
EU4CP_GAME_FN(PHYSFS_freeList, "void PHYSFS_freeList(void*) (self-test only)")
EU4CP_GAME_FN(PHYSFS_stat, "int PHYSFS_stat(const char*, PHYSFS_Stat*) (self-test only)")

// Music assets (start-up)
EU4CP_GAME_FN(AudioMusicCreate, "CAudioMusic* AudioMusicCreate(AudioContextAUDIO*, const SMusicDesc*)")
EU4CP_GAME_FN(AudioMusicOpen, "AudioMusicFileAUDIOFILE* AudioMusicOpen(SMusicDesc*, bool inMemory)")
EU4CP_GAME_FN(AudioMusicClose, "void AudioMusicClose(AudioMusicFileAUDIOFILE*) (null: nothing)")
// Windows inlines AudioMusicClose in AudioMusicCreate as these two (if the file is not null).
EU4CP_GAME_FN(AudioMusic_ovClear, "int ov_clear(OggVorbis_File*), on the file AudioMusicOpen returns")
EU4CP_GAME_FN(Game_OperatorDeleteSized, "void operator delete(void*, size_t), the game's")
EU4CP_GAME_FN(NAssetFactoryAudio_LoadAssetsAudio,
              "void NAssetFactoryAudio::LoadAssetsAudio(AudioContextAUDIO*, bool, const char*, const char*, const "
              "CArray<CString>&, const char*)")

// Trigger optimisation (start-up, InitGame). On Windows OptimizeTriggers is inlined into InitGame.
EU4CP_GAME_FN(CTriggerDataBase_OptimizeTriggers, "void CTriggerDataBase::OptimizeTriggers()")
EU4CP_GAME_FN(CEU4Application_InitGame, "void CEU4Application::InitGame()")
EU4CP_GAME_FN(CTriggerOptimizer_GetProfileGuidedRank, "uint64 CTriggerOptimizer::GetProfileGuidedRank(const CTrigger*) const")
EU4CP_GAME_FN(CTriggerOptimizer_Construct, "CTriggerOptimizer::CTriggerOptimizer() (self-test only)")
EU4CP_GAME_FN(STriggerNode_FromTrigger, "STriggerNode::STriggerNode(const CTrigger*) (self-test only)")
// Called with node + STriggerNode_ChildSet: Linux binds the set's destructor, Windows ~STriggerNode (the field is 0).
EU4CP_GAME_FN(STriggerNode_ChildSetDestruct, "~unordered_set<unique_ptr<STriggerNode>>() (self-test only)")
EU4CP_GAME_FN(TriggerProfile_Subscript, "unordered_map<STriggerNode, uint64>::operator[](STriggerNode&&) (self-test only)")
EU4CP_GAME_FN(TriggerProfile_TryEmplace,
              "pair<iterator, bool> unordered_map<STriggerNode, uint64>::try_emplace(const STriggerNode&) (Windows "
              "self-test only)")

EU4CP_GAME_FN(NDefines_LoadDefines, "void NDefines::LoadDefines(const char* file, bool)")

// Saves (save_compress).
EU4CP_GAME_FN(CZipArchive_WriteDeflateCompressed,
              "unsigned CZipArchive::WriteDeflateCompressed(CFile* src, uint8* scratch, ulong scratchSize, uint32& crc, level)")
EU4CP_GAME_FN(CZipArchive_AddFile, "void CZipArchive::AddFile(CFile*, const CString& name, method, level)")
EU4CP_GAME_FN(CGameStateSaveTask_Run, "void CGameStateSaveTask::operator()() const - builds a save: content, checksum, zip")
EU4CP_GAME_FN(zlib_zlibVersion, "const char* zlibVersion() - the game's zlib 1.2.8")
EU4CP_GAME_FN(zlib_deflateInit2_, "int deflateInit2_(z_stream*, level, method, windowBits, memLevel, strategy, version, size)")
EU4CP_GAME_FN(zlib_deflate, "int deflate(z_stream*, int flush)")
EU4CP_GAME_FN(zlib_deflateEnd, "int deflateEnd(z_stream*)")
EU4CP_GAME_FN(zlib_deflateSetDictionary, "int deflateSetDictionary(z_stream*, const Bytef*, uInt)")
EU4CP_GAME_FN(zlib_inflateInit2_, "int inflateInit2_(z_stream*, windowBits, version, size) (self-test and verify)")
EU4CP_GAME_FN(zlib_inflate, "int inflate(z_stream*, int flush) (self-test and verify)")
EU4CP_GAME_FN(zlib_inflateEnd, "int inflateEnd(z_stream*) (self-test and verify)")
EU4CP_GAME_FN(zlib_crc32, "uLong crc32(uLong crc, const Bytef*, uInt) (self-test)")

// Numbers in saves (save_numbers).
EU4CP_GAME_FN(CToken_CtorInt, "CToken::CToken(int) - type 0xC, sprintf(\"%d\")")
EU4CP_GAME_FN(CToken_CtorUInt, "CToken::CToken(unsigned) - type 0x14, sprintf(\"%u\")")
EU4CP_GAME_FN(CToken_CtorFixed, "CToken::CToken(const CFixedPoint&) - type 0xD, snprintf(\"%d.%03d\")")
EU4CP_GAME_FN(CWriter_WriteToken, "void CWriter::Write(const CToken&)")
EU4CP_GAME_FN(CLexer_IsDynamic, "bool CLexer::IsDynamic(int token)")
EU4CP_GAME_FN(CWriter_Ctor, "CWriter::CWriter(CFile*, bool ownsFile) (self-test)")
// Windows only: there the int constructors are inlined, so the callers with the most numbers are patched too.
EU4CP_GAME_FN(CWriter_WriteFixed, "void CWriter::Write(CFixedPoint) (passed by address)")
EU4CP_GAME_FN(CWriter_WriteShorts, "void CWriter::WriteUniformWithSpace(int label, const CArray<short>&)")
EU4CP_GAME_FN(CWriter_WriteLabel, "void CWriter::WriteLabel(int)")
EU4CP_GAME_FN(CWriter_WriteStartList, "void CWriter::WriteStartList()")
EU4CP_GAME_FN(CWriter_WriteIndent, "void CWriter::WriteIndent()")
EU4CP_GAME_FN(CWriter_WriteSpace, "void CWriter::WriteSpace()")
EU4CP_GAME_FN(CWriter_WriteNewLine, "void CWriter::WriteNewLine()")
EU4CP_GAME_FN(CWriter_WriteEndList, "void CWriter::WriteEndList()")

// Session tracking (core).
EU4CP_GAME_FN(CSession_SetVersion, "void CSession::SetVersion(const CVersion&) - the version exchanged when a player joins")
EU4CP_GAME_FN(CSession_SetBadVersion, "void CSession::SetBadVersion(const CVersion&) - joining: the host has this other version")
EU4CP_GAME_FN(CString_AppendCStr, "CString& CString::operator+=(const char*)")
EU4CP_GAME_FN(CVersion_Assign,
              "CVersion& CVersion::operator=(const CVersion&) (Windows: what the inlined CSession::SetVersion calls)")
EU4CP_GAME_FN(CInGameIdler_Ctor,
              "CInGameIdler::CInGameIdler(CEU3Graphics*, CEU3Gui*, CEU4Application&, const CMultiplayerConfiguration&, const "
              "CEU3Camera*) - once per game started")

// diplomacy_change_monthly
EU4CP_GAME_FN(CCountry_CheckDiplomacyChange, "void CCountry::DailyUpdateSerialCheckDiplomacyChange()")
EU4CP_GAME_FN(CGregorianDate_GetDayOfMonth, "int CGregorianDate::GetDayOfMonth() const (1-based)")

// monthly_skip_dead_tags
EU4CP_GAME_FN(CCountry_MonthlyUpdateSerial, "void CCountry::MonthlyUpdateSerial(bool, bool)")

// autotest (tools/test/autotest.sh)
EU4CP_GAME_FN(CInGameIdler_Idle, "void CInGameIdler::Idle(bool) - every frame in a game, main thread")
// TogglePauseNoGUI is CGameSpeed::AwaitPause (a flag) then TogglePauseCommon(false); Windows inlines it, so the
// autotest does those two steps itself. GetTotalDays and DoQuitNextUpdate are inlined too: hours / 24, a flag.
EU4CP_GAME_FN(CInGameIdler_TogglePauseCommon, "void CInGameIdler::TogglePauseCommon(bool from_gui)")
EU4CP_GAME_FN(CGameState_SetGamespeed, "void CGameState::SetGamespeed(int) - 0-based, 4 = speed 5")
EU4CP_GAME_FN(CGameSpeed_IsActuallyPaused, "bool CGameSpeed::IsActuallyPaused() const")
EU4CP_GAME_FN(CApplication_AccessInstance, "CApplication& CApplication::AccessInstance()")

// autotest scenario (test only)
EU4CP_GAME_FN(CCountryDataBase_GetTag, "CCountryTag CCountryDataBase::GetTag(const char*, bool) const")
EU4CP_GAME_FN(CSupportIndependenceAction_Ctor,
              "CSupportIndependenceAction::CSupportIndependenceAction(CCountryTag from, CCountryTag to, CEU3Date)")
EU4CP_GAME_FN(CSupportIndependenceAction_ExecuteDerived, "void CSupportIndependenceAction::ExecuteDerived() const")
EU4CP_GAME_FN(CCountry_Annex, "void CCountry::Annex(CCountryTag target, bool, bool, bool, bool, bool, bool)")

// estates_monthly_validity
EU4CP_GAME_FN(CCountry_UpdateEstates, "void CCountry::UpdateEstates(bool monthlyDay, bool)")
EU4CP_GAME_FN(CEstateType_IsValidForCountry, "bool CEstateType::IsValidForCountry(CCountryTag, CString*) const")
EU4CP_GAME_FN(CCountry_HasEstate, "bool CCountry::HasEstate(const CEstateType*) const")
EU4CP_GAME_FN(CCountry_DailyUpdateSerial, "void CCountry::DailyUpdateSerial()")

// tradition_refresh
EU4CP_GAME_FN(CCountry_SetArmyTradition, "void CCountry::SetArmyTradition(CFixedPoint)")
EU4CP_GAME_FN(CCountry_SetNavyTradition, "void CCountry::SetNavyTradition(CFixedPoint)")
EU4CP_GAME_FN(CCountry_AddArmyTradition,
              "void CCountry::AddArmyTradition(CFixedPoint) - Set with the sum (Windows: the monthly decay calls it)")
EU4CP_GAME_FN(CCountry_AddNavyTradition,
              "void CCountry::AddNavyTradition(CFixedPoint) - Set with the sum (Windows: the monthly decay calls it)")
EU4CP_GAME_FN(CCountry_CalculateModifier, "void CCountry::CalculateModifier(const char*, bool)")

// fix_support_independence_crash
EU4CP_GAME_FN(CDependency_OnDisable, "void CDependency::OnDisable(bool, bool)")
EU4CP_GAME_FN(CCountry_RefreshKnowledge, "void CCountry::RefreshKnowledge(const char*)")
EU4CP_GAME_FN(CCountry_UpdateCasusBellis, "void CCountry::UpdateCasusBellis(bool, const char*)")
// What CCountry::UpdateCasusBellis forwards to, on CCountry_CasusBellis (Windows inlines the forwarder).
EU4CP_GAME_FN(CCountryCasusBellis_UpdateCasusBellis, "void CCountryCasusBellis::UpdateCasusBellis(bool, const char*)")
EU4CP_GAME_FN(CCountryCachedData_CalcDiploRelations, "void CCountryCachedData::CalcDiploRelations()")
// companion mod (core/Runtime.cpp)
EU4CP_GAME_FN(MountGameVFS,
              "void MountGameVFS(CDLCManager&, const CString&, bool) - mounts the DLCs and mods; interface files and texts are "
              "read after it")
// settings_menu
EU4CP_GAME_FN(VFSInit,
              "bool VFSInit(const char*, const char*, bool) - sets the file system up; mounting the game's own "
              "folder is its last step")
EU4CP_GAME_FN(CAchievementsManager_SetValidated,
              "void CAchievementsManager::SetValidated(bool) (true: the data checksum is the unmodded game's)")
EU4CP_GAME_FN(PdxLocalizeAndReplace, "CString PdxLocalizeAndReplace(const char*, const CPdxLocalizeKeyValuePair*, int)")
EU4CP_GAME_FN(CSettingsScreen_SetupGamePane, "void CSettingsScreen::SetupGamePane()")
EU4CP_GAME_FN(CSettingsScreen_SetupVideoPane, "void CSettingsScreen::SetupVideoPane() - fills the list of the video settings")
EU4CP_GAME_FN(CAccessibilitySettingsPane_Setup, "void CAccessibilitySettingsPane::Setup(TWindow*) - finds its widgets")
EU4CP_GAME_FN(CSettingsScreen_Apply, "void CSettingsScreen::Apply() - stores every row and the rest, and saves")
EU4CP_GAME_FN(CSettingsItem_Ctor, "CSettingsItem::CSettingsItem(int type, const CArray<CString>& values, int current) - a row")
EU4CP_GAME_FN(CSettingsItem_Store, "void CSettingsItem::Store() - puts the row's value into the game's settings")
EU4CP_GAME_FN(CSettingsItem_GetToolTip, "bool CSettingsItem::GetToolTip(CGuiObject*, CToolTip&) const")
EU4CP_GAME_FN(CInstantTextBox_ChangeString, "void CInstantTextBox::ChangeString(const CString&, bool)")
EU4CP_GAME_FN(CFixedWindow_AttachObject, "void CFixedWindow::AttachObject(const CString&, CGuiObject*)")
EU4CP_GAME_FN(CGui_AddGuiObject, "void CGui::AddGuiObject(CGuiObject*) - from then on the object is updated every frame")
EU4CP_GAME_FN(CFixedWindow_GetCheckbox, "CCheckBox* CFixedWindow::GetCheckbox(const CString&)")
EU4CP_GAME_FN(CCheckBox_ActivateCurrentState,
              "void CCheckBox::ActivateCurrentState(CMouse*) - shows the state at CCheckBox_State (null: no mouse)")
EU4CP_GAME_FN(CEU3Dialog_Ctor,
              "CEU3Dialog::CEU3Dialog(CEU3Idler*, const CString&, const std::function<void()>&, const std::function<void()>&)")
EU4CP_GAME_FN(CEU3Idler_AddUpdateable, "void CEU3Idler::AddUpdateable(CUpdateable*)")
EU4CP_GAME_FN(CApplication_CanRestart, "bool CApplication::CanRestart() const - true: exit to menu restarts the process")
EU4CP_GAME_FN(CInGameIdler_EndGame, "void CInGameIdler::EndGame() - asks for exit to the main menu")
EU4CP_GAME_FN(EU4SaveGameHelper_HandleLocalSave,
              "int EU4SaveGameHelper::HandleLocalSave(CString name, bool, bool, bool, bool, const std::vector<CString>& folder)")
EU4CP_GAME_FN(CEU3Idler_UpdateTI, "void CEU3Idler::UpdateTI() - marks the map's text for an update")
EU4CP_GAME_FN(CEU4Application_ResetGame, "void CEU4Application::ResetGame(bool) - replaces the game state with a new one")
EU4CP_GAME_FN(
    CConsoleCmdManager_Execute,
    "void CConsoleCmdManager::Execute(CArray<CString> const&) - runs one console command (console window, run files, run_year)")
EU4CP_GAME_FN(
    CStrengthFactorCacheManager_ClearCaches,
    "static void CStrengthFactorCacheManager::ClearCaches() - empties every thread's AI strength cache (locks CacheListMutex)")
EU4CP_GAME_FN(CCountryModifiers_Destructor,
              "CCountryModifiers::~CCountryModifiers() - frees the subjects' modifier vector but not the modifiers in it")
EU4CP_GAME_FN(CGameState_RenderFrameIfNeeded,
              "void CGameState::RenderFrameIfNeeded(bool, char const*, int) - draws a frame inside a game day once "
              "gGameSpeedRenderInterval[speed] has passed")
EU4CP_GAME_FN(SDL_PumpEvents, "SDL2: void SDL_PumpEvents()")
EU4CP_GAME_FN(SDL_PeepEvents, "SDL2: int SDL_PeepEvents(SDL_Event*, int, SDL_eventaction, Uint32, Uint32)")
EU4CP_GAME_FN(
    CSubUnit_GetAllModifiers,
    "CModifier CSubUnit::GetAllModifiers(bool, bool) const - a unit's own, its country's, its leader's and flagship's modifiers")
EU4CP_GAME_FN(CUnit_GetTotalNumOfCannons,
              "int CUnit::GetTotalNumOfCannons() const - a fleet's cannons (monthly fleet score, AI naval checks)")
EU4CP_GAME_FN(CShip_GetCannons, "int CShip::GetCannons(CModifier const&, CString* description) const")
EU4CP_GAME_FN(CModifier_Destructor, "CModifier::~CModifier() (complete-object, not deleting)")
EU4CP_GAME_FN(CFrontEndView_GetMultiplayerAvailability,
              "int CFrontEndView::GetMultiplayerAvailability() const - 0: the main menu's Multiplayer button is enabled")
EU4CP_GAME_FN(CFrontEndState_MultiPlayer, "void CFrontEndState::MultiPlayer() - the main menu's Multiplayer button was clicked")
EU4CP_GAME_FN(CFrontEndState_UpdateMultiplayerButton,
              "void CFrontEndState::UpdateMultiplayerButton() - enables or greys out the Multiplayer button")
EU4CP_GAME_FN(NDialog_ShowConfirm,
              "CConfirmDialog* NDialog::ShowConfirm(const CString& title, const CString& text, bool, const "
              "std::function<void()>& yes, const std::function<void()>& no)")
EU4CP_GAME_FN(CApplication_Restart,
              "void CApplication::Restart(const CArray<CString>& arguments) - restart the process (vanilla's exit to menu passes "
              "-skiplauncher)")
EU4CP_GAME_FN(CCountry_Destructor, "CCountry::~CCountry() (complete and base object destructor)")
EU4CP_GAME_FN(CCurrentGameState_RecreateInstance,
              "void CCurrentGameState::RecreateInstance() - the reset's end of the old game state")
EU4CP_GAME_FN(CHistoryDataBase_DestroyDatabase,
              "void CHistoryDataBase::DestroyDatabase() - the reset's end of the history read from the files")
EU4CP_GAME_FN(CBattleResultChange_DeletingDestructor, "CBattleResultChange::~CBattleResultChange() [deleting]")
EU4CP_GAME_FN(CBattleResult_DeletingDestructor, "CBattleResult::~CBattleResult() [deleting]")
EU4CP_GAME_FN(CMonarchChange_DeletingDestructor, "CMonarchChange::~CMonarchChange() [deleting]")
EU4CP_GAME_FN(CHeirChange_DeletingDestructor, "CHeirChange::~CHeirChange() [deleting]")
EU4CP_GAME_FN(CQueenChange_DeletingDestructor, "CQueenChange::~CQueenChange() [deleting]")
EU4CP_GAME_FN(CMonarch_Destructor, "CMonarch::~CMonarch() (base object; CHeir, CForeignHeir and CQueen end here)")
EU4CP_GAME_FN(CEstateValue_DeletingDestructor, "CEstateValue::~CEstateValue() [deleting]")
EU4CP_GAME_FN(CCountry_Clear, "void CCountry::Clear() - empties a country (each one at the world reset, and a country that dies)")
EU4CP_GAME_FN(CReferenceObject_GetAllOfType,
              "static void CReferenceObject::GetAllOfType(unsigned type, CArray<CReferenceObject*>&)")
EU4CP_GAME_FN(CRebelFaction_Destructor, "CRebelFaction::~CRebelFaction() (base object)")
EU4CP_GAME_FN(CAIKing_DeletingDestructor, "CAIKing::~CAIKing() [deleting]")
EU4CP_GAME_FN(CTextureHandler_UnloadTexture,
              "void CTextureHandler::UnloadTexture(int slot, std::_Rb_tree_iterator<std::pair<CString const, int>>*)")
EU4CP_GAME_FN(CTradeNodeDatabase_InitializeInstance, "static void CTradeNodeDatabase::InitializeInstance()")
EU4CP_GAME_FN(CTradeNodeDatabase_AccessInstance, "static CTradeNodeDatabase* CTradeNodeDatabase::AccessInstance()")
EU4CP_GAME_FN(CEU4Application_LoadDatabasesAfterReset, "void CEU4Application::LoadDatabasesAfterReset()")
EU4CP_GAME_FN(CEU3GraphicalMap_ReSetupPorts, "void CEU3GraphicalMap::ReSetupPorts()")
EU4CP_GAME_FN(CCountry_AddTemporaryModifier,
              "void CCountry::AddTemporaryModifier(CStaticModifier const*, int, bool, bool, CDisaster const*, bool, bool)")
EU4CP_GAME_FN(UpdateCenterOfTradeGlobalModifier,
              "void UpdateCenterOfTradeGlobalModifier(CCountry&) (only its address range is used)")
EU4CP_GAME_FN(CGraphicalModifier_DeletingDestructor, "CGraphicalModifier::~CGraphicalModifier() [deleting]")
EU4CP_GAME_FN(CInstantTextBox_Destructor, "CInstantTextBox::~CInstantTextBox() [base]")
EU4CP_GAME_FN(CFrontEnd_Idle, "void CFrontEnd::Idle(bool) - the main menu's and the lobby's per-frame update")
EU4CP_GAME_FN(CFixedWindow_GetFixedWindow, "CFixedWindow* CFixedWindow::GetFixedWindow(const CString&, bool) - a child window")
EU4CP_GAME_FN(CFixedWindow_GetButton, "CButton* CFixedWindow::GetButton(const char*) const - a child button")
EU4CP_GAME_FN(CFixedWindow_GetEditBox, "CEditBox* CFixedWindow::GetEditBox(const char*) - a child edit box")
EU4CP_GAME_FN(CButton_PressDown, "void CButton::PressDown() - the button pressed, as by the mouse")
EU4CP_GAME_FN(CButton_Release, "void CButton::Release(bool click, const CPoint<int>&) - released: notifies the click")
EU4CP_GAME_FN(CButton_IsDisabled, "bool CButton::IsDisabled() const")
EU4CP_GAME_FN(CTextBuffer_SetString, "void CTextBuffer::SetString(const CString&) - an edit box's text")
EU4CP_GAME_FN(CEditBox_UpdateEditSprite,
              "void CEditBox::UpdateEditSprite() - draws the edit box's text; the game calls it after every SetString")
EU4CP_GAME_FN(CTextBuffer_MoveToHome, "void CTextBuffer::MoveToHome() - the Home key")
EU4CP_GAME_FN(CTextBuffer_SelectToEnd, "void CTextBuffer::MoveToEnd(bool) - Shift+End: selects from the cursor to the end")
EU4CP_GAME_FN(CClientWentOOSCommand_Execute, "void CClientWentOOSCommand::Execute() const - a player went out of sync")
EU4CP_GAME_FN(CCheckSyncResponseCommand_Execute, "void CCheckSyncResponseCommand::Execute() const - a sync check answered")
EU4CP_GAME_FN(CFrontendMultiplayerView_OnSessionChange,
              "void CFrontendMultiplayerView::OnSessionChange(ESessionInfoType) - the menu told of a session event")
EU4CP_GAME_FN(CSession_Connect, "bool CSession::Connect(double, const char*) - a session starts hosting or connecting")
EU4CP_GAME_FN(CNakamaClientListener_onConnect,
              "void CNakamaClientListener::onConnect() - connected to Paradox's multiplayer service")
EU4CP_GAME_FN(CFixedWindow_GetGuiObject,
              "CGuiObject* CFixedWindow::GetGuiObject(const CString&) const - any child widget by name")
EU4CP_GAME_FN(CMatchmakingGui_OnRefreshServersDone, "void CMatchmakingGui::OnRefreshServersDone() - the server list is complete")
EU4CP_GAME_FN(CMatchmakingGui_OnSelect, "void CMatchmakingGui::OnSelect(const SMatchmakingServer&) - a listed game was selected")
EU4CP_GAME_FN(CMatchmakingGui_Join, "void CMatchmakingGui::Join() - the server list's Join button")
EU4CP_GAME_FN(CFrontendMultiplayerView_JoinDirect3,
              "void CFrontendMultiplayerView::JoinDirect(const SNetAddress&, const CString&, const CString&) - opens the "
              "password dialog for a game")
EU4CP_GAME_FN(CFrontendMultiplayerView_JoinNoPassword,
              "void CFrontendMultiplayerView::JoinNoPassword(const SNetAddress&) - joins a game without a password")
EU4CP_GAME_FN(CFrontendMultiplayerView_ConnectToGame,
              "void CFrontendMultiplayerView::ConnectToGame() - connects to the chosen game")
EU4CP_GAME_FN(CFrontendMultiplayerView_DoJoinDirect, "void CFrontendMultiplayerView::DoJoinDirect() - the join dialog's OK")
EU4CP_GAME_FN(
    CFrontendMultiplayerView_DoJoinDirectTo,
    "void CFrontendMultiplayerView::DoJoinDirect(const SNetAddress&, const char* password) - checks the password and joins")
EU4CP_GAME_FN(COOSHandler_MakeSyncCheck,
              "void COOSHandler::MakeSyncCheck(const CArray<CBasicChecksum>&) - compares the host's checksums of a day with ours")
EU4CP_GAME_FN(COOSHandler_WeWentOOS, "void COOSHandler::WeWentOOS(const char*) - our checksums differ from the host's")
EU4CP_GAME_FN(CMatchmakingGuiServerItem_SetServer,
              "void CMatchmakingGuiServerItem::SetServer(const SMatchmakingServer&) - a server list entry gets its game")
EU4CP_GAME_FN(CMatchmakingGuiServerItem_Select, "void CMatchmakingGuiServerItem::Select() - a click on a server list entry")
EU4CP_GAME_FN(CEU3Dialog_GetAgreeButton, "CButton* CEU3Dialog::GetAgreeButton() const - a dialog's OK or Yes")
EU4CP_GAME_FN(CEU3Dialog_Dtor, "CEU3Dialog::~CEU3Dialog() - the base destructor, also run by the deleting one")
EU4CP_GAME_FN(CFrontEndState_TryContinueGame,
              "CFrontEndState::TryContinueGame(CButtonObserverGlue<CFrontEndState>&) - continues the last save, asking first "
              "when it has to")
EU4CP_GAME_FN(CAchievementsManager_AccessInstance, "CAchievementsManager* CAchievementsManager::AccessInstance()")
EU4CP_GAME_FN(SDL_CreateWindow_REAL, "SDL_Window* SDL_CreateWindow(...) - SDL's implementation, behind its function table")
EU4CP_GAME_FN(SDL_SetHintWithPriority_REAL, "SDL_bool SDL_SetHintWithPriority(const char*, const char*, SDL_HintPriority)")
EU4CP_GAME_FN(SDL_GetDesktopDisplayMode_REAL, "int SDL_GetDesktopDisplayMode(int, SDL_DisplayMode*)")
EU4CP_GAME_FN(SDL_GetNumVideoDisplays_REAL, "int SDL_GetNumVideoDisplays()")
EU4CP_GAME_FN(SDL_GetDisplayName_REAL, "const char* SDL_GetDisplayName(int)")
EU4CP_GAME_FN(CEU4Application_SetNewContinueSave, "void CEU4Application::SetNewContinueSave(const CString&)")
EU4CP_GAME_FN(CEU4Application_FindContinueSave, "void CEU4Application::FindContinueSave() - the newest save")
EU4CP_GAME_FN(CBasicSaveInfo_Clear, "void CBasicSaveInfo::Clear()")
EU4CP_GAME_FN(CSaveHeaderInfo_Clear, "void CSaveHeaderInfo::Clear()")
EU4CP_GAME_FN(CalcChecksums,
              "void CalcChecksums<CBasicChecksum>(const CGameState*, CArray<CBasicChecksum>&) - the day's 140 sync checksums")
EU4CP_GAME_FN(CDailyTickCommand_Execute, "void CDailyTickCommand::Execute() const - a day's tick, run by every player")
// menu_no_restart's own exit on Windows (whose build has no in-process exit): the steps of the Linux one
EU4CP_GAME_FN(CInGameIdler_SendSessionOverTelemetryEvent, "void CInGameIdler::SendSessionOverTelemetryEvent(bool, bool)")
EU4CP_GAME_FN(CInGameIdler_HideViews, "void CInGameIdler::HideViews()")
EU4CP_GAME_FN(CAlertManager_Destructor, "CAlertManager::~CAlertManager()")
EU4CP_GAME_FN(EU4MusicStop, "void EU4MusicStop()")
EU4CP_GAME_FN(NBusyCursor_SetBusy, "void NBusyCursor::SetBusy(bool)")
EU4CP_GAME_FN(CreateLoadScreen, "void CreateLoadScreen(CEU3Graphics&, CGui&, bool)")
EU4CP_GAME_FN(ShowLoadscreenWindow, "void ShowLoadscreenWindow()")
EU4CP_GAME_FN(CEU4Application_RenderLoadScreenIfAllowed,
              "void CEU4Application::RenderLoadScreenIfAllowed(const CString&, bool, bool)")
EU4CP_GAME_FN(CCurrentGameState_SetGameStarted, "void CCurrentGameState::SetGameStarted(bool)")
EU4CP_GAME_FN(CGameState_IsRandomNewWorld, "bool CGameState::IsRandomNewWorld() const")
EU4CP_GAME_FN(CGameState_SetRandomNewWorld, "void CGameState::SetRandomNewWorld(bool)")
EU4CP_GAME_FN(CMapRandomize_SetSeed, "void CMapRandomize::SetSeed(int)")
EU4CP_GAME_FN(CMapRandomize_Restore, "bool CMapRandomize::Restore(bool) - puts the map back as before a Random New World")
EU4CP_GAME_FN(CGameState_UpdateUsedProvinces, "void CGameState::UpdateUsedProvinces()")
EU4CP_GAME_FN(CInGameIdler_ResetGamestate,
              "void CInGameIdler::ResetGamestate(bool) - the world reset, the in-game idler kept as the graphics owner")
EU4CP_GAME_FN(CFrontEnd_Ctor, "CFrontEnd::CFrontEnd(CEU3Graphics*, CEU3Gui*, CEU4Application&) - the main menu idler")
EU4CP_GAME_FN(CApplication_SetIdler,
              "void CApplication::SetIdler(std::unique_ptr<CIdler>, bool) - the switch happens after the frame")
EU4CP_GAME_FN(CEU3Minimap_RemoveLines, "void CEU3Minimap::RemoveLines()")
// menu_no_restart on Windows: CStrengthFactorCacheManager::ClearCaches is inlined there (CGameState::DailyUpdateAI)
EU4CP_GAME_FN(Game_MtxLock, "int _Mtx_lock(_Mtx_t), the game's MSVC runtime (0: locked)")
EU4CP_GAME_FN(Game_MtxUnlock, "int _Mtx_unlock(_Mtx_t), the game's MSVC runtime")
EU4CP_GAME_FN(StrengthCache_ClearUnits, "void std::unordered_map<const CUnit*, ...>::clear() - a strength cache's unit map")
EU4CP_GAME_FN(StrengthCache_ClearProvinces,
              "void std::unordered_map<const CProvince*, CFixedPoint>::clear() - its province and rebel faction maps")
EU4CP_GAME_FN(CGameSetup_Back, "void CGameSetup::Back() - leaves the game setup screen (Windows: asks for a restart)")
EU4CP_GAME_FN(CustomCountryManager_Clear, "void CustomCountryManager::Clear() - forgets the lobby's custom nations")
EU4CP_GAME_FN(
    CCurrentGameState_DeletingDestructor,
    "CCurrentGameState scalar deleting destructor (Windows: ResetGame's inlined RecreateInstance deletes the game state with it)")
EU4CP_GAME_FN(CIntegerFlags_Clear, "void CIntegerFlags::Clear() - frees and empties a flag set's flags and dates")
// ui_scale
EU4CP_GAME_FN(
    CApplication_CreateApplicationWindow,
    "CWindowId CApplication::CreateApplicationWindow(const CString&) - a borderless one sets the resolution to the desktop's")
EU4CP_GAME_FN(CGraphicsSettings_InitPostRead, "void CGraphicsSettings::InitPostRead() - limits what settings.txt had")
EU4CP_GAME_FN(
    CTooltipViewController_GetAdjustedTooltipPosition,
    "CVector2<int> CTooltipViewController::GetAdjustedTooltipPosition(const CVector2<int>&) const - from the mouse pointer's")
// sharp_text
EU4CP_GAME_FN(CBitmapFont_InitPostRead, "void CBitmapFont::InitPostRead() - loads the font's .fnt file and picture")
EU4CP_GAME_FN(
    CBitmapFont_RenderToTexture,
    "TextureGFX* CBitmapFont::RenderToTexture(GfxDeferredContextGFX*, TextureGFX*, CVector2<int>&, CVector2<int>&, const "
    "CString&, TextureGFX*, uint, uint, const CVector2<uint>&, FontFormatting, bool, uint, bool, bool) - a button's text")
EU4CP_GAME_FN(
    GfxCreateRenderTargetTexture,
    "TextureGFX* GfxCreateRenderTargetTexture(GfxMasterContextGFX*, uint, uint, EGfxTextureFormat, EGfxDepthStencilFormat, "
    "int, const char*) (Windows: OpenGL's)")
EU4CP_GAME_FN(GfxGetTextureDescription, "void GfxGetTextureDescription(TextureGFX*, STextureDescription*) (Windows: OpenGL's)")
EU4CP_GAME_FN(GfxCreateRenderTargetTextureDX9, "the same for DirectX 9")
EU4CP_GAME_FN(GfxGetTextureDescriptionDX9, "the same for DirectX 9")
EU4CP_GAME_FN(CTextureHandler_RemoveTexture,
              "void CTextureHandler::RemoveTexture(const CString& name, ETextureRetention) - 0: unloaded some frames later")
EU4CP_GAME_FN(CTextSprite_OnLostDevice,
              "void CTextSprite::OnLostDevice() as in its CLostDeviceInterface vtable - drops a button's drawn text")
