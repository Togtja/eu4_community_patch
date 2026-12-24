// clang-format off: each pattern stays on one line, as tools/reverse/winsig.py --check reads them.
// Windows GameBinding rows: each function by a byte pattern that occurs once in eu4.exe's code ("??" = any byte).
//   EU4CP_WINDOWS_FN(id, pattern): the function starts where the pattern matches.
// Patterns for the functions EU4Perf also uses come from its src/SigTable.inc (GPL-3.0), made from the GOG eu4.exe
// 1.37.5 and checked there against the Steam one.
//   EU4CP_WINDOWS_CALL(id, pattern, disp, end): the target of the call whose rel32 is at +disp, the next instruction
//   at +end.
//   EU4CP_WINDOWS_VAR(id, pattern, disp, end): a variable, the address of a rip-relative operand, worked out the same way.
//   EU4CP_WINDOWS_RVA(id, pattern, disp): a variable whose operand at +disp is an offset from the image base.

// --- zip_libdeflate: PhysFS 3.0.1's ZIP archiver ---
// ZIP_read: EU4Perf's Physfs_ZipRead; also slot 0x10 of the ZIP Io template (Bellows' zip_io_read_slot).
EU4CP_WINDOWS_FN(PhysFS_ZIP_read, "40 53 55 57 48 83 EC ?? 48 8B 79 08 49 8B E8 33 DB")
// ZIP_destroy: slot 0x48 of the same template; io->opaque, then finfo->io.
EU4CP_WINDOWS_FN(PhysFS_ZIP_destroy, "48 89 5C 24 10 56 48 83 EC 20 48 8B 59 08 48 8B F1 48 8B 43 08")
// EU4Perf's Physfs_SetErrorCode: the call after PHYSFS_ERR_OUT_OF_MEMORY (2).
EU4CP_WINDOWS_CALL(PHYSFS_setErrorCode, "B9 02 00 00 00 E8 ?? ?? ?? ?? 33 C0 48 8B 8D ?? ?? ?? ?? 48 33 CD E8 ?? ?? ?? ??", 6, 10)

// --- measure ---
// EU4Perf's GameState_HandleDailyTick, GameState_MonthlyUpdate, EU4Application_LoadDatabases, GameStateSaveTask_Run.
EU4CP_WINDOWS_FN(CGameState_HandleDailyTick, "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 0F 29 70 A8 0F 29 78 98 48 8B F1 45 33 F6 44 89 B5 ?? ?? ?? ?? 41 8D 56 39")
EU4CP_WINDOWS_FN(CGameState_MonthlyUpdate, "88 54 24 ?? 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 4C 8B F9 BA FF FF FF FF E8 ?? ?? ?? ??")
EU4CP_WINDOWS_FN(CEU4Application_LoadDatabases, "40 53 56 57 41 54 41 55 41 56 41 57 B8 F0 F5 00 00 E8 ?? ?? ?? ?? 48 2B E0")
EU4CP_WINDOWS_FN(CGameStateSaveTask_Run, "48 89 4C 24 ?? 53 56 57 41 54 41 55 41 56 41 57 48 81 EC ?? ?? ?? ?? 4C 8B F9 48 8B 41 08 45 33 E4")
// CFrontEndState::Show: the only function with just the strings "mainmenu_panel_bottom" and "nudge_button"; calls
// PdxSocialPermissions::AccessInstance, then SetWindowsShown twice around CanContinueGame, as on Linux.
EU4CP_WINDOWS_FN(CFrontEndState_Show, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 40 48 8B F1 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 4E 18")

// --- zip_libdeflate's self-test: PhysFS's public functions (the game's own copies) ---
// PHYSFS_init: setDefaultAllocator inlined; IS_INITIALIZED (4); sets initialized (0x14231D050) to 1.
EU4CP_WINDOWS_FN(PHYSFS_init, "40 56 48 83 EC 20 83 3D ?? ?? ?? ?? 00")
// PHYSFS_deinit: NOT_INITIALIZED (3), then a tail call of doDeinit, which clears initialized.
EU4CP_WINDOWS_FN(PHYSFS_deinit, "48 83 EC 28 83 3D ?? ?? ?? ?? 00 75 ?? B9 03 00 00 00 E8 ?? ?? ?? ?? 33 C0 48 83 C4 28 C3 48 83 C4 28")
// PHYSFS_isInit: returns initialized; a leaf, so not in the unwind table.
EU4CP_WINDOWS_FN(PHYSFS_isInit, "8B 05 ?? ?? ?? ?? C3 CC CC CC CC CC CC CC CC CC 48 83 EC 58")
// PHYSFS_mount: INVALID_ARGUMENT (9) without a dir, then doMount(NULL, dir, mountPoint, append).
EU4CP_WINDOWS_FN(PHYSFS_mount, "48 83 EC 28 48 85 C9 75 ?? B9 09 00 00 00 E8 ?? ?? ?? ?? 33 C0 48 83 C4 28 C3 45 8B C8")
// PHYSFS_openRead: holds Bellows' dir_openread_call; called by VFSOpenFile.
EU4CP_WINDOWS_FN(PHYSFS_openRead, "40 55 48 83 EC 30 48 8D 6C 24 20 48 89 5D 20 48 89 75 28 48 89 7D 30 4C 89 75 38 48 8B 05 ?? ?? ?? ?? 48 33 C5 48 89 45 08 33 FF")
// PHYSFS_readBytes: INVALID_ARGUMENT for a length past the address space, then OPEN_FOR_WRITING (15).
EU4CP_WINDOWS_FN(PHYSFS_readBytes, "40 53 56 41 56 48 83 EC 20 48 B8 FF FF FF FF FF FF FF 7F")
// PHYSFS_close: stateLock, then closeHandleInOpenList of the read list, then of the write list.
EU4CP_WINDOWS_FN(PHYSFS_close, "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B D7")
// PHYSFS_enumerateFiles: allocates 8 bytes (OUT_OF_MEMORY), then PHYSFS_enumerate with its callback.
EU4CP_WINDOWS_FN(PHYSFS_enumerateFiles, "40 53 48 83 EC 30 48 8B D9 0F 57 C0")
// PHYSFS_freeList: frees each entry up to the null, then the list.
EU4CP_WINDOWS_FN(PHYSFS_freeList, "48 85 C9 74 ?? 57 48 83 EC 20 48 8B 01")
// PHYSFS_stat: both arguments (9), then the path on the stack below 256 bytes; called by EnumerateFilesRecursive.
EU4CP_WINDOWS_FN(PHYSFS_stat, "40 55 41 56 41 57 48 83 EC 30 48 8D 6C 24 20 48 89 5D 30 48 89 75 38 48 89 7D 40 48 8B 05 ?? ?? ?? ?? 48 33 C5")

// --- modifiers_fast ---
// CModifier::operator+= (EU4Perf's Modifier_AddAssign; Bellows' modifier_merge). Its code here grows the element
// array inline: operator new[], then slot 2 of the array's vtable, then the new data and capacity.
EU4CP_WINDOWS_FN(CModifier_AddAssign, "40 55 41 55 48 83 EC 48 4C 63 4A 64 45 33 C0 4C 89 7C 24 20 4C 8B EA 45 33 FF 44 89 44 24 60 4C 89 4C 24 68 48 8B E9 4D 85 C9 0F 8E ?? ?? ?? ?? 48 89 7C 24 38 4D 8D 50 FF 48 89 5C 24 70 48 89 74 24 40 4C 89 64 24 30 4C 89 74 24 28 0F 1F 00 41 80 7D 10 00")
// Its two calls: _Added's reallocating insert (MSVC's _Emplace_reallocate(vector, where, value)), and the game's
// operator new[] (EU4Perf's Operator_NewArray).
EU4CP_WINDOWS_CALL(CModifier_AddedGrowInsert, "4C 8D 44 24 60 E8 ?? ?? ?? ?? 48 8B C5 48 83 C4 48 41 5D 5D C3 CC CC CC CC 48 89 5C 24 10", 6, 10)
EU4CP_WINDOWS_CALL(Game_OperatorNewArray, "E8 ?? ?? ?? ?? 48 63 55 64 4C 8B F0 4C 8B 45 58 48 85 D2 7E ?? 48 8D 48 04 4C 2B C0 0F 1F 00", 1, 5)
// CCountryCachedData::GetModifiers (EU4Perf's CountryCachedData_GetModifiers; Bellows' country_modifiers_read).
EU4CP_WINDOWS_FN(CCountryCachedData_GetModifiers, "48 89 5C 24 10 48 89 7C 24 18 55 48 8D 6C 24 B0")
// ~CModifier (EU4Perf's Modifier_Dtor, Bellows' modifier_destroy): the owned list at +0xA8, the elements, _Added,
// the name. Its second instruction group sets the element array's vtable.
EU4CP_WINDOWS_FN(CModifier_Destruct, "40 53 48 83 EC 20 48 8B D9 48 81 C1 A8 00 00 00 E8 ?? ?? ?? ?? 48 8B 4B 58")
EU4CP_WINDOWS_FN(CModifier_Destructor, "40 53 48 83 EC 20 48 8B D9 48 81 C1 A8 00 00 00 E8 ?? ?? ?? ?? 48 8B 4B 58")
EU4CP_WINDOWS_VAR(CModifier_ElementsVtable, "40 53 48 83 EC 20 48 8B D9 48 81 C1 A8 00 00 00 E8 ?? ?? ?? ?? 48 8B 4B 58 48 8D 05 ?? ?? ?? ??", 28, 32)
// CModifier::Clear (Bellows' modifier_clear): count 0, a dense list sized again to 0x287 elements of
// _MODIFIER_NONE_, _Added and the owned list emptied.
EU4CP_WINDOWS_FN(CModifier_Clear, "40 53 48 83 EC 20 33 C0 48 8B D9 89 41 64")
// CModifier::_Definitions: the table CModifier::GetValue reads (EU4Perf's ModifierDefs_pData).
EU4CP_WINDOWS_VAR(CModifier_Definitions, "48 8B 05 ?? ?? ?? ?? 48 C1 E1 05 48 8B 4C 01 40 48 85 C9 74 1A", 3, 7)
// CUnit::GetTotalNumOfCannons (EU4Perf's Unit_GetTotalNumOfCannons; Bellows' cannon_count): builds each ship's list
// itself (GetAllModifiers is inlined); its += of the country's cached modifiers is the call at +0x100.
EU4CP_WINDOWS_FN(CUnit_GetTotalNumOfCannons, "48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D8 48 81 EC 28 01 00 00 33 F6")

// --- autotest: save_as ---
// EU4SaveGameHelper::HandleLocalSave(CString, 4 bools, const vector<CString>&): copies LocalSavePreset, moves the name
// in, sets the four bools, saves, then the in-game menu step, as on Linux.
EU4CP_WINDOWS_FN(EU4SaveGameHelper_HandleLocalSave, "48 89 5C 24 10 48 89 74 24 18 48 89 4C 24 08 55 57 41 56 48 8B EC 48 83 EC 70 41 0F B6 F9")

// --- session tracking (src/core/Runtime.cpp) ---
// CInGameIdler::CInGameIdler: the function that stores the idler vtable 0x141CA1088 (Tongs' game session).
EU4CP_WINDOWS_FN(CInGameIdler_Ctor, "48 8B C4 48 89 58 18 48 89 50 10 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 78 FC FF FF")

// --- autotest ---
// CInGameIdler::Idle and CFrontEnd::Idle: slot +0x20 of their vtables (0x141CA1088, Tongs' game session; 0x141D43318,
// Hamweard's frontend tick slot), after MSVC's single destructor slot (Linux: +0x28 after its two).
EU4CP_WINDOWS_FN(CInGameIdler_Idle, "48 8B C4 88 50 10 55 53 56 57 41 54")
EU4CP_WINDOWS_FN(CFrontEnd_Idle, "48 8B C4 48 89 58 10 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 08 FD FF FF")
// Tongs' toggle_pause: TogglePauseCommon(idler, bool), the game speed at idler + 0x408 as on Linux.
EU4CP_WINDOWS_FN(CInGameIdler_TogglePauseCommon, "48 89 5C 24 10 55 56 57 48 83 EC 50 0F B6 EA")
// SetGamespeed: clamps to 0..4 and stores it at game state + 0x1E08 (Tongs' speed_of_root).
EU4CP_WINDOWS_FN(CGameState_SetGamespeed, "48 81 EC 88 00 00 00 41 B8 04 00 00 00")
// Tongs' is_paused: the pause byte +0x48, then multiplayer and the pause requests, as Linux's IsActuallyPaused.
EU4CP_WINDOWS_FN(CGameSpeed_IsActuallyPaused, "40 53 48 83 EC 20 80 79 48 00 48 8B D9 74 ?? 33 C0")
// CShutdownClientCommand::Execute (Linux's shape: not in multiplayer -> DoQuitNextUpdate, inlined here as
// movb $1, 0x83(app)): CCurrentGameState::_pInstance, then pApplicationInstance.
EU4CP_WINDOWS_VAR(CCurrentGameState_pInstance, "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 8B 88 00 1E 00 00 48 8B 01 FF 90 80 00 00 00 80 78 54 00 75 14 80 78 55 00 75 0E 48 8B 05 ?? ?? ?? ?? C6 80 83 00 00 00 01", 7, 11)
EU4CP_WINDOWS_VAR(pApplicationInstance, "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 8B 88 00 1E 00 00 48 8B 01 FF 90 80 00 00 00 80 78 54 00 75 14 80 78 55 00 75 0E 48 8B 05 ?? ?? ?? ?? C6 80 83 00 00 00 01", 42, 46)
// --- trigger_ranks: from the STriggerNode(const CTrigger*) constructor's shape and EU4Perf's startup_triggers notes.
// InitGame: uses "Used RAM Map before Loading Databases" and "CREATING_CHKSUM"; OptimizeTriggers is inlined in it (the
// two rank loops after CTriggerOptimizer::GetInstance, 0x140b99b30).
EU4CP_WINDOWS_FN(CEU4Application_InitGame, "48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 30 E3 FF FF")
EU4CP_WINDOWS_FN(CTriggerOptimizer_GetProfileGuidedRank, "48 89 5C 24 08 48 89 74 24 10 57 48 81 EC 80 00 00 00 48 8B F1 48 8D 4C 24 30")
EU4CP_WINDOWS_FN(STriggerNode_FromTrigger, "48 89 4C 24 08 53 55 56 57 41 56 48 83 EC 30 48 8B DA 4C 8B F1 8B 42 50")
// ~STriggerNode: the children set's buckets (+0x20), its nodes, its sentinel (+0x10).
EU4CP_WINDOWS_FN(STriggerNode_ChildSetDestruct, "40 53 48 83 EC 20 48 8B D9 48 83 C1 20 E8 ?? ?? ?? ?? 48 8B 53 10")
// ReadProfile's insert: (map, pair<iterator, bool>* out, const STriggerNode& key); copies the key into a 0x60 node.
EU4CP_WINDOWS_FN(TriggerProfile_TryEmplace, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 40 49 8B D8 48 8B F2 48 8B E9 4D 8B 58 10")
// --- music_parallel: EU4Perf's LoadAssetsAudio, AudioMusicOpen and Ret_AudioMusicCreate_Open patterns.
EU4CP_WINDOWS_FN(NAssetFactoryAudio_LoadAssetsAudio, "48 89 5C 24 ?? 4C 89 4C 24 ?? 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 44 0F B6 F2 48 8B F1 0F 57 C0")
EU4CP_WINDOWS_FN(AudioMusicOpen, "48 89 5C 24 ?? 48 89 74 24 ?? 55 57 41 54 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 0F B6 DA 48 8B F1 B9 50 03 00 00")
// AudioMusicCreate (ctx, desc): the function holding that call site.
EU4CP_WINDOWS_FN(AudioMusicCreate, "4C 8B DC 55 41 55 48 83 EC 78 33 C0")
// After its AudioMusicOpen call: if the file is not null, ov_clear(file), then operator delete(file, 0x350).
EU4CP_WINDOWS_CALL(AudioMusic_ovClear, "E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 15 48 8B C8 E8 ?? ?? ?? ?? BA 50 03 00 00 48 8B CF E8 ?? ?? ?? ??", 17, 21)
EU4CP_WINDOWS_CALL(Game_OperatorDeleteSized, "E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 15 48 8B C8 E8 ?? ?? ?? ?? BA 50 03 00 00 48 8B CF E8 ?? ?? ?? ??", 30, 34)
// --- save_compress: EU4Perf's GameStateSaveTask_Run (above), Zip_AddFile and Zip_WriteDeflateCompressed patterns.
EU4CP_WINDOWS_FN(CZipArchive_AddFile, "48 89 5C 24 ?? 48 89 74 24 ?? 48 89 7C 24 ?? 55 41 54 41 55 41 56 41 57 48 8B EC 48 81 EC ?? ?? ?? ?? 41 8B F1 49 8B F8 4C 8B F2")
EU4CP_WINDOWS_FN(CZipArchive_WriteDeflateCompressed, "48 8B C4 48 89 58 10 48 89 68 18 48 89 70 20 48 89 48 08 57 41 54 41 55 41 56 41 57 48 81 EC ?? ?? ?? ?? 33 DB C7 44 24 ?? 58 00 00 00")
// zlib 1.2.8 (its banners). deflateInit2_, deflate, deflateEnd: WriteDeflateCompressed's calls; inflateInit2_ (the
// "1" and 0x58 checks, a 0x1be8 inflate_state), inflate, inflateEnd: CZipArchive's reader's (0x141532be0). No
// zlibVersion, deflateSetDictionary or crc32 (the CRC is inlined).
EU4CP_WINDOWS_FN(zlib_deflateInit2_, "40 53 56 41 54 41 55 41 57 48 83 EC 20 48 8B 84 24 80 00 00 00")
EU4CP_WINDOWS_FN(zlib_deflate, "40 53 57 41 56 48 83 EC 20 44 8B F2")
EU4CP_WINDOWS_FN(zlib_deflateEnd, "48 89 5C 24 08 57 48 83 EC 20 48 8B D9 48 85 C9 0F 84 ?? ?? ?? ?? 48 8B 51 28")
EU4CP_WINDOWS_FN(zlib_inflateInit2_, "40 53 57 48 83 EC 28 8B FA 48 8B D9")
EU4CP_WINDOWS_FN(zlib_inflate, "89 54 24 10 53 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 58 44 8B F2")
EU4CP_WINDOWS_FN(zlib_inflateEnd, "40 53 48 83 EC 20 48 8B D9 48 85 C9 74 ?? 48 8B 51 28")
// --- menu_intro. NDefines::LoadDefines(const char*, bool): registers each define's address with its name (the lea of
// the variable, then of the name, then the entry); the three NFrontend floats by their entries in its frame.
EU4CP_WINDOWS_FN(NDefines_LoadDefines, "88 54 24 10 48 89 4C 24 08 B8 38 5E 02 00")
EU4CP_WINDOWS_VAR(NFrontend_TIME_FROZEN, "4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8C 24 88 6D 01 00", 3, 7)
EU4CP_WINDOWS_VAR(NFrontend_GUI_START_MOVE_TIME, "4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8C 24 E8 6D 01 00", 3, 7)
EU4CP_WINDOWS_VAR(NFrontend_FADE_IN_DONE_TIME, "4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 8C 24 D8 6D 01 00", 3, 7)
// --- speed5_frame_interval. CGameState::RenderFrameIfNeeded(force, where, line): EU4Perf's RenderIntervalTable
// (the table, in .rdata here: mulss [r13 + speed*4 + table], r13 the image base), the speed at CGameState+0x1e08.
EU4CP_WINDOWS_RVA(gGameSpeedRenderInterval, "F3 41 0F 59 B4 85 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8B 01 FF 50 28", 6)
// SDL 2 (linked in; called through its dynamic API table): SDL_PeepEvents ("The event system has been shut down" when
// the queue is off), SDL_PumpEvents (video PumpEvents at +0x168, joysticks, pending signals; inlined before
// SDL_WaitEventTimeout's SDL_PeepEvents).
EU4CP_WINDOWS_FN(SDL_PumpEvents, "48 83 EC 28 E8 ?? ?? ?? ?? 48 85 C0 74 09 48 8B C8 FF 90 68 01 00 00")
EU4CP_WINDOWS_FN(SDL_PeepEvents, "40 53 55 41 55 41 57 48 83 EC 68 8B 05 ?? ?? ?? ?? 45 8B E9")
EU4CP_WINDOWS_FN(CGameState_RenderFrameIfNeeded, "48 8B C4 48 89 58 10 4C 89 40 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 B0")
// --- fix_support_independence_crash. CDependency::OnDisable(bool, bool): its supporters loop refreshes the supporter
// ("relation.cpp:1247") and the subject (":1248") with CCountry::RefreshKnowledge, then updates both countries' casus
// bellis (CCountryCasusBellis::UpdateCasusBellis on country+0x23c8, the forwarder inlined) and diplomatic relations
// (CCountryCachedData::CalcDiploRelations on country+0x28c0); all four by those calls.
EU4CP_WINDOWS_FN(CDependency_OnDisable, "48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 88 54 24 10 55 41 54 41 55 41 56 41 57 48 8D AC 24 40 FF FF FF")
EU4CP_WINDOWS_FN(CCountry_RefreshKnowledge, "48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 10 FE FF FF 48 81 EC F0 02 00 00 0F 29 B4 24 E0 02 00 00")
EU4CP_WINDOWS_FN(CCountryCachedData_CalcDiploRelations, "48 89 5C 24 18 56 57 41 56 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 33 FF")
EU4CP_WINDOWS_FN(CCountryCasusBellis_UpdateCasusBellis, "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 40 49 8B F8")
// --- autotest scenario (support_annex). The country database (OnDisable's start reads it, and +0x118, the countries);
// CCountry::Annex (it passes the string "CCountry::Annex"); CSupportIndependenceAction::ExecuteDerived (slot 9 of the
// vtable, it passes "SUPPORTINDEPENDENCEACCEPT"); the vtable from one of the inlined constructors (type 0x165).
EU4CP_WINDOWS_VAR(CCountryDataBase_pInstance, "48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 88 54 24 10 55 41 54 41 55 41 56 41 57 48 8D AC 24 40 FF FF FF 48 81 EC C0 01 00 00 45 0F B6 E0 44 0F B6 FA 4C 8B F1 4C 8B 15 ?? ?? ?? ?? 4D 8B 8A 18 01 00 00", 57, 61)
EU4CP_WINDOWS_VAR(CSupportIndependenceAction_Vtable, "C7 44 24 38 65 01 00 00 4C 89 65 87 4C 89 65 8F 4C 8B 6F 08 4C 89 6D 97 89 5D 9F 89 5D A3 C7 45 A7 FF FF FF FF 33 F6 89 75 AB 66 C7 45 AF 01 00 89 75 B3 48 8D 05 ?? ?? ?? ??", 54, 58)
EU4CP_WINDOWS_FN(CCountry_Annex, "48 89 5C 24 20 44 88 44 24 18 48 89 54 24 10 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 40 FE FF FF")
EU4CP_WINDOWS_FN(CSupportIndependenceAction_ExecuteDerived, "48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 98 48 81 EC 68 01 00 00 4C 8B E1 48 8B 1D ?? ?? ?? ?? 80 BB 66 1E 00 00 07")

// --- save_numbers ---
// Names from eu4.pdb (tools/reverse/winpdb.py). EU4Perf's Writer_* and Lexer_* for all but the first four.
EU4CP_WINDOWS_FN(CWriter_WriteToken, "40 55 53 56 57 41 54 41 56 41 57 48 8D 6C 24 D9 48 81 EC E0 00 00 00 48 8B DA")
EU4CP_WINDOWS_FN(CToken_CtorFixed, "40 53 48 83 EC 30 C7 01 0D 00 00 00")
EU4CP_WINDOWS_FN(CWriter_Ctor, "48 8D 05 ?? ?? ?? ?? C7 41 08 00 00 00 00")
EU4CP_WINDOWS_FN(CWriter_WriteSpace, "48 89 5C 24 18 57 48 83 EC 20 48 8B D9 48 8B 49 10")
EU4CP_WINDOWS_FN(CWriter_WriteFixed, "40 53 48 81 EC ?? ?? ?? ?? 44 8B 02 B8 D3 4D 62 10 41 F7 E8 48 8B D9")
EU4CP_WINDOWS_CALL(CWriter_WriteShorts, "E8 ?? ?? ?? ?? 4D 8D 87 AA 10 00 00 BA D8 2D 00 00 48 8B CE", 1, 5)
EU4CP_WINDOWS_CALL(CWriter_WriteLabel, "E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B 73 08 48 8B 1B 48 3B DE 74 46 44 0F BF 03 48 8D 15 ?? ?? ?? ??", 1, 5)
EU4CP_WINDOWS_CALL(CWriter_WriteStartList, "E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B 73 08 48 8B 1B 48 3B DE 74 46 44 0F BF 03 48 8D 15 ?? ?? ?? ??", 1, 5)
EU4CP_WINDOWS_CALL(CWriter_WriteIndent, "E8 ?? ?? ?? ?? 48 8B 73 08 48 8B 1B 48 3B DE 74 46 44 0F BF 03 48 8D 15 ?? ?? ?? ??", 1, 5)
EU4CP_WINDOWS_CALL(CWriter_WriteNewLine, "EB B5 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B B4 24 ?? ?? ?? ??", 6, 10)
EU4CP_WINDOWS_CALL(CWriter_WriteEndList, "48 83 C3 02 EB B5 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B B4 24 ?? ?? ?? ??", 18, 22)
EU4CP_WINDOWS_VAR(CLexer_nBase, "3B 05 ?? ?? ?? ?? 7E 71 3B 05 ?? ?? ?? ?? 7D 69 B8 17 00 00 00", 2, 6)
EU4CP_WINDOWS_VAR(CLexer_nUsedLookupIndicies, "3B 05 ?? ?? ?? ?? 7D 69 B8 17 00 00 00 66 89 45 ?? 48 8B 49 10", 2, 6)
// --- fix_subject_modifier_leak. ~CCountryModifiers (Hamweard's country_modifiers_destroy): destroys the members from
// the last; the subjects' vector at +0x6440 goes through the shared vector-of-pointers destructor, its elements are
// not freed. CStaticModifier(const CStaticModifier&): the base's copy, then the lea that stores the vftable.
EU4CP_WINDOWS_FN(CCountryModifiers_Destructor, "40 53 48 83 EC 20 48 8B D9 48 81 C1 78 6C 00 00")
EU4CP_WINDOWS_VAR(CStaticModifier_vtable, "48 89 5C 24 10 48 89 4C 24 08 57 48 83 EC 20 48 8B DA 48 8B F9 E8 ?? ?? ?? ?? 90 48 8D 05 ?? ?? ?? ?? 48 89 07 0F B6 83 50 01 00 00", 30, 34)
// --- settings_menu (names from eu4.pdb). VFSInit: PHYSFS_init, then (inlined VFSMountBaseDir) PHYSFS_getBaseDir,
// MountDirAsHighestPrio, RefreshMountedList, as its last step. CCheckBox::SetCheckedWithoutNotify and IsDown are
// inlined here: the patch writes the state (CCheckBox_State) and calls ActivateCurrentState itself.
EU4CP_WINDOWS_FN(MountGameVFS, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 20 44 88 44 24 18 55 48 8D AC 24 40 FE FF FF")
EU4CP_WINDOWS_FN(VFSInit, "48 89 5C 24 08 48 89 74 24 10 44 88 44 24 18 55 57 41 56 48 8D 6C 24 C0")
EU4CP_WINDOWS_FN(CAchievementsManager_SetValidated, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 0F B6 FA")
EU4CP_WINDOWS_FN(PdxLocalizeAndReplace, "44 89 4C 24 20 4C 89 44 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 30")
EU4CP_WINDOWS_FN(CSettingsScreen_SetupGamePane, "48 89 5C 24 08 48 89 74 24 10 57 48 81 EC 80 00 00 00 48 8B F9")
EU4CP_WINDOWS_FN(CFixedWindow_AttachObject, "48 89 5C 24 08 48 89 74 24 10 4C 89 44 24 18 57 48 83 EC 20 48 8B D9")
EU4CP_WINDOWS_FN(CGui_AddGuiObject, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 54 24 10")
EU4CP_WINDOWS_FN(CFixedWindow_GetCheckbox, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 40 48 8B F2 48 8B F9 48 81 C1 18 08 00 00")
EU4CP_WINDOWS_FN(CCheckBox_ActivateCurrentState, "40 53 48 83 EC 30 80 B9 12 02 00 00 00 48 8B D9 75 ?? 48 8B 89 10 01 00 00")
EU4CP_WINDOWS_FN(CEU3Dialog_Ctor, "48 89 5C 24 18 48 89 4C 24 08 55 56 57 48 83 EC 20 49 8B F1")
EU4CP_WINDOWS_FN(CEU3Idler_AddUpdateable, "48 89 74 24 10 57 48 83 EC 20 48 8B FA 48 8B F1 48 85 D2")
// CGui::_pGui: read in CInGameIdler::Render, then its +0x130 and that object's vtable +0xa0.
EU4CP_WINDOWS_VAR(CGui_pGui, "48 8B 05 ?? ?? ?? ?? 48 8B 88 30 01 00 00 48 85 C9 74 ?? 48 8B 01 FF 90 A0 00 00 00 48 8B D0 48 8D 8D D0 00 00 00", 3, 7)
// --- autotest ui steps (UiDriver.cpp; names from eu4.pdb). CGui::FindObject is inlined here: the driver walks
// CGui's object list itself. GetButton(const char*) is a strlen, then a jump to GetButton(const char*, int).
EU4CP_WINDOWS_FN(CFixedWindow_GetFixedWindow, "48 89 5C 24 10 48 89 74 24 18 55 57 41 54 41 56 41 57 48 8D 6C 24 D0 48 81 EC 30 01 00 00 45 0F B6 F8 48 8B FA 48 8B F1")
EU4CP_WINDOWS_FN(CFixedWindow_GetButton, "49 C7 C0 FF FF FF FF 66 0F 1F 84 00 00 00 00 00 49 FF C0 42 80 3C 02 00 75 ?? E9 ?? ?? ?? ?? CC 48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 60 41 8B E8")
EU4CP_WINDOWS_FN(CFixedWindow_GetEditBox, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 60 48 8B DA 48 8B F1 48 81 C1 D8 07 00 00")
EU4CP_WINDOWS_FN(CFixedWindow_GetGuiObject, "48 89 5C 24 10 57 48 83 EC 20 48 83 7A 18 10")
EU4CP_WINDOWS_FN(CButton_PressDown, "40 57 48 83 EC 20 48 8B 01 48 8B F9 FF 90 58 02 00 00")
EU4CP_WINDOWS_FN(CButton_Release, "48 89 5C 24 20 56 57 41 57 48 83 EC 40")
EU4CP_WINDOWS_FN(CButton_IsDisabled, "48 83 EC 28 48 8B 01 FF 90 58 02 00 00")
EU4CP_WINDOWS_FN(CTextBuffer_SetString, "48 89 5C 24 10 57 48 83 EC 20 48 8B DA 48 8B F9 48 83 C1 30")
EU4CP_WINDOWS_FN(CEditBox_UpdateEditSprite, "48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC B0 00 00 00")
EU4CP_WINDOWS_FN(CTextBuffer_MoveToHome, "40 53 48 83 EC 20 48 8B 01 48 8B D9 FF 90 08 01 00 00")
EU4CP_WINDOWS_FN(CTextBuffer_SelectToEnd,
                 "40 53 48 83 EC 20 48 8B 01 48 8B D9 FF 90 68 01 00 00 84 C0 75 ?? 8B 43 54 89 83 92 00 00 00 48 8B 03 48 8B CB FF 90 F0 01 "
                 "00 00")
// --- autotest multiplayer runs (role = host or guest; names from eu4.pdb). Not here: DoJoinDirect(address, password),
// whose log reads a Linux offset. CSession::Connect is 19 bytes (the session's server, then a jump through its vtable):
// SafetyHook moves its first two instructions only.
EU4CP_WINDOWS_FN(CSession_Connect, "48 8B 49 58 4D 8B C8 0F 28 D1 33 D2 48 8B 01 48 FF 60 10")
EU4CP_WINDOWS_FN(CFrontendMultiplayerView_OnSessionChange, "48 89 5C 24 10 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC 00 01 00 00 4C 8B F1")
EU4CP_WINDOWS_FN(CClientWentOOSCommand_Execute, "48 89 5C 24 08 57 48 83 EC 30 48 8B 05 ?? ?? ?? ?? 48 8B F9")
EU4CP_WINDOWS_FN(CCheckSyncResponseCommand_Execute, "48 89 5C 24 10 48 89 74 24 18 55 57 41 56 48 8D 6C 24 80 48 81 EC 80 01 00 00 48 8B F9")
EU4CP_WINDOWS_FN(CNakamaClientListener_onConnect, "40 53 48 83 EC 30 48 8B D9 C7 44 24 28 C5 02 00 00")
EU4CP_WINDOWS_FN(CMatchmakingGuiServerItem_SetServer, "48 89 5C 24 10 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9 48 81 EC D0 00 00 00 4C 8B F9")
EU4CP_WINDOWS_FN(CMatchmakingGuiServerItem_Select, "48 8D 91 30 02 00 00 48 8B 89 E0 03 00 00 E9 ?? ?? ?? ?? CC")
EU4CP_WINDOWS_FN(CalcChecksums, "48 89 54 24 10 48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 28 EE FF FF")
EU4CP_WINDOWS_FN(CDailyTickCommand_Execute, "48 8B C4 48 89 58 08 48 89 68 18 48 89 70 20 57 48 83 EC 40")
EU4CP_WINDOWS_FN(COOSHandler_MakeSyncCheck, "48 89 5C 24 20 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 60 FF FF FF 48 81 EC A0 01 00 00 4C 8B FA")
EU4CP_WINDOWS_FN(COOSHandler_WeWentOOS, "48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 70 FC FF FF 48 81 EC 90 04 00 00 48 8B F2")
// CBasicChecksum's vftable, from MakeSyncCheck's array of 0x8c (140) parts: each {vftable, 0x165, sum 0}, 0x18 bytes.
EU4CP_WINDOWS_VAR(CBasicChecksum_vtable, "4C 8D 1D ?? ?? ?? ?? 48 8D 14 C8 B9 8C 00 00 00 48 2B CF 74 ?? 33 C0", 3, 7)
// --- autotest desync (desync_after): CCountryDataBase::GetTag(const char*, bool) returns its CCountryTag through a
// hidden pointer (rdx), the name and flag in r8 and r9.
EU4CP_WINDOWS_FN(CCountryDataBase_GetTag, "40 55 56 57 41 54 48 83 EC 28 48 8B FA")
// --- menu_no_restart (names from eu4.pdb). CInGameIdler::Idle's Exit to Menu: NiceMultiplayerExit, HandleIronmanSave,
// then CApplication::Restart(app, {"-skiplauncher"}), which only sets app+0x83/0x84; there the patch runs the steps of
// the Linux build's in-process exit instead. UpdateTI and RenderLoadScreenIfAllowed are only called.
EU4CP_WINDOWS_FN(CApplication_Restart, "66 C7 81 83 00 00 00 01 01 48 81 C1 88 00 00 00")
EU4CP_WINDOWS_FN(CEU3Idler_UpdateTI, "48 8B 81 28 03 00 00 66 C7 81 32 03 00 00 01 01 48 8B 90 60 03 00 00 48 85 D2 74 ?? C6 82 A0 25 00 00 01 E9 ?? ?? ?? ?? CC")
EU4CP_WINDOWS_FN(CInGameIdler_SendSessionOverTelemetryEvent, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 70 48 8B F1 48 8B 1D ?? ?? ?? ?? 45 33 C9")
EU4CP_WINDOWS_FN(CInGameIdler_HideViews, "48 89 5C 24 10 57 48 83 EC 20 48 8B F9 33 DB")
EU4CP_WINDOWS_FN(CAlertManager_Destructor, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 40 48 8B D9 45 33 FF")
EU4CP_WINDOWS_FN(EU4MusicStop, "48 8B 05 ?? ?? ?? ?? 45 33 C0 48 8B 88 48 03 00 00")
EU4CP_WINDOWS_FN(NBusyCursor_SetBusy, "40 53 48 83 EC 20 0F B6 D9 E8 ?? ?? ?? ?? 4C 8B C0")
EU4CP_WINDOWS_FN(CreateLoadScreen, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 41 56 41 57 48 8B EC 48 83 EC 60 41 0F B6 F0")
EU4CP_WINDOWS_FN(ShowLoadscreenWindow, "48 83 EC 48 48 8B 0D ?? ?? ?? ?? 48 85 C9")
EU4CP_WINDOWS_FN(CEU4Application_RenderLoadScreenIfAllowed, "48 8B 89 50 03 00 00 E9 ?? ?? ?? ?? CC")
EU4CP_WINDOWS_FN(CCurrentGameState_SetGameStarted, "48 89 5C 24 08 57 48 83 EC 40 4C 8B C1")
EU4CP_WINDOWS_FN(CGameState_IsRandomNewWorld, "48 8B 81 60 22 00 00 8B 80 B0 00 00 00")
EU4CP_WINDOWS_FN(CGameState_SetRandomNewWorld, "48 89 5C 24 08 48 89 6C 24 10 56 57 41 56 48 83 EC 60 44 0F B6 F2")
EU4CP_WINDOWS_FN(CMapRandomize_SetSeed, "48 89 5C 24 10 57 48 83 EC 20 80 3D ?? ?? ?? ?? 00 8B FA")
EU4CP_WINDOWS_FN(CMapRandomize_Restore, "48 89 5C 24 20 88 54 24 10 55 56 57 41 54")
EU4CP_WINDOWS_FN(CGameState_UpdateUsedProvinces, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8D B9 90 1C 00 00")
EU4CP_WINDOWS_FN(CInGameIdler_ResetGamestate, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8D 6C 24 B0 48 81 EC 50 01 00 00 0F B6 FA")
EU4CP_WINDOWS_FN(CFrontEnd_Ctor, "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 48 89 48 08 55 41 54 41 55 41 56 41 57 48 8D 68 A1")
EU4CP_WINDOWS_FN(CApplication_SetIdler, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B DA C6 41 48 01")
EU4CP_WINDOWS_FN(CEU3Minimap_RemoveLines, "40 53 48 83 EC 20 48 8B D9 48 8B 89 48 02 00 00 48 85 C9")
// CGui::HandleMouseEvent makes the main button menu when the pointer is null (new 0xe0).
EU4CP_WINDOWS_VAR(CButtonMenu_pMainButtonMenu, "48 8B 05 ?? ?? ?? ?? 48 85 C0 75 1F B9 E0 00 00 00 E8 ?? ?? ?? ?? 48 89 44 24 60 48 8B C8 E8", 3, 7)
// --- autotest exit to menu (menu_after): CInGameIdler::EndGame sets the idler's exit flag (+0x12d9) Idle's Exit to
// Menu tests; g_bContinue, read and cleared in the main menu (as -continuelastsave sets it).
EU4CP_WINDOWS_FN(CInGameIdler_EndGame, "C6 81 D9 12 00 00 01 C3 CC")
EU4CP_WINDOWS_VAR(g_bContinue, "80 3D ?? ?? ?? ?? 00 48 8B D9 74 11 C6 05 ?? ?? ?? ?? 00", 2, 7)
// --- menu_no_restart's fixes (names from eu4.pdb). The AI strength caches: CGameState::DailyUpdateAI's inlined
// ClearCaches locks the mutex, walks the list (size, data) and clears each cache's maps at +0x8, +0x48, +0x88.
EU4CP_WINDOWS_VAR(StrengthCache_Mutex, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 3, 7)
EU4CP_WINDOWS_CALL(Game_MtxLock, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 8, 12)
EU4CP_WINDOWS_VAR(StrengthCache_ListSize, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 23, 27)
EU4CP_WINDOWS_VAR(StrengthCache_ListData, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 30, 34)
EU4CP_WINDOWS_CALL(StrengthCache_ClearUnits, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 55, 59)
EU4CP_WINDOWS_CALL(StrengthCache_ClearProvinces, "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 48 63 05 ?? ?? ?? ?? 48 8B 35 ?? ?? ?? ?? 4C 8D 34 C6 49 3B F6 74 ?? 0F 1F 40 00 48 8B 3E 48 8D 4F 08 E8 ?? ?? ?? ?? 48 8D 4F 48 E8 ?? ?? ?? ??", 64, 68)
EU4CP_WINDOWS_FN(Game_MtxUnlock, "48 83 EC 28 83 69 4C 01 75 ?? 83 49 48 FF")
// The world reset, the console, the achievements and the Continue save. UpdateMultiplayerButton is inlined into
// CFrontEndState::Update, whose GetMultiplayerAvailability call returns at +0x50.
EU4CP_WINDOWS_FN(CEU4Application_ResetGame, "48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 80 FE FF FF 48 81 EC 80 02 00 00 44 0F B6 EA")
EU4CP_WINDOWS_FN(CConsoleCmdManager_Execute, "48 89 5C 24 10 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D0 48 81 EC 30 01 00 00 49 8B F0")
EU4CP_WINDOWS_FN(CAchievementsManager_AccessInstance, "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? B9 A8 00 00 00")
EU4CP_WINDOWS_FN(CEU4Application_SetNewContinueSave, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D8 48 81 EC 28 01 00 00 48 8B DA")
EU4CP_WINDOWS_FN(CEU4Application_FindContinueSave, "4C 8B DC 53 48 83 EC 70 48 8B D9 49 89 4B 08")
EU4CP_WINDOWS_FN(CSaveHeaderInfo_Clear, "48 89 5C 24 10 48 89 74 24 18 55 57 41 56 48 8D 6C 24 B9 48 81 EC A0 00 00 00 48 8B F9")
EU4CP_WINDOWS_FN(NDialog_ShowConfirm, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 50 49 8B D9 41 0F B6 F0")
EU4CP_WINDOWS_FN(CFrontEndView_GetMultiplayerAvailability, "48 89 5C 24 10 57 48 83 EC 20 48 8B 41 08 48 8B 88 28 03 00 00 0F B6 B9 28 03 00 00")
EU4CP_WINDOWS_FN(CFrontEndState_MultiPlayer, "48 83 EC 28 80 3D ?? ?? ?? ?? 00 75 ?? 48 8B 05 ?? ?? ?? ?? 48 8B 90 48 03 00 00")
EU4CP_WINDOWS_FN(CFrontEndState_UpdateMultiplayerButton, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 56 41 57 48 8B EC 48 83 EC 40 4C 8B F1")
// The switches only the console or a tutorial sets, the multiplayer guard, the save -continuelastsave named.
EU4CP_WINDOWS_VAR(g_bBlockMultiplayer, "80 3D ?? ?? ?? ?? 00 74 10 B8", 2, 7)
EU4CP_WINDOWS_VAR(g_bInfiniteCombat, "80 3D ?? ?? ?? ?? 00 0F 85 B6", 2, 7)
EU4CP_WINDOWS_VAR(g_bInstantColonyBuild, "88 05 ?? ?? ?? ?? 44 8B 85", 2, 6)
EU4CP_WINDOWS_VAR(g_nRunYear, "89 3D ?? ?? ?? ?? 0F 57", 2, 6)
EU4CP_WINDOWS_VAR(nFixedDice, "89 05 ?? ?? ?? ?? 8B C8", 2, 6)
EU4CP_WINDOWS_VAR(g_bInstantBuild, "80 3D ?? ?? ?? ?? 00 74 05 83", 2, 7)
EU4CP_WINDOWS_VAR(s_bDisableDLC, "38 35 ?? ?? ?? ?? 74 22", 2, 6)
EU4CP_WINDOWS_VAR(g_ContinueSave, "8D 0D ?? ?? ?? ?? E8 CA F7", 2, 6)
// --- autotest console (console = ...): CConsoleCmdManager::_pInstance.
EU4CP_WINDOWS_VAR(CConsoleCmdManager_pInstance, "8B 05 ?? ?? ?? ?? 41 89 5B", 2, 6)
// --- menu_no_restart's Back: CGameSetup::Back with CApplication::Restart inlined (movw $0x101, app+0x83).
EU4CP_WINDOWS_FN(CGameSetup_Back, "48 89 5C 24 08 48 89 74 24 18 55 57 41 56 48 8B EC 48 83 EC 70")
EU4CP_WINDOWS_FN(CustomCountryManager_Clear, "48 89 5C 24 08 57 48 83 EC 20 48 8B 1D ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 4C 8B 43 08")
// The application: CGameSetup::Back loads it before its inlined Restart (the in-game Exit to Menu loads it too).
EU4CP_WINDOWS_VAR(CApplication_pInstance, "48 8B 1D ?? ?? ?? ?? BE 0F 00 00 00 48 89 75 F8", 3, 7)
// --- fix_reset_leaks (names from eu4.pdb). The deleting destructors are the scalar ones; CBattleResultChange's is
// shared by 24 war history entries, CHeirChange's by 14 country history entries (CQueenChange's among them).
EU4CP_WINDOWS_FN(CCountry_Destructor, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 20 48 8B D9 48 8D 05 ?? ?? ?? ?? 48 89 01 48 8B B9 80 14 00 00")
EU4CP_WINDOWS_FN(CCountry_Clear, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9 48 81 EC A0 00 00 00 48 8B F9")
EU4CP_WINDOWS_FN(CHistoryDataBase_DestroyDatabase, "48 89 5C 24 18 48 89 74 24 20 57 41 56 41 57 48 83 EC 40")
EU4CP_WINDOWS_FN(CBattleResultChange_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 8B DA 48 8B F9 E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 48 00 00 00 48 8B CF E8 ?? ?? ?? ?? 48 8B 5C 24 30 48 8B C7 48 83 C4 20 5F C3 CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 18")
EU4CP_WINDOWS_FN(CBattleResult_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 8B DA 48 81 C1 18 01 00 00 E8 ?? ?? ?? ?? 48 8D 8F A0 00 00 00")
EU4CP_WINDOWS_FN(CMonarchChange_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 48 8D 05 ?? ?? ?? ?? 8B DA 48 89 01 48 8B F9 E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 60 00 00 00 48 8B CF E8 ?? ?? ?? ?? 48 8B 5C 24 30 48 8B C7 48 83 C4 20 5F C3 CC CC 48 89 5C 24 10")
EU4CP_WINDOWS_FN(CHeirChange_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 48 8D 05 ?? ?? ?? ?? 8B DA 48 89 01 48 8B F9 E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 50 00 00 00")
EU4CP_WINDOWS_FN(CQueenChange_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 48 8D 05 ?? ?? ?? ?? 8B DA 48 89 01 48 8B F9 E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 50 00 00 00")
EU4CP_WINDOWS_FN(CMonarch_Destructor, "40 53 48 83 EC 20 48 8D 05 ?? ?? ?? ?? 48 89 4C 24 30")
EU4CP_WINDOWS_FN(CEstateValue_DeletingDestructor, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B D9 8B F2 48 81 C1 90 00 00 00")
EU4CP_WINDOWS_FN(CReferenceObject_GetAllOfType, "40 56 41 56 48 83 EC 28 48 8B 42 10")
EU4CP_WINDOWS_FN(CRebelFaction_Destructor, "40 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 50 01 00 00")
EU4CP_WINDOWS_FN(CAIKing_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 8B DA 48 8B F9 E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 58 0D 00 00")
EU4CP_WINDOWS_FN(CTextureHandler_UnloadTexture, "48 89 5C 24 08 48 89 6C 24 18 48 89 74 24 20 89 54 24 10 57 48 83 EC 20")
EU4CP_WINDOWS_FN(CTradeNodeDatabase_InitializeInstance, "48 89 5C 24 18 48 89 74 24 20 57 48 83 EC 20 B9 88 00 00 00")
EU4CP_WINDOWS_FN(CTradeNodeDatabase_AccessInstance, "48 8B 05 ?? ?? ?? ?? C3 CC CC CC CC CC CC CC CC 48 89 5C 24 18")
EU4CP_WINDOWS_FN(CEU4Application_LoadDatabasesAfterReset, "48 8B C4 48 89 58 08 48 89 70 20 57")
EU4CP_WINDOWS_FN(CCountry_AddTemporaryModifier, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 6C 24 18 44 88 4C 24 20")
EU4CP_WINDOWS_FN(UpdateCenterOfTradeGlobalModifier, "4C 8B DC 53 55 56 57 41 54 41 56 41 57")
EU4CP_WINDOWS_FN(CGraphicalModifier_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 8B DA 48 81 C1 30 01 00 00 E8 ?? ?? ?? ?? 48 8D 8F 10 01 00 00 E8 ?? ?? ?? ?? 48 8D 8F F8 00 00 00 E8 ?? ?? ?? ?? 48 8D 8F E0 00 00 00 E8 ?? ?? ?? ?? 48 8D 8F C8 00 00 00 E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? F6 C3 01 74 ?? BA 50 01 00 00")
EU4CP_WINDOWS_FN(CInstantTextBox_Destructor, "40 53 48 83 EC 20 48 8B D9 48 8D 05 ?? ?? ?? ?? 48 89 01 48 8D 05 ?? ?? ?? ?? 48 89 81 C8 00 00 00 48 8B 91 18 01 00 00")
EU4CP_WINDOWS_FN(CCurrentGameState_DeletingDestructor, "48 89 5C 24 08 57 48 83 EC 20 8B FA 48 8B D9 48 8D 05 ?? ?? ?? ?? 48 89 01 48 8B 89 00 1E 00 00")
EU4CP_WINDOWS_VAR(CMonarch_vtable, "8D 05 ?? ?? ?? ?? 48 89 4C 24 30", 2, 6)
EU4CP_WINDOWS_VAR(CHeir_vtable, "8D 05 ?? ?? ?? ?? 49 89 07 8B 45", 2, 6)
EU4CP_WINDOWS_VAR(CForeignHeir_vtable, "8D 05 ?? ?? ?? ?? 48 89 06 48 89 BE 50", 2, 6)
EU4CP_WINDOWS_VAR(CQueen_vtable, "8D 05 ?? ?? ?? ?? 33 C9 48 89 8B", 2, 6)
EU4CP_WINDOWS_VAR(CLeader_vtable, "8D 05 ?? ?? ?? ?? 48 C7 47", 2, 6)
EU4CP_WINDOWS_VAR(CRebelFaction_vtable, "8D 05 ?? ?? ?? ?? 48 89 01 48 8B 99", 2, 6)
EU4CP_WINDOWS_VAR(CAIArmy_vtable, "8D 05 ?? ?? ?? ?? 48 89 01 48 8B 91 A8", 2, 6)
EU4CP_WINDOWS_VAR(CBattleResultChange_vtable, "8D 0D ?? ?? ?? ?? 48 89 08 48 8B CB 48", 2, 6)
EU4CP_WINDOWS_VAR(CMonarchChange_vtable, "8D 05 ?? ?? ?? ?? 48 89 01 E8 EE", 2, 6)
EU4CP_WINDOWS_VAR(CHeirChange_vtable, "8D 05 ?? ?? ?? ?? 48 89 01 E8 AE 97", 2, 6)
EU4CP_WINDOWS_VAR(CQueenChange_vtable, "8D 05 ?? ?? ?? ?? 48 89 01 E8 BE", 2, 6)
// --- menu_no_restart: the null ruler, heir and consort (eu4.pdb; the globals from a load, a store and a store)
EU4CP_WINDOWS_FN(CIntegerFlags_Clear, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 40 48 8D 59 10")
EU4CP_WINDOWS_VAR(CNullMonarch_pNullMonarch, "8B 05 ?? ?? ?? ?? 48 85 C0 0F 85 8E", 2, 6)
EU4CP_WINDOWS_VAR(CNullHeir_pNullHeir, "89 1D ?? ?? ?? ?? 41 B0", 2, 6)
EU4CP_WINDOWS_VAR(CNullQueen_pNullQueen, "89 3D ?? ?? ?? ?? 41 B8", 2, 6)
// --- gameplay patches (eu4.pdb). Windows' CCountry::MonthlyUpdateSerial decays tradition through AddArmyTradition and
// AddNavyTradition, which the Linux build inlines.
EU4CP_WINDOWS_FN(CCountry_CheckDiplomacyChange, "48 89 5C 24 18 48 89 6C 24 20 56 57 41 56 48 83 EC 30 48 8B E9")
EU4CP_WINDOWS_FN(CGregorianDate_GetDayOfMonth, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 FF 48 8B E9")
EU4CP_WINDOWS_FN(CCountry_MonthlyUpdateSerial, "48 8B C4 48 89 58 10 44 88 40 18 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 A8 FD FF FF")
EU4CP_WINDOWS_FN(CCountry_UpdateEstates, "44 88 44 24 18 88 54 24 10 48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 E8 FE FF FF")
EU4CP_WINDOWS_FN(CEstateType_IsValidForCountry, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 4C 89 74 24 20 55 48 8D 6C 24 A9 48 81 EC F0 00 00 00 48 8B DA")
EU4CP_WINDOWS_FN(CCountry_HasEstate, "4C 8B 91 B0 21 00 00 4C 8B DA 4C 8B 89 B8 21 00 00 48 B8 0D C3 30 0C C3 30 0C C3 4D 2B CA 45 33 C0 49 F7 E9 49 03 D1 48 C1 FA 07 48 8B C2 48 C1 E8 3F 48 03 D0 85 D2 7E ?? 0F 1F 80 00 00 00 00")
EU4CP_WINDOWS_FN(CCountry_DailyUpdateSerial, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 E8 F9 FF FF 48 81 EC 18 07 00 00 4C 8B F1")
EU4CP_WINDOWS_FN(CCountry_AddArmyTradition, "48 83 EC 28 8B 12 44 8B 81 40 0E 00 00")
EU4CP_WINDOWS_FN(CCountry_AddNavyTradition, "48 83 EC 28 8B 12 44 8B 81 44 0E 00 00")
EU4CP_WINDOWS_FN(CCountry_CalculateModifier, "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 30 45 0F B6 E0")
// --- the multiplayer handshake (CSession::SetVersion is inlined; see InstallHandshake in core/Runtime.cpp)
EU4CP_WINDOWS_FN(CVersion_Assign, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 8B 42 08 48 8B F2 89 41 08 48 8B F9 8B 42 10 89 41 10 0F 10 42 14")
EU4CP_WINDOWS_FN(CString_AppendCStr, "40 53 48 83 EC 20 48 8B D9 49 C7 C0 FF FF FF FF")
// --- ui_scale (names from eu4.pdb)
EU4CP_WINDOWS_FN(CApplication_CreateApplicationWindow, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 48 81 EC E8 00 00 00 48 8B FA")
EU4CP_WINDOWS_FN(CGraphicsSettings_InitPostRead, "40 53 48 83 EC 40 48 8B D9 8B 89 18 01 00 00")
EU4CP_WINDOWS_FN(CTooltipViewController_GetAdjustedTooltipPosition, "40 55 53 56 57 41 54 41 56 41 57 48 8B EC 48 83 EC 40 48 8B F2")
EU4CP_WINDOWS_VAR(CTooltipViewController_Offset, "44 39 25 ?? ?? ?? ?? 0F 85 A9 04 00 00", 3, 7)
EU4CP_WINDOWS_VAR(CTooltipViewController_BigOffsetAbove, "44 39 25 ?? ?? ?? ?? 0F 85 9E 01 00 00 49 8B 46 20", 3, 7)
// --- sharp_text (names from eu4.pdb). The Gfx functions are called through variables that hold OpenGL's or DirectX's.
EU4CP_WINDOWS_FN(CBitmapFont_InitPostRead, "48 89 5C 24 08 57 48 81 EC 80 00 00 00 48 8B F9 33 DB")
EU4CP_WINDOWS_FN(CBitmapFont_RenderToTexture, "48 89 5C 24 10 4C 89 4C 24 20 4C 89 44 24 18 48 89 4C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 A0 DE FF FF")
EU4CP_WINDOWS_FN(GfxCreateRenderTargetTexture, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 50 4C 8B F1 41 8B F9 B9 44 00 00 00")
EU4CP_WINDOWS_FN(GfxGetTextureDescription, "0F 10 41 28 0F 11 02 F2 0F 10 49 38")
EU4CP_WINDOWS_FN(GfxCreateRenderTargetTextureDX9, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 50 4C 8B F1 41 8B F9 B9 28 00 00 00")
EU4CP_WINDOWS_FN(GfxGetTextureDescriptionDX9, "48 85 C9 0F 84 ?? ?? ?? ?? 53 48 83 EC 40")
EU4CP_WINDOWS_FN(CTextureHandler_RemoveTexture, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 50 48 8B F2")
EU4CP_WINDOWS_FN(CTextSprite_OnLostDevice, "48 89 5C 24 08 57 48 83 EC 20 48 8B D9 33 FF 48 8B 89 D0 00 00 00")
// clang-format on
// --- choose_screen (names from eu4.pdb)
EU4CP_WINDOWS_FN(CSettingsScreen_SetupVideoPane,
                 "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 48 81 EC E8 00 00 00 48 8B F1")
EU4CP_WINDOWS_FN(CAccessibilitySettingsPane_Setup,
                 "48 89 5C 24 10 48 89 74 24 18 55 57 41 54 41 56 41 57 48 8D 6C 24 C9 48 81 EC F0 00 00 00")
EU4CP_WINDOWS_FN(CSettingsScreen_Apply, "48 89 4C 24 08 53 56 57 41 56 41 57 48 81 EC D0 00 00 00")
EU4CP_WINDOWS_FN(
    CSettingsItem_Ctor,
    "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 48 89 4C 24 08 55 41 56 41 57 48 8D 6C 24 B9 48 81 EC 00 01 00 00 41 8B D9")
EU4CP_WINDOWS_FN(CSettingsItem_Store, "40 57 48 83 EC 40 44 8B 49 58 48 8B F9")
EU4CP_WINDOWS_FN(CSettingsItem_GetToolTip, "40 53 48 83 EC 40 83 79 10 0F 49 8B D8")
EU4CP_WINDOWS_FN(CInstantTextBox_ChangeString, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 83 7A 18 10 41 0F B6 F0")
EU4CP_WINDOWS_FN(SDL_CreateWindow_REAL, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 54 41 55 41 57 48 83 EC 30")
EU4CP_WINDOWS_FN(
    SDL_GetNumVideoDisplays_REAL,
    "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 85 C0 75 ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C0 48 83 C4 28 C3 8B 80 DC 01 00 00")
EU4CP_WINDOWS_FN(SDL_GetDisplayName_REAL,
                 "48 83 EC 28 48 8B 15 ?? ?? ?? ?? 48 85 D2 75 ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C0 48 83 C4 28 C3 85 C9 "
                 "78 ?? 3B 8A DC 01 00 00 7D ?? 48 63 C1 48 8D 0C 40 48 8B 82 E0 01 00 00 48 C1 E1 05 48 8B 04 01")
EU4CP_WINDOWS_FN(
    SDL_GetDesktopDisplayMode_REAL,
    "48 83 EC 28 4C 8B 05 ?? ?? ?? ?? 4D 85 C0 75 ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? B8 FF FF FF FF 48 83 C4 28 C3 85 C9 78 "
    "?? 41 3B 88 DC 01 00 00 7D ?? 48 85 D2 74 ?? 48 63 C1 48 8D 0C 40 49 8B 80 E0 01 00 00 48 C1 E1 05 0F 10 44 01 18")
