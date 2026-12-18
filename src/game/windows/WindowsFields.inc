// Windows field offsets: EU4CP_WINDOWS_FIELD(id, offset). The MSVC build lays out the game's classes differently
// from the Linux (GCC) one, so each offset is found again in eu4.exe.

// --- zip_libdeflate: PhysFS 3.0.1, only pointers and fixed-size integers, so as on Linux, except the miniz stream:
// its mz_ulong (total_in, total_out) is 4 bytes on Windows. Checked in ZIP_read: avail_in 0x40, next_out 0x48,
// avail_out 0x50, total_out 0x54 (32-bit).
EU4CP_WINDOWS_FIELD(PhysfsIo_Opaque, 0x08)
EU4CP_WINDOWS_FIELD(PhysfsIo_Read, 0x10)
EU4CP_WINDOWS_FIELD(PhysfsIo_Seek, 0x20)
EU4CP_WINDOWS_FIELD(PhysfsIo_Tell, 0x28)
EU4CP_WINDOWS_FIELD(PhysfsIo_Destroy, 0x48)
EU4CP_WINDOWS_FIELD(ZipFileInfo_Entry, 0x00)
EU4CP_WINDOWS_FIELD(ZipFileInfo_ArchiveIo, 0x08)
EU4CP_WINDOWS_FIELD(ZipFileInfo_CompressedPos, 0x10)
EU4CP_WINDOWS_FIELD(ZipFileInfo_UncompressedPos, 0x14)
EU4CP_WINDOWS_FIELD(ZipFileInfo_AvailIn, 0x40)
EU4CP_WINDOWS_FIELD(ZipFileInfo_TotalOut, 0x54)
EU4CP_WINDOWS_FIELD(ZipEntry_Offset, 0x38)
EU4CP_WINDOWS_FIELD(ZipEntry_GeneralBits, 0x44)
EU4CP_WINDOWS_FIELD(ZipEntry_CompressionMethod, 0x46)
EU4CP_WINDOWS_FIELD(ZipEntry_CompressedSize, 0x50)
EU4CP_WINDOWS_FIELD(ZipEntry_UncompressedSize, 0x58)
