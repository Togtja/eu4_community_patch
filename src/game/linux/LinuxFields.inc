// Linux (GCC) values for GameFields.inc. Source: the disassembly named on each line (EU4 1.37.5 Linux).
// EU4CP_LINUX_FIELD(id, offset)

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
