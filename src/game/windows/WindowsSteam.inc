// The Steam Windows build (depot 236852, branch release_1.37.5; GOG's is release_1.37.5-gog-fix): rows that replace
// the shared row of the same id in WindowsSigs.inc / WindowsFields.inc there. Steam's build has Steam-only members in
// some classes (e.g. CFrontEnd is 0xb48 bytes, not 0xb38) and none of GOG's Paradox-login listener, so those classes'
// later fields sit further on. No PDB for it: each value is read from Steam's code where the same function in GOG's
// uses the field (tools/reverse/wincompare.py lines the two builds up; --locate finds a function there).
//
//   EU4CP_STEAM_FN / _CALL / _VAR / _RVA(id, ...)  as in WindowsSigs.inc
//   EU4CP_STEAM_FIELD(id, offset)                  as in WindowsFields.inc

// clang-format off
// Functions whose pattern holds an offset that moved (or code that differs) there.
EU4CP_STEAM_FN(CFrontEndState_Show, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 40 48 8B F1 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 4E 20")
EU4CP_STEAM_FN(CEU3Idler_UpdateTI, "48 8B 81 30 03 00 00 66 C7 81 3A 03 00 00 01 01 48 8B 90 60 03 00 00 48 85 D2 74 ?? C6 82 A0 25 00 00 01 E9 ?? ?? ?? ?? CC")
EU4CP_STEAM_FN(CInGameIdler_EndGame, "C6 81 E9 12 00 00 01 C3 CC CC CC CC")
EU4CP_STEAM_FN(CFrontEndView_GetMultiplayerAvailability, "48 89 5C 24 10 57 48 83 EC 20 48 8B 41 08 48 8B 88 30 03 00 00 0F B6 B9 28 03 00 00")
// Variables whose shared pattern holds a byte of a nearby call (CMonarchChange's matches another function there): the
// same instruction in the same function, found by lining the two builds' functions up.
EU4CP_STEAM_VAR(g_ContinueSave, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8B 94 24 98 02 00 00", 3, 7)
EU4CP_STEAM_VAR(CMonarchChange_vtable, "48 8D 05 ?? ?? ?? ?? 48 89 01 E8 ?? ?? ?? ?? 48 89 43 40 E8 ?? ?? ?? ?? 48 89 43 48 E8 ?? ?? ?? ?? 48 89 43 50", 3, 7)
EU4CP_STEAM_VAR(CHeirChange_vtable, "48 8D 05 ?? ?? ?? ?? 48 89 01 E8 ?? ?? ?? ?? 48 89 43 40 E8 ?? ?? ?? ?? 48 89 43 48 48 8B C3 48 83 C4 20 5B C3 CC CC CC CC CC CC CC CC 48 83 EC 38", 3, 7)
EU4CP_STEAM_VAR(CQueenChange_vtable, "48 8D 05 ?? ?? ?? ?? 48 89 01 E8 ?? ?? ?? ?? 48 89 43 40 E8 ?? ?? ?? ?? 48 89 43 48 48 8B C3 48 83 C4 20 5B C3 CC CC CC CC CC CC CC CC 48 8B 05 ?? ?? ?? ?? 4C 8B 51 38", 3, 7)

// Fields that moved. CEU3Idler has 8 more bytes right after its vftable pointer, so all its members sit 8 further;
// CInGameIdler's own sit 0x10 further (8 more of its own before them), as do CFrontEnd's. Each was seen moved in every
// method of its class that uses it (2536 member functions paired); every other field was seen the same (in its
// class's methods, in the functions that use it, or in the vtable it names), and so were all the code offsets.
EU4CP_STEAM_FIELD(CEU3Idler_Gui, 0x58)
EU4CP_STEAM_FIELD(CEU3Idler_App, 0x330)
EU4CP_STEAM_FIELD(CInGameIdler_GameSpeed, 0x418)
EU4CP_STEAM_FIELD(CInGameIdler_WarOverview, 0x10b8)
EU4CP_STEAM_FIELD(CInGameIdler_MinimapPanel, 0x10e0)
EU4CP_STEAM_FIELD(CInGameIdler_WarList, 0x11a8)
EU4CP_STEAM_FIELD(CInGameIdler_Graphics, 0x11c0)
EU4CP_STEAM_FIELD(CInGameIdler_AlertManager, 0x1400)
EU4CP_STEAM_FIELD(CInGameIdler_Tutorial, 0x1440)
EU4CP_STEAM_FIELD(CInGameIdler_Multiplayer, 0x19f1)
EU4CP_STEAM_FIELD(CFrontEnd_ViewState, 0x900)
EU4CP_STEAM_FIELD(CFrontEnd_Size, 0xb48)
// clang-format on
