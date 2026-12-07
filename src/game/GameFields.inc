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
