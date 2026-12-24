// Byte offsets of game data members, by a platform-neutral id. GCC and MSVC lay classes out differently, so each
// platform supplies its own values (linux/LinuxFields.inc). An offset a platform does not know is -1 and disables
// only the patches that need it.
// EU4CP_GAME_FIELD(id, description)

// CModifier: a list of (type, value) pairs. Dense: the element of type t sits at index t, 0x287 slots.
EU4CP_GAME_FIELD(CModifier_bDense, "bool: dense layout")
EU4CP_GAME_FIELD(CModifier_AddedBegin, "std::vector<const CModifier*> of modifiers added with +=: begin pointer")
EU4CP_GAME_FIELD(CModifier_AddedEnd, "... end pointer")
EU4CP_GAME_FIELD(CModifier_AddedCap, "... end-of-capacity pointer")
EU4CP_GAME_FIELD(CModifier_Elements, "CPdxArray<SModifierElement {int type; int value;}>: the array object (EmplaceBack's this)")
EU4CP_GAME_FIELD(CModifier_ElementsData, "SModifierElement*: element data")
EU4CP_GAME_FIELD(CModifier_ElementsCapacity, "int: element capacity")
EU4CP_GAME_FIELD(CModifier_ElementsSize, "int: element count")

// CCountryCachedData::GetModifiers: the country's modifiers and whether a thread is calculating them.
EU4CP_GAME_FIELD(CCountryCachedData_Modifiers, "CCountryModifiers: the country's modifiers (GetModifiers returns its address)")
EU4CP_GAME_FIELD(CCountryModifiers_State, "int EState: 1 = being calculated")

// PhysFS 3.0.1 zip archiver (physfs_archiver_zip.c). PHYSFS_Io is PhysFS's public struct; ZIPfileinfo/ZIPentry are
// its private ones. The miniz z_stream inside ZIPfileinfo has unsigned long fields: offsets differ by platform.
EU4CP_GAME_FIELD(PhysfsIo_Opaque, "void* PHYSFS_Io::opaque (a ZIPfileinfo* for zip files)")
EU4CP_GAME_FIELD(PhysfsIo_Read, "PHYSFS_Io::read")
EU4CP_GAME_FIELD(PhysfsIo_Seek, "PHYSFS_Io::seek")
EU4CP_GAME_FIELD(PhysfsIo_Tell, "PHYSFS_Io::tell")
EU4CP_GAME_FIELD(PhysfsIo_Destroy, "PHYSFS_Io::destroy")
EU4CP_GAME_FIELD(ZipFileInfo_Entry, "ZIPentry* ZIPfileinfo::entry")
EU4CP_GAME_FIELD(ZipFileInfo_ArchiveIo, "PHYSFS_Io* ZIPfileinfo::io (the archive, own duplicate)")
EU4CP_GAME_FIELD(ZipFileInfo_CompressedPos, "u32 ZIPfileinfo::compressed_position")
EU4CP_GAME_FIELD(ZipFileInfo_UncompressedPos, "u32 ZIPfileinfo::uncompressed_position")
EU4CP_GAME_FIELD(ZipFileInfo_AvailIn, "u32 ZIPfileinfo::stream.avail_in")
EU4CP_GAME_FIELD(ZipFileInfo_TotalOut, "ZIPfileinfo::stream.total_out (read as u32)")
EU4CP_GAME_FIELD(ZipEntry_Offset, "u64 ZIPentry::offset (data start in the archive)")
EU4CP_GAME_FIELD(ZipEntry_GeneralBits, "u16 ZIPentry::general_bits (bit 0: traditional encryption)")
EU4CP_GAME_FIELD(ZipEntry_CompressionMethod, "u16 ZIPentry::compression_method (8 = deflate)")
EU4CP_GAME_FIELD(ZipEntry_CompressedSize, "u64 ZIPentry::compressed_size")
EU4CP_GAME_FIELD(ZipEntry_UncompressedSize, "u64 ZIPentry::uncompressed_size")

// SMusicDesc: name (char array) at +0, file path at PathAt; AudioMusicCreate copies Size bytes of it into the
// entity; AudioMusicOpen writes only [ResultBegin, ResultEnd) (total PCM, length ms, channels, rate).
EU4CP_GAME_FIELD(SMusicDesc_Path, "char SMusicDesc::path[]")
EU4CP_GAME_FIELD(SMusicDesc_Size, "sizeof(SMusicDesc) as AudioMusicCreate copies it")
EU4CP_GAME_FIELD(SMusicDesc_ResultBegin, "first byte AudioMusicOpen writes")
EU4CP_GAME_FIELD(SMusicDesc_ResultEnd, "one past the last byte AudioMusicOpen writes")
EU4CP_GAME_FIELD(AudioMusicFile_Size, "sizeof the file AudioMusicOpen returns (where AudioMusicClose is inlined)")

// Triggers. CTrigger: children array, their count, token. STriggerNode: token, then an unordered_set of
// unique_ptr<STriggerNode> children. CTriggerOptimizer: _Profile, an unordered_map<STriggerNode, uint64>.
// The list head fields: libstdc++ a singly linked list from the head pointer, null-ended; MSVC a circular list
// through the sentinel node the field points to.
EU4CP_GAME_FIELD(CTrigger_Children, "CTrigger** CTrigger::children")
EU4CP_GAME_FIELD(CTrigger_ChildCount, "int CTrigger::child count")
EU4CP_GAME_FIELD(CTrigger_Token, "int CTrigger::_nToken (STriggerNode's token)")
EU4CP_GAME_FIELD(STriggerNode_Token, "int STriggerNode::_Token")
EU4CP_GAME_FIELD(STriggerNode_ChildSet, "STriggerNode::_Children (the unordered_set)")
EU4CP_GAME_FIELD(STriggerNode_ChildListHead, "STriggerNode: first node of the children set's list")
EU4CP_GAME_FIELD(STriggerNode_Size, "sizeof(STriggerNode)")
EU4CP_GAME_FIELD(TriggerSetNode_Child, "children set node: the STriggerNode*")
EU4CP_GAME_FIELD(TriggerOptimizer_Profile, "CTriggerOptimizer::_Profile (the unordered_map)")
EU4CP_GAME_FIELD(TriggerOptimizer_ProfileListHead, "CTriggerOptimizer: first node of _Profile's list")
EU4CP_GAME_FIELD(TriggerOptimizer_ProfileCount, "CTriggerOptimizer: _Profile's element count")
EU4CP_GAME_FIELD(TriggerOptimizer_Size, "sizeof(CTriggerOptimizer) (self-test)")
EU4CP_GAME_FIELD(TriggerProfileNode_Key, "_Profile node: the STriggerNode key")
EU4CP_GAME_FIELD(TriggerProfileNode_Rank, "_Profile node: the uint64 rank")

// Saves (save_compress): CFile virtual function slots (byte offsets in the vtable), CZipArchive, the save task's code.
EU4CP_GAME_FIELD(CFile_vRead, "vtable slot: int CFile::Read(void*, int) - all or nothing")
EU4CP_GAME_FIELD(CFile_vWriteData, "vtable slot: CFile::WriteData(const void*, ulong)")
EU4CP_GAME_FIELD(CFile_vSeekStart, "vtable slot: bool CFile::SeekStart(int)")
EU4CP_GAME_FIELD(CFile_vGetSize, "vtable slot: size CFile::GetSize() const")
EU4CP_GAME_FIELD(CZipArchive_File, "CFile* CZipArchive::_pFile (the archive's output)")
EU4CP_GAME_FIELD(CGameStateSaveTask_RunSize, "bytes of code of CGameStateSaveTask::operator()")

// Numbers in saves (save_numbers).
EU4CP_GAME_FIELD(CToken_Text, "char CToken::text[] (NUL-terminated)")
EU4CP_GAME_FIELD(CToken_TextSize, "bytes of CToken::text")
EU4CP_GAME_FIELD(CToken_Flag, "bool after CToken::text (set 0 by the number constructors)")
EU4CP_GAME_FIELD(CToken_Size, "sizeof(CToken)")
EU4CP_GAME_FIELD(CWriter_File, "CFile* CWriter::file")
EU4CP_GAME_FIELD(CWriter_Binary, "bool CWriter: the file is binary (its EFileType is 0)")
EU4CP_GAME_FIELD(CWriter_Size, "sizeof(CWriter) (self-test)")
EU4CP_GAME_FIELD(CFile_vWriteString, "vtable slot: CFile::WriteString(const char*) (self-test)")
EU4CP_GAME_FIELD(CFile_Type, "EFileType CFile::type (0 = binary) (self-test)")

// Session tracking (core).
EU4CP_GAME_FIELD(CSession_Version, "CVersion CSession: the version compared when a player joins (CSession::GetVersion)")
EU4CP_GAME_FIELD(CSession_BadVersion, "CVersion CSession: the host's version when it is another one (CSession::SetBadVersion)")
EU4CP_GAME_FIELD(CVersion_Name, "CString CVersion: the game's name and version, compared too")
EU4CP_GAME_FIELD(CVersion_DataChecksum, "CString CVersion: the game files' checksum, compared too")
EU4CP_GAME_FIELD(CVersion_ExeChecksum, "CString CVersion: exe checksum, one of the three strings CVersion::operator== compares")
EU4CP_GAME_FIELD(CInGameIdler_Multiplayer, "bool CInGameIdler: a multiplayer game (CInGameIdler::IsMultiplayer)")

// diplomacy_change_monthly
EU4CP_GAME_FIELD(CGameState_Date, "CEU3Date CGameState: the current date (CGameState::HandleDailyTick)")
EU4CP_GAME_FIELD(CGameState_Loader, "CSaveGameLoader* CCurrentGameState: set only while a save loads (CCurrentGameState::Load)")

// monthly_skip_dead_tags
EU4CP_GAME_FIELD(CCountry_NumOwnedProvinces, "int CCountry: number of owned provinces (CCountry::AddOwnedProvince)")
EU4CP_GAME_FIELD(CCountry_TagType, "char CCountry: the tag's type byte; 7 is treated specially by the game")
EU4CP_GAME_FIELD(CGameState_MonthlyUpdate_CountryReturn,
                 "code offset in CGameState::MonthlyUpdate just after its call of CCountry::MonthlyUpdateSerial")

// autotest
EU4CP_GAME_FIELD(CGameSpeed_AwaitPause, "bool CGameSpeed: set by AwaitPause (TogglePauseNoGUI's first step)")
EU4CP_GAME_FIELD(CApplication_QuitNextUpdate, "bool CApplication: DoQuitNextUpdate sets it; the game quits cleanly next frame")
EU4CP_GAME_FIELD(CInGameIdler_GameSpeed, "CGameSpeed* CInGameIdler (CInGameIdler::TogglePauseNoGUI)")

// estates_monthly_validity
EU4CP_GAME_FIELD(CCountry_Tag, "CCountryTag CCountry (8 bytes; tag index in bits 32..47, type byte at +6)")
EU4CP_GAME_FIELD(CCountry_DailyUpdateSerial_EstatesReturn,
                 "code offset in CCountry::DailyUpdateSerial just after its call of CCountry::UpdateEstates")

// autotest scenario (test only)
EU4CP_GAME_FIELD(CCountryDataBase_Countries, "CCountry** CCountryDataBase: countries by tag index")
EU4CP_GAME_FIELD(CDiplomaticAction_Response,
                 "int CDiplomaticAction: the answer (2 accepted; CSupportIndependenceAction::ExecuteDerived)")
// Where CCountryDataBase::GetTag is inlined (autotest scenario only): its hash table, 64 buckets of 0x18 bytes
// ({CCountryTag* tags, int, int count}) by the sum of the tag's 3 letters upper-cased.
EU4CP_GAME_FIELD(CCountryDataBase_TagBuckets, "CCountryDataBase: GetTag's 64 buckets")
EU4CP_GAME_FIELD(
    CCountry_IndependenceSupporters,
    "list CCountry: countries supporting its independence (node: tag index at +4, next at +0x10; built by RefreshKnowledge)")

// fix_support_independence_crash
EU4CP_GAME_FIELD(CCountry_CachedData, "CCountryCachedData CCountry (CCountry::DailyUpdateSerial: CalcThreat)")
EU4CP_GAME_FIELD(CCountry_CasusBellis, "CCountryCasusBellis* CCountry (what UpdateCasusBellis forwards to)")
EU4CP_GAME_FIELD(
    CDependency_OnDisable_SubjectRefreshReturn,
    "code offset in CDependency::OnDisable(bool, bool) just after RefreshKnowledge of the subject inside the supporters loop")

// tradition_refresh
EU4CP_GAME_FIELD(CCountry_NeedsRefresh,
                 "bool CCountry: needs a full refresh in its next DailyUpdateSerial (CCountry::SetNeedsRefresh)")
EU4CP_GAME_FIELD(CCountry_NeedsRefreshFileline, "const char* CCountry: where the refresh was asked (CCountry::SetNeedsRefresh)")
EU4CP_GAME_FIELD(
    CCountry_MonthlyUpdate_ArmyTraditionReturn,
    "code offset in CCountry::MonthlyUpdateSerial just after its SetArmyTradition (decay) call (Windows: AddArmyTradition)")
EU4CP_GAME_FIELD(
    CCountry_MonthlyUpdate_NavyTraditionReturn,
    "code offset in CCountry::MonthlyUpdateSerial just after its SetNavyTradition (decay) call (Windows: AddNavyTradition)")
EU4CP_GAME_FIELD(CCountry_MonthlyUpdate_CalculateModifierReturn,
                 "code offset in CCountry::MonthlyUpdateSerial just after the CalculateModifier call that follows the decay")
EU4CP_GAME_FIELD(CSettingsScreen_Idler, "CSettingsScreen: its CEU3Idler* (constructor argument)")
EU4CP_GAME_FIELD(CSettingsScreen_Window, "CSettingsScreen: its TWindow*")
EU4CP_GAME_FIELD(TWindow_vGetWindow, "TWindow vtable offset: a child window (const CString&, bool), as SetupVideoPane calls it")
EU4CP_GAME_FIELD(TWindow_vGetListbox, "TWindow vtable offset: a listbox (const CString&), as SetupVideoPane calls it")
EU4CP_GAME_FIELD(CListbox_vAddItem, "listbox vtable offset: adds an item (item, true), as SetupVideoPane calls it")
EU4CP_GAME_FIELD(CSettingsItem_Size, "sizeof(CSettingsItem) (operator new in SetupVideoPane)")
EU4CP_GAME_FIELD(CSettingsItem_Window, "CSettingsItem: the TWindow* with its label and value")
EU4CP_GAME_FIELD(CSettingsItem_Value, "int CSettingsItem: the value shown, an index; the stored one follows")
EU4CP_GAME_FIELD(CSettingsItem_Type, "int CSettingsItem: which setting it is; 0 to 15 in the game")
EU4CP_GAME_FIELD(CSettingsItem_TooltipHandler, "CSettingsItem: from the item to the object GetToolTip is called with")
EU4CP_GAME_FIELD(CGui_TypeMap, "CGui: the gui-type map (CGuiTypeMap_vFind finds a type by name)")
EU4CP_GAME_FIELD(CGuiTypeMap_vFind,
                 "gui-type map vtable offset: the type of a name (Linux: const char*; Windows: const CString&)")
EU4CP_GAME_FIELD(CButtonObservable_vAttach, "TButton observer list vtable offset: attaches a CButtonObserver*")
EU4CP_GAME_FIELD(CCheckBox_State, "int CCheckBox: 1 = checked (CCheckBox::IsDown, SetDownWithoutNotify)")
EU4CP_GAME_FIELD(CGui_Graphics, "CGui: its CGraphics*")
EU4CP_GAME_FIELD(CGraphics_InstantiateArg, "CGraphics: the value CGui::CreateButtonStandard passes last to Instantiate")
EU4CP_GAME_FIELD(CGuiType_vInstantiate, "CGuiType vtable offset: Instantiate (as CGui::CreateButtonStandard calls it)")
EU4CP_GAME_FIELD(TButton_Observable, "TButton: its observer list (CButtonObservable_vAttach attaches a CButtonObserver*)")
EU4CP_GAME_FIELD(CEU3Dialog_Window, "CEU3Dialog: its CFixedWindow*")
EU4CP_GAME_FIELD(CEU3Dialog_Size, "sizeof(CEU3Dialog) (operator new in CInGameIdler::Idle)")
EU4CP_GAME_FIELD(CGuiObject_vGetName, "CGuiObject vtable offset: the object's name (returns const CString*)")
EU4CP_GAME_FIELD(TWindow_vTryGetInstantTextBox, "TWindow vtable offset: TryGetInstantTextBox(const char*, CInstantTextBox**)")
EU4CP_GAME_FIELD(CButtonStandard_Position, "CVector2<int> CButtonStandard: where it was put in its window (GetPosition)")
EU4CP_GAME_FIELD(CButtonStandard_vMoveTo, "CButtonStandard vtable offset: MoveTo(CVector2<int>)")
EU4CP_GAME_FIELD(CGuiObject_TooltipHandler, "CGuiObject: its CTooltipHandler* (SetTooltipHandler / GetTooltipHandler)")
EU4CP_GAME_FIELD(CGameState_GraphicsOwner, "CEU3Idler* CGameState: its graphics owner (CGameState::SetGraphicsOwner)")
EU4CP_GAME_FIELD(CInGameIdler_Idle_UpdateTIReturn,
                 "CInGameIdler::Idle: return address of the in-process exit's UpdateTI call (offset from Idle)")
EU4CP_GAME_FIELD(CEU4Application_Session, "CSession* CEU4Application: the session (CEU4Application::Update)")
EU4CP_GAME_FIELD(CSession_Server,
                 "CServer* CSession: what commands are posted to and collected from (CSession::Post, ProcessCommands)")
EU4CP_GAME_FIELD(CSession_Pending,
                 "std::vector<CCommand*> CSession: commands collected and not yet run (CSession::ProcessCommands)")
EU4CP_GAME_FIELD(CServer_vUpdate, "CServer vtable offset: Update(bool) - receives (CSession::Update)")
EU4CP_GAME_FIELD(CServer_vCollect, "CServer vtable offset: Collect() - CList<CCommand*>* of received commands")
EU4CP_GAME_FIELD(CServer_vAsyncCommands, "CServer vtable offset: AccessAsynchronousCommands() - CList<CCommand*>*")
EU4CP_GAME_FIELD(CGameState_MultiplayerLock,
                 "int CGameState: 1 = \"restart the game to play multiplayer\" (CFrontEnd::OpenSinglePlayer sets it; "
                 "CEU4Application::ResetGame keeps it)")
EU4CP_GAME_FIELD(CCountryModifiers_SubjectModifiers,
                 "std::vector<CStaticModifier*> CCountryModifiers: one modifier per subject (begin, end, capacity)")
EU4CP_GAME_FIELD(CGameState_GameSpeed, "int CGameState: game speed - 1 (0..4), the index into gGameSpeedRenderInterval")
EU4CP_GAME_FIELD(CUnit_GetTotalNumOfCannons_AllModifiersReturn,
                 "code offset in CUnit::GetTotalNumOfCannons just after its call of CSubUnit::GetAllModifiers")
EU4CP_GAME_FIELD(CSubUnit_GetAllModifiers_CountryMergeReturn,
                 "code offset in CSubUnit::GetAllModifiers just after the += of the country's cached modifiers")
EU4CP_GAME_FIELD(CUnit_GetTotalNumOfCannons_CountryMergeReturn,
                 "code offset in CUnit::GetTotalNumOfCannons just after the += of the country's cached modifiers, "
                 "where GetAllModifiers is inlined into it (Windows)")
EU4CP_GAME_FIELD(ModifierDefinition_Size, "bytes per entry of CModifier::_Definitions")
EU4CP_GAME_FIELD(ModifierDefinition_Transformer,
                 "offset in a CModifier::_Definitions entry of its CModifierDLCTransformer (a pointer; null = plain value)")
EU4CP_GAME_FIELD(
    UpdateMultiplayerButton_AvailabilityReturn,
    "code offset in CFrontEndState::UpdateMultiplayerButton just after its call of CFrontEndView::GetMultiplayerAvailability")
EU4CP_GAME_FIELD(CCountry_IdeaGroupTable,
                 "bool* CCountry: the idea group table (operator new[] in BuildIdeaGroupCache), never freed by the game")
EU4CP_GAME_FIELD(CBattleResultChange_Battle,
                 "CBattleResult* CBattleResultChange (a war history entry): the battle it read (ReadMember)")
EU4CP_GAME_FIELD(CMonarchChange_Character,
                 "CMonarch* of a CMonarchChange, CHeirChange or CQueenChange history entry (the character it read)")
EU4CP_GAME_FIELD(CCountry_Estates, "std::vector<CEstate> CCountry (CCountry::AccessEstates)")
EU4CP_GAME_FIELD(CEstate_Size, "sizeof(CEstate)")
EU4CP_GAME_FIELD(CEstate_TemporaryValues1,
                 "std::vector<CEstateValue*> CEstate: one of the two lists of running influence and loyalty changes")
EU4CP_GAME_FIELD(CEstate_TemporaryValues2,
                 "std::vector<CEstateValue*> CEstate: the other list of running influence and loyalty changes")
EU4CP_GAME_FIELD(CLeader_Unit, "CUnit* CLeader (CLeader::GetUnit)")
EU4CP_GAME_FIELD(CLeader_TagValid, "byte CLeader: valid flag of its country tag (~CLeader removes it from that country if set)")
EU4CP_GAME_FIELD(CRebelFaction_Units, "CList<CID> CRebelFaction: its units (the destructor deletes them)")
EU4CP_GAME_FIELD(CRebelFaction_Leaders, "CList<CLeader*> CRebelFaction: its leaders (the destructor deletes them)")
EU4CP_GAME_FIELD(CRebelFaction_RevoltProvinces, "CList<int> CRebelFaction: provinces whose revolt the destructor recalculates")
EU4CP_GAME_FIELD(CRebelFaction_Occupied, "CArray<int> CRebelFaction: occupied provinces (the destructor gives them back)")
EU4CP_GAME_FIELD(CRebelFaction_InDelete, "bool CRebelFaction: being deleted (the destructor then does not leave its countries)")
EU4CP_GAME_FIELD(CReferenceObject_IdType, "uint32 CReferenceObject: its ID's type (0xFFFE once CReferenceObject::Destroy ran)")
EU4CP_GAME_FIELD(CReferenceObject_Registered, "bool CReferenceObject: CReferenceObject::Destroy erases the ID if set")
EU4CP_GAME_FIELD(CAIKing_ArmyAgents, "CList<CAIArmy*> CAIKing: its army agents")
EU4CP_GAME_FIELD(CAIKing_KillList, "CList<CAIAgent*> CAIKing: cancelled agents (CAIKing::KillMe)")
EU4CP_GAME_FIELD(CAIAgent_Owner, "CAIAgent* CAIAgent: its owner")
EU4CP_GAME_FIELD(CAIAgent_Children, "CList<CAIAgent*> CAIAgent: its child agents")
EU4CP_GAME_FIELD(CTextureHandler_MaskData,
                 "std::vector<bool>* CTextureHandler: per-slot transparency masks (CPdxArray data; 40 bytes each)")
EU4CP_GAME_FIELD(CTextureHandler_MaskCount, "int CTextureHandler: number of transparency masks (CPdxArray size)")
EU4CP_GAME_FIELD(UpdateCenterOfTradeGlobalModifier_Size,
                 "size in bytes of UpdateCenterOfTradeGlobalModifier (its calls come from inside it)")
EU4CP_GAME_FIELD(CInstantTextBox_PanGesture, "CPanGestureRecognizer* the text box makes (CInstantTextBox ctor)")
EU4CP_GAME_FIELD(CInstantTextBox_GestureObserver, "the text box's CGestureObserver base (registered on its gesture)")
EU4CP_GAME_FIELD(CGuiObject_Gestures,
                 "std::vector<SGestureRecognizerProxy> of the gestures a widget owns (~CGuiObject deletes them)")
EU4CP_GAME_FIELD(CGestureRecognizer_Fingers, "std::vector of the fingers a gesture tracks")
EU4CP_GAME_FIELD(CGestureRecognizer_Observers, "std::vector<CGestureObserver*> of a gesture's observers")
EU4CP_GAME_FIELD(CGui_Objects, "std::vector<CGuiObject*> of CGui's top-level objects (CGui::FindObject)")
EU4CP_GAME_FIELD(CGuiObject_ToBeKilled, "bool CGuiObject: being deleted (CGui::FindObject skips it)")
EU4CP_GAME_FIELD(CGuiObject_vIsWindow, "CGuiObject vtable offset: bool IsWindow() const (Windows: finds a window from its part)")
EU4CP_GAME_FIELD(CFixedWindow_AttachedObjects, "CArray<CGuiObject*> CFixedWindow: what AttachObject added")
EU4CP_GAME_FIELD(TWindow_GuiObject, "TWindow: its CGuiObject base (Windows; Linux finds it by the offset to the top)")
EU4CP_GAME_FIELD(CEditBox_TextBuffer, "CTextBuffer inside a CEditBox (CFrontendMultiplayerView::Host reads its text)")
EU4CP_GAME_FIELD(CEditBox_HasFocus, "bool of a CEditBox: the keyboard goes to it (CEditBox::GiveFocus sets it)")
EU4CP_GAME_FIELD(CTextBuffer_Text, "CString CTextBuffer: its text (CTextBuffer::SetString clears it first)")
EU4CP_GAME_FIELD(CTextBuffer_SelectionMode, "bool of a CTextBuffer: text is selected; typing and pasting end it")
EU4CP_GAME_FIELD(CAchievementsManager_Completed, "std::vector<short> of the achievements this campaign unlocked")
EU4CP_GAME_FIELD(CAchievementsManager_LastLoaded, "std::vector<short> of the achievements the last loaded save carried")
EU4CP_GAME_FIELD(CCurrentGameState_CloudSave, "bool: the session saves to the cloud (an ironman start or a cloud load sets it)")
EU4CP_GAME_FIELD(CAchievementsManager_ExpectedTag, "8 bytes: the tag the Continue save's player has (\"---\" at start-up)")
EU4CP_GAME_FIELD(CEU4Application_ContinueInfo, "the Continue save's info: a CBasicSaveInfo, its CSaveHeaderInfo at +0x88")
EU4CP_GAME_FIELD(CCountry_Prestige, "CFixedPoint CCountry: prestige, -100..100 (CCountry::AddPrestige)")
// menu_no_restart's own exit on Windows (the Linux build has the game's in-process exit)
EU4CP_GAME_FIELD(CInGameIdler_Idle_RestartReturn,
                 "code offset in CInGameIdler::Idle just after its Exit to Menu's CApplication::Restart call")
EU4CP_GAME_FIELD(CInGameIdler_AlertManager, "CAlertManager* CInGameIdler (deleted by the exit)")
EU4CP_GAME_FIELD(CInGameIdler_WarOverview, "CWarOverview* CInGameIdler (deleted through its vtable by the exit)")
EU4CP_GAME_FIELD(CInGameIdler_MinimapPanel, "CMinimapPanel* CInGameIdler")
EU4CP_GAME_FIELD(CInGameIdler_WarList, "CWarOverviewList* CInGameIdler (cleared by the exit)")
EU4CP_GAME_FIELD(CInGameIdler_Graphics, "CEU3Graphics* CInGameIdler (the new main menu's)")
EU4CP_GAME_FIELD(CInGameIdler_Tutorial, "CTutorial* CInGameIdler: set, the main menu opens in its tutorial state")
EU4CP_GAME_FIELD(CEU3Idler_Gui, "CEU3Gui* CEU3Idler")
EU4CP_GAME_FIELD(CEU3Idler_App, "CEU4Application* CEU3Idler")
EU4CP_GAME_FIELD(CApplication_Idler, "std::unique_ptr<CIdler> CApplication: the idler running now")
EU4CP_GAME_FIELD(CMinimapPanel_Minimap, "CEU3Minimap* CMinimapPanel (CMinimapPanel::OnQuit removes its lines)")
EU4CP_GAME_FIELD(CEU4Application_Map, "CEU3GraphicalMap* CEU4Application")
EU4CP_GAME_FIELD(CEU4Application_Graphics, "CEU3Graphics* CEU4Application (CreateLoadScreenIfAllowed)")
EU4CP_GAME_FIELD(CEU4Application_Gui, "CEU3Gui* CEU4Application (CreateLoadScreenIfAllowed)")
EU4CP_GAME_FIELD(CEU3GraphicalMap_ProvinceGraphics,
                 "CProvinceGraphics* CEU3GraphicalMap: its array's data (the count 12 bytes on)")
EU4CP_GAME_FIELD(CProvinceGraphics_Size, "sizeof(CProvinceGraphics)")
EU4CP_GAME_FIELD(CProvinceGraphics_MapIcons,
                 "CMapIconInterface*[59] CProvinceGraphics (CEU3GraphicalMap::PurgeMapIconWindows zeroes them)")
EU4CP_GAME_FIELD(CGameState_MapRandomize, "CMapRandomize* CGameState (Random New World)")
EU4CP_GAME_FIELD(CGameState_RandomWorldSeed, "int CGameState: the Random New World seed (SetRandomNewWorldSeed copies it here)")
EU4CP_GAME_FIELD(CMapRandomize_Seed, "int CMapRandomize: its seed")
EU4CP_GAME_FIELD(CFrontEnd_ViewState, "CFrontEndView::EViewState CFrontEnd (CFrontEnd::SetState)")
EU4CP_GAME_FIELD(CFrontEnd_Size, "sizeof(CFrontEnd)")
EU4CP_GAME_FIELD(CAlertManager_Size, "sizeof(CAlertManager)")
EU4CP_GAME_FIELD(CGui_vOnKillAll, "CGui vtable offset: OnKillAll() (the end of CGui::KillAll)")
EU4CP_GAME_FIELD(CGuiObject_vKillObject, "CGuiObject vtable offset: KillObject() (CGui::KillAll calls it on each object)")
EU4CP_GAME_FIELD(CSession_IsDummy, "bool CSession: single player's session, not a multiplayer one")
EU4CP_GAME_FIELD(CApplication_QuitFlags, "bool[2] CApplication: quit, then restart (CApplication::Restart sets both)")
EU4CP_GAME_FIELD(CEU4Application_ResetGame_GameStateDeleteReturn,
                 "code offset in CEU4Application::ResetGame after its deletion of the old game state (Windows)")
EU4CP_GAME_FIELD(CMonarch_Religion, "const CReligion* CMonarch::_pReligion")
EU4CP_GAME_FIELD(CMonarch_Culture, "const CCulture* CMonarch::_pCulture")
EU4CP_GAME_FIELD(CMonarch_Dynasty, "const CDynasty* CMonarch::_pDynasty")
EU4CP_GAME_FIELD(CMonarch_RulerFlags, "CIntegerFlags CMonarch::_RulerFlags (its flags at +0x10, a CArray<short>)")
// sharp_text
EU4CP_GAME_FIELD(CGraphicsSettings_Resolution, "CPoint<int> CGraphicsSettings::_Resolution")
EU4CP_GAME_FIELD(CGraphicsSettings_GuiScale, "CFixedPoint CGraphicsSettings::_vGuiScale")
EU4CP_GAME_FIELD(CBitmapFont_Graphics, "CGraphics& CBitmapFont::_Graphics")
EU4CP_GAME_FIELD(CBitmapFont_AssetPath, "CString CBitmapFont::_AssetPath (gfx/fonts/<name>, no extension)")
EU4CP_GAME_FIELD(CBitmapFont_ScaledAssetPath, "CString CBitmapFont::_ScaledAssetPath: used from GUI scale 1.1 if not empty")
EU4CP_GAME_FIELD(CBitmapFont_CharacterScale,
                 "float CBitmapFont::_CharacterSet._vScale: a factor on every size in the .fnt file but `base`")
EU4CP_GAME_FIELD(CGraphics_GuiScale, "float CGraphics::_vGuiScale")
EU4CP_GAME_FIELD(CBitmapFont_CharacterSet, "CBitmapCharacterSet CBitmapFont::_CharacterSet (256 CBitmapCharacter*, the kernings)")
EU4CP_GAME_FIELD(CBitmapFont_LostDevice, "CBitmapFont's CLostDeviceInterface base")
EU4CP_GAME_FIELD(CGraphics_TextureHandler, "CTextureHandler* CGraphics::_pTextureHandler")
EU4CP_GAME_FIELD(CGraphics_LostDeviceInterfaces, "CArray<CLostDeviceInterface*> CGraphics::_LostDeviceInterfaces (begin, end)")
EU4CP_GAME_FIELD(CLostDeviceInterface_vOnLostDevice, "vtable offset of CLostDeviceInterface::OnLostDevice; OnResetDevice is next")
