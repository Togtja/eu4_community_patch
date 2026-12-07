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
EU4CP_LINUX_FIELD(CFile_Type, 0x10)
EU4CP_LINUX_FIELD(CInGameIdler_Multiplayer, 0x1b19)
EU4CP_LINUX_FIELD(CGameState_Date, 0x1da0)
EU4CP_LINUX_FIELD(CGameState_Loader, 0x7470)
EU4CP_LINUX_FIELD(CCountry_NumOwnedProvinces, 0x1334)
EU4CP_LINUX_FIELD(CCountry_TagType, 0x22)
EU4CP_LINUX_FIELD(CGameState_MonthlyUpdate_CountryReturn, 0x7d0)
EU4CP_LINUX_FIELD(CInGameIdler_GameSpeed, 0x408)
EU4CP_LINUX_FIELD(CCountry_Tag, 0x1c)
EU4CP_LINUX_FIELD(CCountry_DailyUpdateSerial_EstatesReturn, 0xdd9)
