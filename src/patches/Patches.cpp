#include "patches/Patches.h"

#include "game/GameFiles.h"

namespace eu4cp {

const char* PatchClassName(PatchClass cls) {
    switch (cls) {
        case PatchClass::Diagnostic: return "diagnostic";
        case PatchClass::Local: return "local";
        case PatchClass::Simulation: return "simulation";
    }
    return "?";
}

namespace {

constexpr GameFn kMeasureNeeds[] = {GameFn::CGameState_HandleDailyTick, GameFn::CGameState_MonthlyUpdate};

constexpr GameVar kFrameIntervalVars[] = {GameVar::gGameSpeedRenderInterval};
constexpr GameFn kFrameIntervalNeeds[] = {GameFn::CGameState_RenderFrameIfNeeded, GameFn::SDL_PumpEvents, GameFn::SDL_PeepEvents};
constexpr GameField kFrameIntervalFields[] = {GameField::CGameState_GameSpeed};

// The merge itself. The cannon count's parts and the element append differ by build (inlined on Windows):
// modifiers_fast::Install picks what the binding has.
constexpr GameFn kModifiersNeeds[]     = {GameFn::CModifier_AddAssign,
                                          GameFn::CModifier_AddedGrowInsert,
                                          GameFn::CCountryCachedData_GetModifiers};
constexpr GameVar kModifiersVars[]     = {GameVar::CModifier_Definitions};
constexpr GameField kModifiersFields[] = {GameField::CModifier_bDense,
                                          GameField::CModifier_AddedBegin,
                                          GameField::CModifier_AddedEnd,
                                          GameField::CModifier_AddedCap,
                                          GameField::CModifier_Elements,
                                          GameField::CModifier_ElementsData,
                                          GameField::CModifier_ElementsCapacity,
                                          GameField::CModifier_ElementsSize,
                                          GameField::CCountryCachedData_Modifiers,
                                          GameField::CCountryModifiers_State,
                                          GameField::ModifierDefinition_Size,
                                          GameField::ModifierDefinition_Transformer};

constexpr GameFn kZipNeeds[]     = {GameFn::PhysFS_ZIP_read, GameFn::PhysFS_ZIP_destroy, GameFn::PHYSFS_setErrorCode};
constexpr GameField kZipFields[] = {GameField::PhysfsIo_Opaque,
                                    GameField::PhysfsIo_Read,
                                    GameField::PhysfsIo_Seek,
                                    GameField::PhysfsIo_Tell,
                                    GameField::PhysfsIo_Destroy,
                                    GameField::ZipFileInfo_Entry,
                                    GameField::ZipFileInfo_ArchiveIo,
                                    GameField::ZipFileInfo_CompressedPos,
                                    GameField::ZipFileInfo_UncompressedPos,
                                    GameField::ZipFileInfo_AvailIn,
                                    GameField::ZipFileInfo_TotalOut,
                                    GameField::ZipEntry_Offset,
                                    GameField::ZipEntry_GeneralBits,
                                    GameField::ZipEntry_CompressionMethod,
                                    GameField::ZipEntry_CompressedSize,
                                    GameField::ZipEntry_UncompressedSize};

constexpr GameFn kDiplomacyNeeds[]     = {GameFn::CCountry_CheckDiplomacyChange, GameFn::CGregorianDate_GetDayOfMonth};
constexpr GameVar kDiplomacyVars[]     = {GameVar::CCurrentGameState_pInstance};
constexpr GameField kDiplomacyFields[] = {GameField::CGameState_Date, GameField::CGameState_Loader};
constexpr GameFn kDeadTagsNeeds[]      = {GameFn::CCountry_MonthlyUpdateSerial, GameFn::CGameState_MonthlyUpdate};
constexpr GameField kDeadTagsFields[]  = {GameField::CGameState_Loader,
                                          GameField::CCountry_NumOwnedProvinces,
                                          GameField::CCountry_TagType,
                                          GameField::CGameState_MonthlyUpdate_CountryReturn};
constexpr GameFn kEstatesNeeds[]       = {GameFn::CCountry_UpdateEstates,
                                          GameFn::CEstateType_IsValidForCountry,
                                          GameFn::CCountry_HasEstate,
                                          GameFn::CCountry_DailyUpdateSerial};
constexpr GameField kEstatesFields[]   = {GameField::CGameState_Loader,
                                          GameField::CCountry_Tag,
                                          GameField::CCountry_DailyUpdateSerial_EstatesReturn};
// Also CCountry::UpdateCasusBellis, or what it forwards to where it is inlined: Install checks.
constexpr GameFn kSupportFixNeeds[]     = {GameFn::CDependency_OnDisable,
                                           GameFn::CCountry_RefreshKnowledge,
                                           GameFn::CCountryCachedData_CalcDiploRelations};
constexpr GameField kSupportFixFields[] = {GameField::CCountry_CachedData, GameField::CDependency_OnDisable_SubjectRefreshReturn};
#ifdef _WIN32 // the monthly decay calls AddArmyTradition / AddNavyTradition there (inlined on Linux)
constexpr GameFn kTraditionNeeds[] = {GameFn::CCountry_AddArmyTradition,
                                      GameFn::CCountry_AddNavyTradition,
                                      GameFn::CCountry_CalculateModifier,
                                      GameFn::CCountry_MonthlyUpdateSerial};
#else
constexpr GameFn kTraditionNeeds[] = {GameFn::CCountry_SetArmyTradition,
                                      GameFn::CCountry_SetNavyTradition,
                                      GameFn::CCountry_CalculateModifier,
                                      GameFn::CCountry_MonthlyUpdateSerial};
#endif
constexpr GameField kTraditionFields[] = {GameField::CGameState_Loader,
                                          GameField::CCountry_NeedsRefresh,
                                          GameField::CCountry_NeedsRefreshFileline,
                                          GameField::CCountry_MonthlyUpdate_ArmyTraditionReturn,
                                          GameField::CCountry_MonthlyUpdate_NavyTraditionReturn,
                                          GameField::CCountry_MonthlyUpdate_CalculateModifierReturn};
// Also AudioMusicClose, or what it is inlined as: music_parallel::Install checks.
constexpr GameFn kMusicNeeds[] = {GameFn::AudioMusicCreate, GameFn::AudioMusicOpen, GameFn::NAssetFactoryAudio_LoadAssetsAudio};
constexpr GameField kMusicFields[] = {GameField::SMusicDesc_Path,
                                      GameField::SMusicDesc_Size,
                                      GameField::SMusicDesc_ResultBegin,
                                      GameField::SMusicDesc_ResultEnd};

// Also CTriggerDataBase::OptimizeTriggers, or InitGame where that is inlined: trigger_ranks::Install checks.
constexpr GameFn kTriggerNeeds[]     = {GameFn::CTriggerOptimizer_GetProfileGuidedRank};
constexpr GameField kTriggerFields[] = {GameField::CTrigger_Children,
                                        GameField::CTrigger_ChildCount,
                                        GameField::CTrigger_Token,
                                        GameField::STriggerNode_Token,
                                        GameField::STriggerNode_ChildListHead,
                                        GameField::TriggerSetNode_Child,
                                        GameField::TriggerOptimizer_ProfileListHead,
                                        GameField::TriggerOptimizer_ProfileCount,
                                        GameField::TriggerProfileNode_Key,
                                        GameField::TriggerProfileNode_Rank};

constexpr GameFn kUiScaleNeeds[]     = {GameFn::CGraphicsSettings_InitPostRead,
                                        GameFn::CApplication_CreateApplicationWindow,
                                        GameFn::CTooltipViewController_GetAdjustedTooltipPosition};
constexpr GameVar kUiScaleVars[]     = {GameVar::CTooltipViewController_Offset, GameVar::CTooltipViewController_BigOffsetAbove};
constexpr GameField kUiScaleFields[] = {GameField::CGraphicsSettings_Resolution, GameField::CGraphicsSettings_GuiScale};
constexpr GameFn kTallWindowsNeeds[] = {GameFn::CGraphicsSettings_InitPostRead, GameFn::MountGameVFS, EU4CP_GAME_FILES_NEEDS};
constexpr GameFn kSharpTextNeeds[]   = {
    GameFn::CBitmapFont_InitPostRead,
    GameFn::CBitmapFont_RenderToTexture,
    GameFn::GfxCreateRenderTargetTexture,
    GameFn::GfxGetTextureDescription,
    GameFn::CTextureHandler_RemoveTexture,
    GameFn::CTextSprite_OnLostDevice,
    GameFn::CGraphicsSettings_InitPostRead,
    GameFn::MountGameVFS,
#ifdef _WIN32
    GameFn::GfxCreateRenderTargetTextureDX9,
    GameFn::GfxGetTextureDescriptionDX9,
#endif
    EU4CP_GAME_FILES_NEEDS,
};
constexpr GameField kSharpTextFields[] = {
    GameField::CBitmapFont_Graphics,
    GameField::CBitmapFont_AssetPath,
    GameField::CBitmapFont_ScaledAssetPath,
    GameField::CBitmapFont_CharacterScale,
    GameField::CBitmapFont_CharacterSet,
    GameField::CBitmapFont_LostDevice,
    GameField::CGraphics_GuiScale,
    GameField::CGraphics_TextureHandler,
    GameField::CGraphics_LostDeviceInterfaces,
    GameField::CLostDeviceInterface_vOnLostDevice,
    GameField::CGraphicsSettings_GuiScale,
};
constexpr GameFn kMenuDialogNeeds[]   = {GameFn::CFrontEnd_Idle}; // and game::dialog::Needs(): Install checks
constexpr GameFn kSettingsMenuNeeds[] = {
    GameFn::VFSInit,
    GameFn::PHYSFS_mount,
    GameFn::CAchievementsManager_SetValidated,
    GameFn::PdxLocalizeAndReplace,
    GameFn::CSettingsScreen_SetupGamePane,
    GameFn::CFixedWindow_AttachObject,
    GameFn::CGui_AddGuiObject,
    GameFn::CFixedWindow_GetCheckbox,
    GameFn::CCheckBox_ActivateCurrentState,
    GameFn::CEU3Dialog_Ctor,
    GameFn::CEU3Idler_AddUpdateable,
    GameFn::CFrontEndState_Show,
    GameFn::CFrontEnd_Idle,
    GameFn::CInGameIdler_Idle,
    GameFn::CFixedWindow_GetEditBox,
    GameFn::CTextBuffer_SetString,
    GameFn::CEditBox_UpdateEditSprite,
    GameFn::CTextBuffer_MoveToHome,
    GameFn::CTextBuffer_SelectToEnd,
#ifdef _WIN32 // the dialog is made, and the game's strings freed, on the game's heap
    GameFn::Game_OperatorNewArray,
    GameFn::Game_OperatorDeleteSized,
#endif
};
constexpr GameVar kSettingsMenuVars[]     = {GameVar::CGui_pGui};
constexpr GameField kSettingsMenuFields[] = {GameField::CSettingsScreen_Idler,
                                             GameField::CGui_TypeMap,
                                             GameField::CGuiTypeMap_vFind,
                                             GameField::CGui_Graphics,
                                             GameField::CGraphics_InstantiateArg,
                                             GameField::CGuiType_vInstantiate,
                                             GameField::TButton_Observable,
                                             GameField::CButtonObservable_vAttach,
                                             GameField::CEU3Dialog_Window,
                                             GameField::CEU3Dialog_Size,
                                             GameField::CGuiObject_vGetName,
                                             GameField::TWindow_vTryGetInstantTextBox,
                                             GameField::CGuiObject_TooltipHandler,
                                             GameField::CButtonStandard_Position,
                                             GameField::CButtonStandard_vMoveTo,
                                             GameField::CCheckBox_State,
                                             GameField::CEditBox_TextBuffer,
                                             GameField::CEditBox_HasFocus,
                                             GameField::CTextBuffer_Text,
                                             GameField::CTextBuffer_SelectionMode,
#ifdef _WIN32
                                             GameField::CGuiObject_vIsWindow,
                                             GameField::TWindow_GuiObject,
#endif
                                             GameField::CGui_Objects,
                                             GameField::CGuiObject_ToBeKilled,
                                             GameField::CFixedWindow_AttachedObjects};
constexpr GameFn kMenuIntroNeeds[] = {GameFn::NDefines_LoadDefines};
#ifdef _WIN32 // RecreateInstance and ReSetupPorts are inlined into ResetGame there
constexpr GameFn kResetLeakNeeds[]     = {GameFn::CCountry_Destructor,
                                          GameFn::CCountry_Clear,
                                          GameFn::CCurrentGameState_DeletingDestructor,
                                          GameFn::CHistoryDataBase_DestroyDatabase,
                                          GameFn::CBattleResultChange_DeletingDestructor,
                                          GameFn::CBattleResult_DeletingDestructor,
                                          GameFn::CMonarchChange_DeletingDestructor,
                                          GameFn::CHeirChange_DeletingDestructor,
                                          GameFn::CQueenChange_DeletingDestructor,
                                          GameFn::CMonarch_Destructor,
                                          GameFn::CEstateValue_DeletingDestructor,
                                          GameFn::CReferenceObject_GetAllOfType,
                                          GameFn::CRebelFaction_Destructor,
                                          GameFn::CAIKing_DeletingDestructor,
                                          GameFn::CTextureHandler_UnloadTexture,
                                          GameFn::CTradeNodeDatabase_InitializeInstance,
                                          GameFn::CTradeNodeDatabase_AccessInstance,
                                          GameFn::CEU4Application_LoadDatabasesAfterReset,
                                          GameFn::CCountry_AddTemporaryModifier,
                                          GameFn::UpdateCenterOfTradeGlobalModifier,
                                          GameFn::CGraphicalModifier_DeletingDestructor,
                                          GameFn::CInstantTextBox_Destructor,
                                          GameFn::CEU4Application_ResetGame,
                                          GameFn::Game_OperatorNewArray,
                                          GameFn::Game_OperatorDeleteSized};
constexpr GameVar kResetLeakVars[]     = {GameVar::CMonarch_vtable,
                                          GameVar::CHeir_vtable,
                                          GameVar::CForeignHeir_vtable,
                                          GameVar::CQueen_vtable,
                                          GameVar::CLeader_vtable,
                                          GameVar::CRebelFaction_vtable,
                                          GameVar::CAIArmy_vtable,
                                          GameVar::CBattleResultChange_vtable,
                                          GameVar::CMonarchChange_vtable,
                                          GameVar::CHeirChange_vtable,
                                          GameVar::CQueenChange_vtable};
constexpr GameField kResetLeakFields[] = {GameField::CCountry_IdeaGroupTable,
                                          GameField::CBattleResultChange_Battle,
                                          GameField::CMonarchChange_Character,
                                          GameField::CCountry_Estates,
                                          GameField::CEstate_Size,
                                          GameField::CEstate_TemporaryValues1,
                                          GameField::CEstate_TemporaryValues2,
                                          GameField::CLeader_Unit,
                                          GameField::CLeader_TagValid,
                                          GameField::CRebelFaction_Units,
                                          GameField::CRebelFaction_Leaders,
                                          GameField::CRebelFaction_RevoltProvinces,
                                          GameField::CRebelFaction_Occupied,
                                          GameField::CRebelFaction_InDelete,
                                          GameField::CReferenceObject_IdType,
                                          GameField::CReferenceObject_Registered,
                                          GameField::CAIKing_ArmyAgents,
                                          GameField::CAIKing_KillList,
                                          GameField::CAIAgent_Owner,
                                          GameField::CAIAgent_Children,
                                          GameField::CTextureHandler_MaskData,
                                          GameField::CTextureHandler_MaskCount,
                                          GameField::UpdateCenterOfTradeGlobalModifier_Size,
                                          GameField::CInstantTextBox_PanGesture,
                                          GameField::CInstantTextBox_GestureObserver,
                                          GameField::CGuiObject_Gestures,
                                          GameField::CGestureRecognizer_Fingers,
                                          GameField::CGestureRecognizer_Observers,
                                          GameField::CEU4Application_ResetGame_GameStateDeleteReturn};
#else
constexpr GameFn kResetLeakNeeds[]     = {GameFn::CCountry_Destructor,
                                          GameFn::CCountry_Clear,
                                          GameFn::CCurrentGameState_RecreateInstance,
                                          GameFn::CHistoryDataBase_DestroyDatabase,
                                          GameFn::CBattleResultChange_DeletingDestructor,
                                          GameFn::CBattleResult_DeletingDestructor,
                                          GameFn::CMonarchChange_DeletingDestructor,
                                          GameFn::CHeirChange_DeletingDestructor,
                                          GameFn::CQueenChange_DeletingDestructor,
                                          GameFn::CMonarch_Destructor,
                                          GameFn::CEstateValue_DeletingDestructor,
                                          GameFn::CReferenceObject_GetAllOfType,
                                          GameFn::CRebelFaction_Destructor,
                                          GameFn::CAIKing_DeletingDestructor,
                                          GameFn::CTextureHandler_UnloadTexture,
                                          GameFn::CTradeNodeDatabase_InitializeInstance,
                                          GameFn::CTradeNodeDatabase_AccessInstance,
                                          GameFn::CEU4Application_LoadDatabasesAfterReset,
                                          GameFn::CEU3GraphicalMap_ReSetupPorts,
                                          GameFn::CCountry_AddTemporaryModifier,
                                          GameFn::UpdateCenterOfTradeGlobalModifier,
                                          GameFn::CGraphicalModifier_DeletingDestructor,
                                          GameFn::CInstantTextBox_Destructor};
constexpr GameVar kResetLeakVars[]     = {GameVar::CMonarch_vtable,
                                          GameVar::CHeir_vtable,
                                          GameVar::CForeignHeir_vtable,
                                          GameVar::CQueen_vtable,
                                          GameVar::CLeader_vtable,
                                          GameVar::CRebelFaction_vtable,
                                          GameVar::CAIArmy_vtable};
constexpr GameField kResetLeakFields[] = {GameField::CCountry_IdeaGroupTable,
                                          GameField::CBattleResultChange_Battle,
                                          GameField::CMonarchChange_Character,
                                          GameField::CCountry_Estates,
                                          GameField::CEstate_Size,
                                          GameField::CEstate_TemporaryValues1,
                                          GameField::CEstate_TemporaryValues2,
                                          GameField::CLeader_Unit,
                                          GameField::CLeader_TagValid,
                                          GameField::CRebelFaction_Units,
                                          GameField::CRebelFaction_Leaders,
                                          GameField::CRebelFaction_RevoltProvinces,
                                          GameField::CRebelFaction_Occupied,
                                          GameField::CRebelFaction_InDelete,
                                          GameField::CReferenceObject_IdType,
                                          GameField::CReferenceObject_Registered,
                                          GameField::CAIKing_ArmyAgents,
                                          GameField::CAIKing_KillList,
                                          GameField::CAIAgent_Owner,
                                          GameField::CAIAgent_Children,
                                          GameField::CTextureHandler_MaskData,
                                          GameField::CTextureHandler_MaskCount,
                                          GameField::UpdateCenterOfTradeGlobalModifier_Size,
                                          GameField::CInstantTextBox_PanGesture,
                                          GameField::CInstantTextBox_GestureObserver,
                                          GameField::CGuiObject_Gestures,
                                          GameField::CGestureRecognizer_Fingers,
                                          GameField::CGestureRecognizer_Observers};
#endif
constexpr GameFn kSubjectLeakNeeds[]     = {GameFn::CCountryModifiers_Destructor};
constexpr GameVar kSubjectLeakVars[]     = {GameVar::CStaticModifier_vtable};
constexpr GameField kSubjectLeakFields[] = {GameField::CCountryModifiers_SubjectModifiers};
#ifdef _WIN32 // the patch's own exit (this build has no in-process one): the steps of the Linux build's
constexpr GameFn kMenuNoRestartNeeds[]     = {GameFn::CIntegerFlags_Clear,
                                              GameFn::CApplication_Restart,
                                              GameFn::CInGameIdler_Idle,
                                              GameFn::CInGameIdler_SendSessionOverTelemetryEvent,
                                              GameFn::CInGameIdler_HideViews,
                                              GameFn::CAlertManager_Destructor,
                                              GameFn::EU4MusicStop,
                                              GameFn::NBusyCursor_SetBusy,
                                              GameFn::CreateLoadScreen,
                                              GameFn::ShowLoadscreenWindow,
                                              GameFn::CEU4Application_RenderLoadScreenIfAllowed,
                                              GameFn::CCurrentGameState_SetGameStarted,
                                              GameFn::CGameState_IsRandomNewWorld,
                                              GameFn::CGameState_SetRandomNewWorld,
                                              GameFn::CMapRandomize_SetSeed,
                                              GameFn::CMapRandomize_Restore,
                                              GameFn::CGameState_UpdateUsedProvinces,
                                              GameFn::CInGameIdler_ResetGamestate,
                                              GameFn::CFrontEnd_Ctor,
                                              GameFn::CApplication_SetIdler,
                                              GameFn::CEU3Minimap_RemoveLines,
                                              GameFn::CEU3Idler_UpdateTI,
                                              GameFn::PdxLocalizeAndReplace,
                                              GameFn::Game_OperatorNewArray,
                                              GameFn::Game_OperatorDeleteSized,
                                              GameFn::CEU4Application_ResetGame,
                                              GameFn::CConsoleCmdManager_Execute,
                                              GameFn::CFrontEndView_GetMultiplayerAvailability,
                                              GameFn::CFrontEndState_MultiPlayer,
                                              GameFn::CFrontEndState_UpdateMultiplayerButton,
                                              GameFn::NDialog_ShowConfirm,
                                              GameFn::CAchievementsManager_AccessInstance,
                                              GameFn::CEU4Application_SetNewContinueSave,
                                              GameFn::CEU4Application_FindContinueSave,
                                              GameFn::CSaveHeaderInfo_Clear,
                                              GameFn::Game_MtxLock,
                                              GameFn::Game_MtxUnlock,
                                              GameFn::StrengthCache_ClearUnits,
                                              GameFn::StrengthCache_ClearProvinces,
                                              GameFn::CGameSetup_Back,
                                              GameFn::CustomCountryManager_Clear};
constexpr GameVar kMenuNoRestartVars[]     = {GameVar::CNullMonarch_pNullMonarch,
                                              GameVar::CNullHeir_pNullHeir,
                                              GameVar::CNullQueen_pNullQueen,
                                              GameVar::CCurrentGameState_pInstance,
                                              GameVar::CButtonMenu_pMainButtonMenu,
                                              GameVar::g_bBlockMultiplayer,
                                              GameVar::g_bInfiniteCombat,
                                              GameVar::g_bInstantBuild,
                                              GameVar::g_bInstantColonyBuild,
                                              GameVar::g_nRunYear,
                                              GameVar::nFixedDice,
                                              GameVar::s_bDisableDLC,
                                              GameVar::g_ContinueSave,
                                              GameVar::StrengthCache_Mutex,
                                              GameVar::StrengthCache_ListData,
                                              GameVar::StrengthCache_ListSize,
                                              GameVar::CApplication_pInstance};
constexpr GameField kMenuNoRestartFields[] = {GameField::CMonarch_Religion,
                                              GameField::CMonarch_Culture,
                                              GameField::CMonarch_Dynasty,
                                              GameField::CMonarch_RulerFlags,
                                              GameField::CInGameIdler_Idle_RestartReturn,
                                              GameField::CApplication_Idler,
                                              GameField::CEU3Idler_App,
                                              GameField::CEU3Idler_Gui,
                                              GameField::CInGameIdler_AlertManager,
                                              GameField::CAlertManager_Size,
                                              GameField::CInGameIdler_WarOverview,
                                              GameField::CInGameIdler_MinimapPanel,
                                              GameField::CMinimapPanel_Minimap,
                                              GameField::CInGameIdler_WarList,
                                              GameField::CInGameIdler_Graphics,
                                              GameField::CInGameIdler_Tutorial,
                                              GameField::CEU4Application_Map,
                                              GameField::CEU4Application_Graphics,
                                              GameField::CEU4Application_Gui,
                                              GameField::CEU3GraphicalMap_ProvinceGraphics,
                                              GameField::CProvinceGraphics_Size,
                                              GameField::CProvinceGraphics_MapIcons,
                                              GameField::CGameState_MapRandomize,
                                              GameField::CGameState_RandomWorldSeed,
                                              GameField::CMapRandomize_Seed,
                                              GameField::CFrontEnd_Size,
                                              GameField::CFrontEnd_ViewState,
                                              GameField::CGui_Objects,
                                              GameField::CGuiObject_vKillObject,
                                              GameField::CGui_vOnKillAll,
                                              GameField::CEU4Application_Session,
                                              GameField::CSession_Server,
                                              GameField::CSession_Pending,
                                              GameField::CServer_vUpdate,
                                              GameField::CServer_vCollect,
                                              GameField::CServer_vAsyncCommands,
                                              GameField::CGameState_MultiplayerLock,
                                              GameField::UpdateMultiplayerButton_AvailabilityReturn,
                                              GameField::CAchievementsManager_Completed,
                                              GameField::CAchievementsManager_LastLoaded,
                                              GameField::CAchievementsManager_ExpectedTag,
                                              GameField::CCurrentGameState_CloudSave,
                                              GameField::CEU4Application_ContinueInfo,
                                              GameField::CSession_IsDummy,
                                              GameField::CApplication_QuitFlags};
#else
constexpr GameFn kMenuNoRestartNeeds[]     = {GameFn::CIntegerFlags_Clear,
                                              GameFn::CApplication_CanRestart,
                                              GameFn::CEU3Idler_UpdateTI,
                                              GameFn::CInGameIdler_Idle,
                                              GameFn::CApplication_AccessInstance,
                                              GameFn::CEU4Application_ResetGame,
                                              GameFn::CConsoleCmdManager_Execute,
                                              GameFn::CStrengthFactorCacheManager_ClearCaches,
                                              GameFn::PdxLocalizeAndReplace,
                                              GameFn::CFrontEndView_GetMultiplayerAvailability,
                                              GameFn::CFrontEndState_MultiPlayer,
                                              GameFn::CFrontEndState_UpdateMultiplayerButton,
                                              GameFn::NDialog_ShowConfirm,
                                              GameFn::CApplication_Restart,
                                              GameFn::CAchievementsManager_AccessInstance,
                                              GameFn::CEU4Application_SetNewContinueSave,
                                              GameFn::CEU4Application_FindContinueSave,
                                              GameFn::CBasicSaveInfo_Clear,
                                              GameFn::CSaveHeaderInfo_Clear};
constexpr GameVar kMenuNoRestartVars[]     = {GameVar::CNullMonarch_pNullMonarch,
                                              GameVar::CNullHeir_pNullHeir,
                                              GameVar::CNullQueen_pNullQueen,
                                              GameVar::CCurrentGameState_pInstance,
                                              GameVar::g_bBlockMultiplayer,
                                              GameVar::g_bInfiniteCombat,
                                              GameVar::g_bInstantBuild,
                                              GameVar::g_bInstantColonyBuild,
                                              GameVar::g_nRunYear,
                                              GameVar::nFixedDice,
                                              GameVar::s_bDisableDLC,
                                              GameVar::g_ContinueSave};
constexpr GameField kMenuNoRestartFields[] = {GameField::CMonarch_Religion,
                                              GameField::CMonarch_Culture,
                                              GameField::CMonarch_Dynasty,
                                              GameField::CMonarch_RulerFlags,
                                              GameField::CGameState_GraphicsOwner,
                                              GameField::CInGameIdler_Idle_UpdateTIReturn,
                                              GameField::UpdateMultiplayerButton_AvailabilityReturn,
                                              GameField::CEU4Application_Session,
                                              GameField::CSession_Server,
                                              GameField::CSession_Pending,
                                              GameField::CServer_vUpdate,
                                              GameField::CServer_vCollect,
                                              GameField::CServer_vAsyncCommands,
                                              GameField::CGameState_MultiplayerLock,
                                              GameField::CAchievementsManager_Completed,
                                              GameField::CAchievementsManager_LastLoaded,
                                              GameField::CCurrentGameState_CloudSave,
                                              GameField::CAchievementsManager_ExpectedTag,
                                              GameField::CEU4Application_ContinueInfo};
#endif
#ifndef _WIN32
constexpr GameFn kBorderlessNeeds[] = {GameFn::SDL_CreateWindow_REAL, GameFn::SDL_SetHintWithPriority_REAL};
#endif
constexpr GameFn kChooseScreenNeeds[]     = {GameFn::SDL_CreateWindow_REAL,
                                             GameFn::SDL_GetDesktopDisplayMode_REAL,
                                             GameFn::SDL_GetNumVideoDisplays_REAL,
                                             GameFn::SDL_GetDisplayName_REAL,
                                             GameFn::CSettingsScreen_SetupVideoPane,
                                             GameFn::CSettingsScreen_Apply,
                                             GameFn::CSettingsItem_Ctor,
                                             GameFn::CSettingsItem_Store,
                                             GameFn::CSettingsItem_GetToolTip,
                                             GameFn::CInstantTextBox_ChangeString};
constexpr GameField kChooseScreenFields[] = {GameField::CSettingsScreen_Window,
                                             GameField::TWindow_vGetWindow,
                                             GameField::TWindow_vGetListbox,
                                             GameField::CListbox_vAddItem,
                                             GameField::CSettingsItem_Size,
                                             GameField::CSettingsItem_Window,
                                             GameField::CSettingsItem_Value,
                                             GameField::CSettingsItem_Type,
                                             GameField::CSettingsItem_TooltipHandler,
                                             GameField::TWindow_vTryGetInstantTextBox};
constexpr GameFn kChooseFontNeeds[]       = {GameFn::MountGameVFS,
                                             GameFn::CAccessibilitySettingsPane_Setup,
                                             GameFn::CSettingsScreen_Apply,
                                             GameFn::CInstantTextBox_ChangeString,
                                             GameFn::CFixedWindow_GetButton,
                                             EU4CP_GAME_FILES_NEEDS};
constexpr GameField kChooseFontFields[]   = {GameField::TWindow_vTryGetInstantTextBox,
                                             GameField::TButton_Observable,
                                             GameField::CButtonObservable_vAttach,
                                             GameField::CGuiObject_TooltipHandler};
constexpr GameVar kMenuIntroVars[]        = {GameVar::NFrontend_TIME_FROZEN,
                                             GameVar::NFrontend_GUI_START_MOVE_TIME,
                                             GameVar::NFrontend_FADE_IN_DONE_TIME};

// zlibVersion, deflateSetDictionary and crc32 too where the game has them (not Windows): save_compress::Install.
constexpr GameFn kSaveNeeds[]     = {GameFn::CZipArchive_WriteDeflateCompressed,
                                     GameFn::CZipArchive_AddFile,
                                     GameFn::CGameStateSaveTask_Run,
                                     GameFn::zlib_deflateInit2_,
                                     GameFn::zlib_deflate,
                                     GameFn::zlib_deflateEnd,
                                     GameFn::zlib_inflateInit2_,
                                     GameFn::zlib_inflate,
                                     GameFn::zlib_inflateEnd};
constexpr GameField kSaveFields[] = {GameField::CFile_vRead,
                                     GameField::CFile_vWriteData,
                                     GameField::CFile_vSeekStart,
                                     GameField::CFile_vGetSize,
                                     GameField::CZipArchive_File,
                                     GameField::CGameStateSaveTask_RunSize};

// Also the int constructors and CLexer::IsDynamic or, where they are inlined (Windows), the callers: Install checks.
constexpr GameFn kNumbersNeeds[]     = {GameFn::CToken_CtorFixed, GameFn::CWriter_WriteToken, GameFn::CWriter_Ctor};
constexpr GameField kNumbersFields[] = {GameField::CToken_Text,
                                        GameField::CToken_TextSize,
                                        GameField::CToken_Flag,
                                        GameField::CToken_Size,
                                        GameField::CWriter_File,
                                        GameField::CWriter_Binary,
                                        GameField::CWriter_Size,
                                        GameField::CFile_Type,
                                        GameField::CFile_vWriteString,
                                        GameField::CFile_vWriteData};

const PatchDef kPatches[] = {
    {
        .key            = "measure",
        .topic          = "diagnostics",
        .description    = "Log game speed per month and loading times to eu4cp.log and eu4cp_measure.csv",
        .cls            = PatchClass::Diagnostic,
        .defaultOn      = false,
        .live           = true,
        .needs          = kMeasureNeeds,
        .declareOptions = measure::DeclareOptions,
        .install        = measure::Install,
        .switched       = measure::Switched,
    },
    {
        // From EU4Perf (neonbones52): speed5_frame_interval.
        .key = "speed5_frame_interval",
        .description =
            "At speed 5, redraw the screen less often during long game days, which leaves more time for the game itself",
        // Render cadence only: the simulation is untouched, so it is safe in multiplayer.
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .live           = true,
        .needs          = kFrameIntervalNeeds,
        .needsVars      = kFrameIntervalVars,
        .needsFields    = kFrameIntervalFields,
        .declareOptions = frame_interval::DeclareOptions,
        .install        = frame_interval::Install,
        .switched       = frame_interval::Switched,
        .report         = frame_interval::Report,
    },
    {
        // Idea from EU4Perf (neonbones52) and EU4 Performance Accelerator (nsYW); code written for the Linux build.
        .key            = "modifiers_fast",
        .description    = "Faster adding up of modifiers (the bonuses and maluses on countries and provinces); same results",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .live           = true,
        .needs          = kModifiersNeeds,
        .needsVars      = kModifiersVars,
        .needsFields    = kModifiersFields,
        .declareOptions = modifiers_fast::DeclareOptions,
        .install        = modifiers_fast::Install,
        .report         = modifiers_fast::Report,
    },
    {
        // From EU4Perf (neonbones52): startup_zip.
        .key            = "zip_libdeflate",
        .topic          = "startup",
        .description    = "Unpack the game's zip archives (DLC music, models) faster; same files",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kZipNeeds,
        .needsFields    = kZipFields,
        .declareOptions = zip_libdeflate::DeclareOptions,
        .install        = zip_libdeflate::Install,
        .report         = zip_libdeflate::Report,
    },
    {
        // From EU4Perf (neonbones52): startup_music.
        .key            = "music_parallel",
        .topic          = "startup",
        .description    = "Read the music tracks' length and format on several threads instead of one",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kMusicNeeds,
        .needsFields    = kMusicFields,
        .declareOptions = music_parallel::DeclareOptions,
        .install        = music_parallel::Install,
        .report         = music_parallel::Report,
    },
    {
        // From EU4Perf (neonbones52): startup_triggers.
        .key            = "trigger_ranks",
        .topic          = "startup",
        .description    = "Sort the game's trigger checks faster while loading; same order",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kTriggerNeeds,
        .needsFields    = kTriggerFields,
        .declareOptions = trigger_ranks::DeclareOptions,
        .install        = trigger_ranks::Install,
        .report         = trigger_ranks::Report,
    },
    {
        // Idea from EU4 Performance Accelerator (nsYW) and EU4Perf (neonbones52); code written for the Linux build.
        .key         = "save_compress",
        .topic       = "saves",
        .description = "Compress saves on several threads (autosaves stutter less). The save file's compressed "
                       "bytes differ from the game's; what they unpack to, and the save's checksum, are the same",
        .cls         = PatchClass::Local,
        // On since 2026-12-07: ironman saves written with it loaded in the unpatched game and back (user's round trip).
        .defaultOn      = true,
        .live           = true,
        .needs          = kSaveNeeds,
        .needsFields    = kSaveFields,
        .declareOptions = save_compress::DeclareOptions,
        .install        = save_compress::Install,
        .report         = save_compress::Report,
    },
    {
        // Idea from EU4Perf (neonbones52); code written for the Linux build.
        .key            = "save_numbers",
        .topic          = "saves",
        .description    = "Write the numbers in a save without printing each one as text and reading it back; the "
                          "save file is byte for byte the same",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .live           = true,
        .needs          = kNumbersNeeds,
        .needsFields    = kNumbersFields,
        .declareOptions = save_numbers::DeclareOptions,
        .install        = save_numbers::Install,
        .report         = save_numbers::Report,
    },
    {
        .key         = "diplomacy_change_monthly",
        .description = "Clear the daily \"diplomacy changed\" marks once a month instead of every day (EU4Perf). "
                       "Speed: with monthly_skip_dead_tags, +6.8% at speed 5 on Linux (3 A/B runs of 2 years). Drawback: nothing "
                       "in the game's rules reads "
                       "these marks; only saves do, so a save lists the relations changed since the 1st of the month "
                       "rather than since yesterday, and loading it rebuilds a few more navies' trade routes",
        .cls         = PatchClass::Simulation,
        .needs       = kDiplomacyNeeds,
        .needsVars   = kDiplomacyVars,
        .needsFields = kDiplomacyFields,
        .install     = diplomacy_change_monthly::Install,
        .report      = diplomacy_change_monthly::Report,
    },
    {
        .key         = "monthly_skip_dead_tags",
        .description = "Skip the monthly update of countries that own no provinces (EU4Perf). Drawback: a dead "
                       "country's own state (opinions, temporary modifiers, corruption, power projection...) stops "
                       "ageing until it returns, so a tag that is released again comes back with what it had when it "
                       "died instead of a month-by-month aged version (it still gets a fresh update when released)",
        .cls         = PatchClass::Simulation,
        .needs       = kDeadTagsNeeds,
        .needsVars   = kDiplomacyVars,
        .needsFields = kDeadTagsFields,
        .install     = monthly_skip_dead_tags::Install,
        .report      = monthly_skip_dead_tags::Report,
    },
    {
        .key = "estates_monthly_validity",
        .description =
            "Check whether estates became valid or invalid once a month per country instead of every day "
            "(EU4Perf). Speed: small on Linux (no gain measurable in 3 A/B runs; the checks it skips are "
            "under ~1.5% of the main thread). Drawback: an estate can appear or disappear up to a month late, e.g. after a "
            "religion or culture change (reform changes, tag changes, new trading cities and estate kingdoms "
            "still update at once)",
        .cls         = PatchClass::Simulation,
        .needs       = kEstatesNeeds,
        .needsVars   = kDiplomacyVars,
        .needsFields = kEstatesFields,
        .install     = estates_monthly_validity::Install,
        .report      = estates_monthly_validity::Report,
    },
    {
        .key         = "fix_reset_leaks",
        .topic       = "memory",
        .description = "The game's world reset (an exit to the menu without a restart, or loading a save from inside a "
                       "campaign) loses part of the old campaign's memory, about 11 MB per exit from a 1720 save (found "
                       "by Hamweard). The fix frees it as the game drops it. Memory only: the game computes the same "
                       "results. Always on while menu_no_restart is on",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .live        = true,
        .needs       = kResetLeakNeeds,
        .needsVars   = kResetLeakVars,
        .needsFields = kResetLeakFields,
        .install     = fix_reset_leaks::Install,
        .report      = fix_reset_leaks::Report,
    },
    {
        .key         = "fix_subject_modifier_leak",
        .topic       = "memory",
        .description = "Each recalculation of an overlord's modifiers allocates one modifier per subject that the game "
                       "never frees, so a long campaign's memory keeps growing (found by Hamweard; about 0.8 MB per game "
                       "year from a 1720 observer save, more with many subjects). The fix frees them where the game "
                       "drops them. Memory only: the game computes the same results",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .live        = true,
        .needs       = kSubjectLeakNeeds,
        .needsVars   = kSubjectLeakVars,
        .needsFields = kSubjectLeakFields,
        .install     = fix_subject_modifier_leak::Install,
        .report      = fix_subject_modifier_leak::Report,
    },
    {
        .key         = "fix_support_independence_crash",
        .description = "The game can crash when a country is annexed (e.g. in a peace deal) while one of its subjects "
                       "has other countries supporting its independence: moving the subject to the annexer reads a "
                       "list the game has just freed (reproduced: tools/test/autotest.sh --scenario). The fix keeps that "
                       "list valid until the game is done with it, then does the refresh the game did in between. "
                       "Drawback: none known; it changes the game only where the unpatched game reads freed memory",
        .cls         = PatchClass::Simulation,
        .defaultOn   = true,
        .bugFix      = true,
        .needs       = kSupportFixNeeds,
        .needsFields = kSupportFixFields,
        .install     = fix_support_independence_crash::Install,
        .report      = fix_support_independence_crash::Report,
    },
    {
        .key         = "tradition_refresh",
        .description = "The monthly army and navy tradition decay no longer forces a full refresh of every country; "
                       "only the modifiers, the one thing that reads the tradition, are recalculated, as the monthly "
                       "update does anyway (EU4Perf). Speed: +13.6% at speed 5 on Linux on top of diplomacy_change_monthly and "
                       "monthly_skip_dead_tags (A/B runs of 2 years). Drawback (the largest of these patches): "
                       "that decay was also an incidental monthly full refresh, and some data is refreshed only there. "
                       "Without it these can be months out of date for quiet countries: loan size, average unrest and "
                       "autonomy (scripted triggers, government reform progress), ships protecting trade and "
                       "privateering, state development, and AI countries' cached opinions of others (what the AI "
                       "weighs a proposal with). They still update whenever anything else refreshes the country",
        .cls         = PatchClass::Simulation,
        .needs       = kTraditionNeeds,
        .needsVars   = kDiplomacyVars,
        .needsFields = kTraditionFields,
        .install     = tradition_refresh::Install,
        .report      = tradition_refresh::Report,
    },
    {
        .key         = "menu_intro",
        .topic       = "startup",
        .description = "Skip the main menu's intro animation (camera hold, panels sliding in, fade-in); only changes it in "
                       "memory, the game files stay untouched",
        // Main-menu presentation only (the three defines are read by CFrontEnd alone).
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kMenuIntroNeeds,
        .needsVars      = kMenuIntroVars,
        .declareOptions = menu_intro::DeclareOptions,
        .install        = menu_intro::Install,
    },
#ifndef _WIN32 // Windows already treats a borderless window the size of the screen as fullscreen
    {
        .key         = "borderless_fullscreen",
        .topic       = "interface",
        .description = "Make the borderless window a fullscreen window (SDL's fullscreen desktop mode), so the taskbar "
                       "is not drawn over the game",
        // The window only.
        .cls       = PatchClass::Local,
        .defaultOn = true,
        .needs     = kBorderlessNeeds,
        .install   = borderless_fullscreen::Install,
    },
#endif
    {
        .key            = "choose_screen",
        .topic          = "interface",
        .description    = "A choice in the game's video settings: the screen the game opens on, instead of always the main one",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kChooseScreenNeeds,
        .needsFields    = kChooseScreenFields,
        .declareOptions = choose_screen::DeclareOptions,
        .install        = choose_screen::Install,
    },
    {
        .key         = "menu_no_restart",
        .topic       = "interface",
        .description = "Exit to menu goes back to the main menu in the same game process, through the game's own "
                       "in-process path, instead of restarting the game",
        // No rule changes: which path the game takes to its main menu.
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .live        = true,
        .needs       = kMenuNoRestartNeeds,
        .needsVars   = kMenuNoRestartVars,
        .needsFields = kMenuNoRestartFields,
        .needsPatch  = "fix_reset_leaks", // each exit would otherwise keep about 18 MB of the old campaign
        .install     = menu_no_restart::Install,
        .switched    = menu_no_restart::Switched,
    },
    {
        .key   = "ui_scale",
        .topic = "interface",
        .description =
            "The interface larger on a 2K or 4K screen: the game's own GUI scale (video settings) set to suit the resolution, "
            "unless another than 1.0 was chosen there",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .needs       = kUiScaleNeeds,
        .needsVars   = kUiScaleVars,
        .needsFields = kUiScaleFields,
        .install     = ui_scale::Install,
    },
    {
        .key   = "sharp_text",
        .topic = "interface",
        .description =
            "Sharp text when the game's GUI scale (video settings) is above 1: letters are drawn from larger copies of the "
            "game's or a mod's fonts instead of being stretched",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .needs       = kSharpTextNeeds,
        .needsFields = kSharpTextFields,
        .install     = sharp_text::Install,
        .report      = sharp_text::Report,
    },
    {
        .key   = "choose_font",
        .topic = "interface",
        .description =
            "A choice in the game's accessibility settings: the typeface of the interface's text, among some that are easier "
            "to read than the game's own and as wide (Noto Serif at first); turns on sharp_text",
        .cls            = PatchClass::Local,
        .defaultOn      = true,
        .needs          = kChooseFontNeeds,
        .needsFields    = kChooseFontFields,
        .needsPatch     = "sharp_text",
        .declareOptions = choose_font::DeclareOptions,
        .install        = choose_font::Install,
    },
    {
        .key   = "sharp_pictures",
        .topic = "interface",
        .description =
            "Clean icons, frames and flags when the game's GUI scale (video settings) is above 1, instead of jagged ones: "
            "changes how the game's or a mod's interface shaders sample pictures",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .needs       = kTallWindowsNeeds,
        .needsFields = kUiScaleFields,
        .install     = sharp_pictures::Install,
    },
    {
        .key   = "tall_windows",
        .topic = "interface",
        .description =
            "Windows with lists use the height of a 2K or 4K screen, those of mods too: the peace window shows about 16 "
            "provinces instead of 5, the Holy Roman Empire's all princes",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .needs       = kTallWindowsNeeds,
        .needsFields = kUiScaleFields,
        .install     = tall_windows::Install,
    },
    {
        .key   = "update_notice",
        .topic = "interface",
        .description =
            "Says with the icon in the main menu (settings_menu) that a newer version of the patch is out, and installs "
            "it when clicked. It is known from the Community Patch mod, if that is enabled; the patch itself never goes "
            "online",
        .cls       = PatchClass::Local,
        .defaultOn = true,
        .needs     = kMenuDialogNeeds,
        .install   = update_notice::Install,
    },
    {
        .key   = "join_settings",
        .topic = "interface",
        .description =
            "When you cannot join a multiplayer game because the host has other multiplayer.* settings of this patch, shows "
            "the host's settings code and offers to take the settings over",
        .cls       = PatchClass::Local,
        .defaultOn = true,
        .live      = true,
        .needs     = kMenuDialogNeeds,
        .install   = join_settings::Install,
    },
    {
        .key         = "settings_menu",
        .topic       = "interface",
        .description = "The patch in the game's menus: an icon and a settings button in the main menu, and a settings row in the "
                       "in-game menu (adds the patch's UI folder to the game; interface and localisation files are outside the "
                       "checksum)",
        .cls         = PatchClass::Local,
        .defaultOn   = true,
        .needs       = kSettingsMenuNeeds,
        .needsVars   = kSettingsMenuVars,
        .needsFields = kSettingsMenuFields,
        .install     = settings_menu::Install,
        .report      = settings_menu::Report,
    },
};

} // namespace

std::span<const PatchDef> AllPatches() {
    return kPatches;
}

} // namespace eu4cp
