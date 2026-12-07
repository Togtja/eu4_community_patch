// Game functions the patches use, by a platform-neutral id.
// EU4CP_GAME_FN(id, readable signature)
// Every platform maps each id to an address: Linux by symbol name (linux/LinuxSymbols.inc), Windows by signature.
// An id a platform cannot resolve disables only the patches that require it.

EU4CP_GAME_FN(CGameState_HandleDailyTick, "void CGameState::HandleDailyTick()")
EU4CP_GAME_FN(CGameState_DailyUpdate, "void CGameState::DailyUpdate()")
EU4CP_GAME_FN(CGameState_MonthlyUpdate, "void CGameState::MonthlyUpdate(bool)")

// CModifier (modifiers_fast). CFixedPoint is passed by pointer (it is not trivially copyable).
EU4CP_GAME_FN(CModifier_AddAssign, "CModifier& CModifier::operator+=(const CModifier&)")
EU4CP_GAME_FN(CModifier_ElementsEmplaceBack, "void CPdxArray<CModifier::SModifierElement,int>::EmplaceBack(ModifierType&, CFixedPoint&)")
EU4CP_GAME_FN(CModifier_AddedGrowInsert, "the slow path of _Added.push_back(const CModifier*) (libstdc++: vector::_M_realloc_insert)")
EU4CP_GAME_FN(CModifier_Construct, "CModifier::CModifier() (self-test only)")
EU4CP_GAME_FN(CModifier_Destruct, "CModifier::~CModifier(), non-deleting (self-test only)")
EU4CP_GAME_FN(CModifier_MakeDenseAndClear, "void CModifier::MakeDenseAndClear() (self-test only)")
EU4CP_GAME_FN(CModifier_SetValue, "void CModifier::SetValue(ModifierType, CFixedPoint) (self-test only)")
EU4CP_GAME_FN(CCountryCachedData_GetModifiers, "const CCountryModifiers* CCountryCachedData::GetModifiers() const")
