// Linux (GCC) values for GameFields.inc. Source: the disassembly named on each line (EU4 1.37.5 Linux).
// EU4CP_LINUX_FIELD(id, offset); EU4CP_LINUX_FIELD_NONE(id): a field this build does not need (not reported at start).

// CModifier::CModifier(), CModifier::operator+=, CModifier::AddValue, CPdxArray<SModifierElement>::EmplaceBack
EU4CP_LINUX_FIELD(CModifier_bDense, 0x0c)
EU4CP_LINUX_FIELD(CModifier_AddedBegin, 0x30)
EU4CP_LINUX_FIELD(CModifier_AddedEnd, 0x38)
EU4CP_LINUX_FIELD(CModifier_AddedCap, 0x40)
EU4CP_LINUX_FIELD(CModifier_Elements, 0x48)
EU4CP_LINUX_FIELD(CModifier_ElementsData, 0x50)
EU4CP_LINUX_FIELD(CModifier_ElementsCapacity, 0x58)
EU4CP_LINUX_FIELD(CModifier_ElementsSize, 0x5c)

// CCountryCachedData::GetModifiers() const: this+8 is returned; (int)*(this+8) == 1 means CALCULATING
EU4CP_LINUX_FIELD(CCountryCachedData_Modifiers, 0x08)
EU4CP_LINUX_FIELD(CCountryModifiers_State, 0x00)

// PhysFS 3.0.1 + miniz, from ZIP_read / ZIP_seek: io->opaque +8, io->seek +0x20 (call *0x20); finfo->entry +0,
// ->io +8, positions +0x10/+0x14, stream at +0x38: avail_in +0x40, next_out +0x50, avail_out +0x58, total_out +0x60
// (mz_ulong is 8 bytes on Linux); entry: offset +0x38, general_bits +0x44, compression_method +0x46,
// compressed_size +0x50, uncompressed_size +0x58.
EU4CP_LINUX_FIELD(PhysfsIo_Opaque, 0x08)
EU4CP_LINUX_FIELD(PhysfsIo_Read, 0x10)
EU4CP_LINUX_FIELD(PhysfsIo_Seek, 0x20)
EU4CP_LINUX_FIELD(PhysfsIo_Tell, 0x28)
EU4CP_LINUX_FIELD(PhysfsIo_Destroy, 0x48)
EU4CP_LINUX_FIELD(ZipFileInfo_Entry, 0x00)
EU4CP_LINUX_FIELD(ZipFileInfo_ArchiveIo, 0x08)
EU4CP_LINUX_FIELD(ZipFileInfo_CompressedPos, 0x10)
EU4CP_LINUX_FIELD(ZipFileInfo_UncompressedPos, 0x14)
EU4CP_LINUX_FIELD(ZipFileInfo_AvailIn, 0x40)
EU4CP_LINUX_FIELD(ZipFileInfo_TotalOut, 0x60)
EU4CP_LINUX_FIELD(ZipEntry_Offset, 0x38)
EU4CP_LINUX_FIELD(ZipEntry_GeneralBits, 0x44)
EU4CP_LINUX_FIELD(ZipEntry_CompressionMethod, 0x46)
EU4CP_LINUX_FIELD(ZipEntry_CompressedSize, 0x50)
EU4CP_LINUX_FIELD(ZipEntry_UncompressedSize, 0x58)

// AudioMusicCreate: memcpy(entity+0x10, desc, 0xe8); AudioMusicOpen: CVirtualFile(desc+0x40), writes +0xc8 (pcm
// total, 8), +0xd0 (ms, 8), +0xd8 (channels, 4), +0xe0 (rate, 8).
EU4CP_LINUX_FIELD(SMusicDesc_Path, 0x40)
EU4CP_LINUX_FIELD(SMusicDesc_Size, 0xe8)
EU4CP_LINUX_FIELD(SMusicDesc_ResultBegin, 0xc8)
EU4CP_LINUX_FIELD(SMusicDesc_ResultEnd, 0xe8)

// STriggerNode(const CTrigger*): token from +0x4c, children from +0x08 / count +0x14; set at node+8 (buckets +8,
// count +0x10, before_begin +0x18, size +0x20; SumTokens walks from +0x18, child at set-node+8); new(0x40).
// CTriggerOptimizer(): _Profile at +0x40 (before_begin +0x50, size +0x58; GetProfileGuidedRank: find, rank at
// node+0x48); constructor writes up to +0x7c.
EU4CP_LINUX_FIELD(CTrigger_Children, 0x08)
EU4CP_LINUX_FIELD(CTrigger_ChildCount, 0x14)
EU4CP_LINUX_FIELD(CTrigger_Token, 0x4c)
EU4CP_LINUX_FIELD(STriggerNode_Token, 0x00)
EU4CP_LINUX_FIELD(STriggerNode_ChildSet, 0x08)
EU4CP_LINUX_FIELD(STriggerNode_ChildListHead, 0x18)
EU4CP_LINUX_FIELD(STriggerNode_Size, 0x40)
EU4CP_LINUX_FIELD(TriggerSetNode_Child, 0x08)
EU4CP_LINUX_FIELD(TriggerOptimizer_Profile, 0x40)
EU4CP_LINUX_FIELD(TriggerOptimizer_ProfileListHead, 0x50)
EU4CP_LINUX_FIELD(TriggerOptimizer_ProfileCount, 0x58)
EU4CP_LINUX_FIELD(TriggerOptimizer_Size, 0x80)
EU4CP_LINUX_FIELD(TriggerProfileNode_Key, 0x08)
EU4CP_LINUX_FIELD(TriggerProfileNode_Rank, 0x48)
EU4CP_LINUX_FIELD(CFile_vRead, 0x20)
EU4CP_LINUX_FIELD(CFile_vWriteData, 0x58)
EU4CP_LINUX_FIELD(CFile_vSeekStart, 0x68)
EU4CP_LINUX_FIELD(CFile_vGetSize, 0x90)
EU4CP_LINUX_FIELD(CZipArchive_File, 0x00)
EU4CP_LINUX_FIELD(CGameStateSaveTask_RunSize, 0xd59)
EU4CP_LINUX_FIELD(CToken_Text, 0x04)
EU4CP_LINUX_FIELD(CToken_TextSize, 0x200)
EU4CP_LINUX_FIELD(CToken_Flag, 0x204)
EU4CP_LINUX_FIELD(CToken_Size, 0x208)
EU4CP_LINUX_FIELD(CWriter_File, 0x10)
EU4CP_LINUX_FIELD(CWriter_Binary, 0x18)
EU4CP_LINUX_FIELD(CWriter_Size, 0x20)
EU4CP_LINUX_FIELD(CFile_vWriteString, 0x40)
EU4CP_LINUX_FIELD(CFile_Type, 0x10)
EU4CP_LINUX_FIELD(CInGameIdler_Multiplayer, 0x1b19)
EU4CP_LINUX_FIELD(CSession_Version, 0x480)
EU4CP_LINUX_FIELD(CSession_BadVersion, 0x610)
EU4CP_LINUX_FIELD(CVersion_Name, 0xe8)
EU4CP_LINUX_FIELD(CVersion_DataChecksum, 0x110)
EU4CP_LINUX_FIELD(CVersion_ExeChecksum, 0x130)
EU4CP_LINUX_FIELD(CGameState_Date, 0x1da0)
EU4CP_LINUX_FIELD(CGameState_Loader, 0x7470)
EU4CP_LINUX_FIELD(CCountry_NumOwnedProvinces, 0x1334)
EU4CP_LINUX_FIELD(CCountry_TagType, 0x22)
EU4CP_LINUX_FIELD(CGameState_MonthlyUpdate_CountryReturn, 0x7d0)
EU4CP_LINUX_FIELD(CInGameIdler_GameSpeed, 0x408)
// CGameSpeed::AwaitPause: movb $1, 0x18(%rdi). CApplication::DoQuitNextUpdate: movb $1, 0x83(%rdi).
EU4CP_LINUX_FIELD(CGameSpeed_AwaitPause, 0x18)
EU4CP_LINUX_FIELD(CApplication_QuitNextUpdate, 0x83)
EU4CP_LINUX_FIELD(CCountry_Tag, 0x1c)
EU4CP_LINUX_FIELD(CCountry_DailyUpdateSerial_EstatesReturn, 0xdd9)
EU4CP_LINUX_FIELD(CCountry_NeedsRefresh, 0x285a)
EU4CP_LINUX_FIELD(CCountry_CachedData, 0x2898)
EU4CP_LINUX_FIELD(CCountryDataBase_Countries, 0xf8)
EU4CP_LINUX_FIELD(CCountry_IndependenceSupporters, 0x1988)
EU4CP_LINUX_FIELD(CDiplomaticAction_Response, 0x30)
EU4CP_LINUX_FIELD(CDependency_OnDisable_SubjectRefreshReturn, 0x104)
EU4CP_LINUX_FIELD(CCountry_NeedsRefreshFileline, 0x2830)
EU4CP_LINUX_FIELD(CCountry_MonthlyUpdate_ArmyTraditionReturn, 0x2ab1)
EU4CP_LINUX_FIELD(CCountry_MonthlyUpdate_NavyTraditionReturn, 0x2aee)
EU4CP_LINUX_FIELD(CCountry_MonthlyUpdate_CalculateModifierReturn, 0x2bb4)
// CSettingsScreen(CEU3Idler*, ...): idler at +0x748; SetupGamePane: (*(this+0xff8))->vtable[0x1a8]("menu_settings_GAME", 1).
// SetupVideoPane: vtable[0x1a8]("menu_settings_VIDEO", 1)->vtable[0x1e0]("settings_listbox"); new(0x238), CSettingsItem(..),
// listbox->vtable[0x28](item, 1). CSettingsItem::Store: 0x54 = 0x50, switch on 0x58.
EU4CP_LINUX_FIELD(CSettingsScreen_Window, 0xff8)
EU4CP_LINUX_FIELD(TWindow_vGetWindow, 0x1a8)
EU4CP_LINUX_FIELD(TWindow_vGetListbox, 0x1e0)
EU4CP_LINUX_FIELD(CListbox_vAddItem, 0x28)
EU4CP_LINUX_FIELD(CSettingsItem_Size, 0x238)
EU4CP_LINUX_FIELD(CSettingsItem_Window, 0x38)
EU4CP_LINUX_FIELD(CSettingsItem_Value, 0x50)
EU4CP_LINUX_FIELD(CSettingsItem_Type, 0x58)
EU4CP_LINUX_FIELD(CSettingsItem_TooltipHandler, 0)
// CGui::CreateButtonStandard: type = (gui+0xc8)->vtable[0x10](name); type->vtable[0x78](*(gui+0xc0), gui, 0,
// *(*(gui+0xc0)+0x468)). CEU3Dialog::Recreate: window at +8, button->+0xc8 vtable[0x10] attaches an observer;
// new(0x248) in CInGameIdler::Idle.
EU4CP_LINUX_FIELD(CSettingsScreen_Idler, 0x748)
EU4CP_LINUX_FIELD(CGui_TypeMap, 0xc8)
EU4CP_LINUX_FIELD(CGuiTypeMap_vFind, 0x10)
EU4CP_LINUX_FIELD(CButtonObservable_vAttach, 0x10)
EU4CP_LINUX_FIELD(CGui_Graphics, 0xc0)
EU4CP_LINUX_FIELD(CGraphics_InstantiateArg, 0x468)
EU4CP_LINUX_FIELD(CGuiType_vInstantiate, 0x78)
EU4CP_LINUX_FIELD(TButton_Observable, 0xc8)
EU4CP_LINUX_FIELD(CEU3Dialog_Window, 0x08)
EU4CP_LINUX_FIELD(CEU3Dialog_Size, 0x248)
// CEU3Dialog::GetToolTip: object->vtable[0xa8]() gives the name it compares with "popup"
EU4CP_LINUX_FIELD(CGuiObject_vGetName, 0xa8)
// TWindow vtable +0xd0: TryGetInstantTextBox(char const*, CInstantTextBox**); CGuiObject::SetTooltipHandler writes +0x58
EU4CP_LINUX_FIELD(TWindow_vTryGetInstantTextBox, 0xd0)
EU4CP_LINUX_FIELD(CGuiObject_TooltipHandler, 0x58)
// CButtonStandard::GetPosition: mov 0x178(%rdi),%rax; vtable for CButtonStandard + 0x10: +0x288 MoveTo(CVector2<int>)
EU4CP_LINUX_FIELD(CButtonStandard_Position, 0x178)
EU4CP_LINUX_FIELD(CButtonStandard_vMoveTo, 0x288)
// CCheckBox::IsDown: cmpl $0x1,0x100(%rdi); SetDownWithoutNotify / SetUpWithoutNotify write it.
EU4CP_LINUX_FIELD(CCheckBox_State, 0x100)
// CGameState::SetGraphicsOwner: mov %rsi,0x1dd0(%rdi). CInGameIdler::Idle+0x2748: call CEU3Idler::UpdateTI with
// (old game state)->0x1dd0, returning to Idle+0x274d (0x147dd91).
EU4CP_LINUX_FIELD(CGameState_GraphicsOwner, 0x1dd0)
EU4CP_LINUX_FIELD(CInGameIdler_Idle_UpdateTIReturn, 0x274d)
// CEU4Application::Update: CSession::Update(*(this+0x318)). CSession::Update: (this+0x58)->vtable[0x40](false), then
// ProcessCommands: (this+0x58)->vtable[0x50]() and [0x90]() lists (node: command +0, next +0x10; list: head, tail,
// count) appended to the vector at +0x140; a command waits while cmd->vtable[0x60]() (MustSynch) && !cmd+0x42 &&
// !this+0x7be (set by CLoadFileCommand::Execute and CGameSetup::LoadFile).
EU4CP_LINUX_FIELD(CEU4Application_Session, 0x318)
EU4CP_LINUX_FIELD(CSession_Server, 0x58)
EU4CP_LINUX_FIELD(CSession_Pending, 0x140)
EU4CP_LINUX_FIELD(CServer_vUpdate, 0x40)
EU4CP_LINUX_FIELD(CServer_vCollect, 0x50)
EU4CP_LINUX_FIELD(CServer_vAsyncCommands, 0x90)
// CFrontEndView::GetMultiplayerAvailability / CFrontEnd::GetCurrentTooltip (MUST_RESTART_TO_PLAY_MP): gamestate+0x235c
EU4CP_LINUX_FIELD(CGameState_MultiplayerLock, 0x235c)
// CalcModifiersFromSubjects: new(0x170) CStaticModifier pushed into the vector at +0x6110 (end +0x6118, cap +0x6120);
// ~CCountryModifiers frees only its storage.
EU4CP_LINUX_FIELD(CCountryModifiers_SubjectModifiers, 0x6110)
// CGameState::RenderFrameIfNeeded: movslq 0x1dd8(%rbx),%rax; movss gGameSpeedRenderInterval(,%rax,4)
EU4CP_LINUX_FIELD(CGameState_GameSpeed, 0x1dd8)
// CUnit::GetTotalNumOfCannons (0x190dcf4): 0x190dd3b call CSubUnit::GetAllModifiers, returning to 0x190dd40
EU4CP_LINUX_FIELD(CUnit_GetTotalNumOfCannons_AllModifiersReturn, 0x4c)
// CSubUnit::GetAllModifiers (0x170aaa2): GetModifiers() + 8, 0x170aaf3 call CModifier::operator+=, returning to 0x170aaf8
EU4CP_LINUX_FIELD(CSubUnit_GetAllModifiers_CountryMergeReturn, 0x56)
// CModifier::GetValue: lea (%rax,%rax,2),%rax; shl $5 (type * 0x60); _Definitions + that + 0x40 -> the transformer
EU4CP_LINUX_FIELD(ModifierDefinition_Size, 0x60)
EU4CP_LINUX_FIELD(ModifierDefinition_Transformer, 0x40)
EU4CP_LINUX_FIELD(UpdateMultiplayerButton_AvailabilityReturn, 0x28)
EU4CP_LINUX_FIELD(CCountry_IdeaGroupTable, 0x1080)
// CWarHistoryEntry::ReadMember: new CBattleResult (0x138), then the CBattleResultChange (0x40) gets it at +0x38
EU4CP_LINUX_FIELD(CBattleResultChange_Battle, 0x38)
// CCountryHistoryEntry::ReadMember: the new character goes to +0x38 of the CMonarchChange/CHeirChange/CQueenChange
EU4CP_LINUX_FIELD(CMonarchChange_Character, 0x38)
// CCountry::AccessEstates: lea 0x2198(%rdi); CCountry::GetEstate steps 0xc8; CEstate::ReadMember pushes CEstateValue* to
// +0x58/+0x70
EU4CP_LINUX_FIELD(CCountry_Estates, 0x2198)
EU4CP_LINUX_FIELD(CEstate_Size, 0xc8)
EU4CP_LINUX_FIELD(CEstate_TemporaryValues1, 0x58)
EU4CP_LINUX_FIELD(CEstate_TemporaryValues2, 0x70)
// CLeader::GetUnit: mov 0x50(%rdi); ~CLeader: tag at +0x68, used if its top byte (shr $0x38) is set
EU4CP_LINUX_FIELD(CLeader_Unit, 0x50)
EU4CP_LINUX_FIELD(CLeader_TagValid, 0x6f)
// ~CRebelFaction: lists at +0xe0 (units), +0x148 (leaders), +0x160 (revolt provinces), CArray<int> +0x110, flag +0x180
EU4CP_LINUX_FIELD(CRebelFaction_Units, 0xe0)
EU4CP_LINUX_FIELD(CRebelFaction_Leaders, 0x148)
EU4CP_LINUX_FIELD(CRebelFaction_RevoltProvinces, 0x160)
EU4CP_LINUX_FIELD(CRebelFaction_Occupied, 0x110)
EU4CP_LINUX_FIELD(CRebelFaction_InDelete, 0x180)
// CReferenceObject::Destroy: cmpb $0,0x14(%rdi); the ID's type at +0xc, set to 0xfffe
EU4CP_LINUX_FIELD(CReferenceObject_IdType, 0xc)
EU4CP_LINUX_FIELD(CReferenceObject_Registered, 0x14)
// CAIKing::UpdateArmyBases appends new CAIArmy* to +0xc48; CAIKing::KillMe appends to +0xac0;
// CAIAgent::DestroySubAgent: children list +0x30, owner compared at +0x28
EU4CP_LINUX_FIELD(CAIKing_ArmyAgents, 0xc48)
EU4CP_LINUX_FIELD(CAIKing_KillList, 0xac0)
EU4CP_LINUX_FIELD(CAIAgent_Owner, 0x28)
EU4CP_LINUX_FIELD(CAIAgent_Children, 0x30)
// CTextureHandler::GetTransparentAt: cmp %esi,0x7c(%rdi); mov 0x70(%rdi) + slot*40
EU4CP_LINUX_FIELD(CTextureHandler_MaskData, 0x70)
EU4CP_LINUX_FIELD(CTextureHandler_MaskCount, 0x7c)
// nm -S: _Z33UpdateCenterOfTradeGlobalModifierR8CCountry is 0x232 bytes
EU4CP_LINUX_FIELD(UpdateCenterOfTradeGlobalModifier_Size, 0x232)
// CInstantTextBox ctor: mov %r15,0x200(%rbx); RegisterObserver(+0x200, box+0xc8). CGuiObject::AddGestureRecognizer: +0x90.
// CGestureRecognizer::AccessTrackedFinger: +0x8; RegisterObserver: +0x28.
EU4CP_LINUX_FIELD(CInstantTextBox_PanGesture, 0x200)
EU4CP_LINUX_FIELD(CInstantTextBox_GestureObserver, 0xc8)
EU4CP_LINUX_FIELD(CGuiObject_Gestures, 0x90)
EU4CP_LINUX_FIELD(CGestureRecognizer_Fingers, 0x8)
EU4CP_LINUX_FIELD(CGestureRecognizer_Observers, 0x28)
EU4CP_LINUX_FIELD(CGui_Objects, 0x110)
EU4CP_LINUX_FIELD(CEditBox_TextBuffer, 0xc8)
EU4CP_LINUX_FIELD(CEditBox_HasFocus, 0x260)
EU4CP_LINUX_FIELD(CTextBuffer_Text, 0x30)
EU4CP_LINUX_FIELD(CTextBuffer_SelectionMode, 0x90)
// CGui::FindObject: cmpb $0x0,0xc4(object)
EU4CP_LINUX_FIELD(CGuiObject_ToBeKilled, 0xc4)
EU4CP_LINUX_FIELD(CAchievementsManager_Completed, 0x50)
EU4CP_LINUX_FIELD(CAchievementsManager_LastLoaded, 0x88)
EU4CP_LINUX_FIELD(CCurrentGameState_CloudSave, 0x7429)
EU4CP_LINUX_FIELD(CAchievementsManager_ExpectedTag, 0x80)
EU4CP_LINUX_FIELD(CEU4Application_ContinueInfo, 0x578)
EU4CP_LINUX_FIELD(CCountry_Prestige, 0xcd8)

// Windows only: what the Linux build does not need (its code calls the functions that use them, or menu_no_restart
// switches the game's own in-process exit on).
EU4CP_LINUX_FIELD_NONE(AudioMusicFile_Size)
EU4CP_LINUX_FIELD_NONE(CCountryDataBase_TagBuckets)
EU4CP_LINUX_FIELD_NONE(CCountry_CasusBellis)
EU4CP_LINUX_FIELD_NONE(CUnit_GetTotalNumOfCannons_CountryMergeReturn)
EU4CP_LINUX_FIELD_NONE(CGuiObject_vIsWindow)
// CFixedWindow::AttachObject: push_back(std::vector<CGuiObject*> at +0x788)
EU4CP_LINUX_FIELD(CFixedWindow_AttachedObjects, 0x788)
EU4CP_LINUX_FIELD_NONE(TWindow_GuiObject)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_Idle_RestartReturn)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_AlertManager)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_WarOverview)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_MinimapPanel)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_WarList)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_Graphics)
EU4CP_LINUX_FIELD_NONE(CInGameIdler_Tutorial)
EU4CP_LINUX_FIELD_NONE(CEU3Idler_Gui)
EU4CP_LINUX_FIELD_NONE(CEU3Idler_App)
EU4CP_LINUX_FIELD_NONE(CMinimapPanel_Minimap)
EU4CP_LINUX_FIELD_NONE(CEU4Application_Map)
EU4CP_LINUX_FIELD_NONE(CEU3GraphicalMap_ProvinceGraphics)
EU4CP_LINUX_FIELD_NONE(CProvinceGraphics_Size)
EU4CP_LINUX_FIELD_NONE(CProvinceGraphics_MapIcons)
EU4CP_LINUX_FIELD_NONE(CGameState_MapRandomize)
EU4CP_LINUX_FIELD_NONE(CGameState_RandomWorldSeed)
EU4CP_LINUX_FIELD_NONE(CMapRandomize_Seed)
EU4CP_LINUX_FIELD_NONE(CFrontEnd_ViewState)
EU4CP_LINUX_FIELD_NONE(CFrontEnd_Size)
EU4CP_LINUX_FIELD_NONE(CAlertManager_Size)
EU4CP_LINUX_FIELD_NONE(CGui_vOnKillAll)
EU4CP_LINUX_FIELD_NONE(CGuiObject_vKillObject)
EU4CP_LINUX_FIELD_NONE(CApplication_Idler)
EU4CP_LINUX_FIELD_NONE(CEU4Application_Graphics)
EU4CP_LINUX_FIELD_NONE(CEU4Application_Gui)
EU4CP_LINUX_FIELD_NONE(CSession_IsDummy)
EU4CP_LINUX_FIELD_NONE(CApplication_QuitFlags)
EU4CP_LINUX_FIELD_NONE(CEU4Application_ResetGame_GameStateDeleteReturn)
// CMonarch::CMonarch(CCountryTag) sets them (null religion, culture, dynasty); CMonarch::WriteMembers reads the flags
EU4CP_LINUX_FIELD(CMonarch_Religion, 0x50)
EU4CP_LINUX_FIELD(CMonarch_Culture, 0x58)
EU4CP_LINUX_FIELD(CMonarch_Dynasty, 0x60)
EU4CP_LINUX_FIELD(CMonarch_RulerFlags, 0x98)
// CBitmapFont::InitPostRead reads all but the factor, which GetHeight multiplies the line height with
EU4CP_LINUX_FIELD(CGraphicsSettings_Resolution, 0xe0)
EU4CP_LINUX_FIELD(CGraphicsSettings_GuiScale, 0xf8)
EU4CP_LINUX_FIELD(CBitmapFont_Graphics, 0x40)
EU4CP_LINUX_FIELD(CBitmapFont_AssetPath, 0xc0)
EU4CP_LINUX_FIELD(CBitmapFont_ScaledAssetPath, 0xe0)
EU4CP_LINUX_FIELD(CBitmapFont_CharacterScale, 0x940)
EU4CP_LINUX_FIELD(CGraphics_GuiScale, 0x325f8)
// CBitmapFont::CBitmapFont: AddLostDeviceInterface(this+0x38), _CharacterSet built at +0x100; its destructor:
// RemoveTexture on *(graphics+0x458). CGraphics::AddLostDeviceInterface appends to the vector at +0x4f0.
EU4CP_LINUX_FIELD(CBitmapFont_CharacterSet, 0x100)
EU4CP_LINUX_FIELD(CBitmapFont_LostDevice, 0x38)
EU4CP_LINUX_FIELD(CGraphics_TextureHandler, 0x458)
EU4CP_LINUX_FIELD(CGraphics_LostDeviceInterfaces, 0x4f0)
EU4CP_LINUX_FIELD(CLostDeviceInterface_vOnLostDevice, 0x10)
