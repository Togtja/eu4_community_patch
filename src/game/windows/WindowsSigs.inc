// Windows GameBinding rows: each function by a byte pattern that occurs once in eu4.exe's code ("??" = any byte).
//   EU4CP_WINDOWS_FN(id, pattern): the function starts where the pattern matches.
// Patterns for the functions EU4Perf also uses come from its src/SigTable.inc (GPL-3.0), made from the GOG eu4.exe
// 1.37.5 and checked there against the Steam one.
//   EU4CP_WINDOWS_CALL(id, pattern, disp, end): the target of the call whose rel32 is at +disp, the next instruction
//   at +end.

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
