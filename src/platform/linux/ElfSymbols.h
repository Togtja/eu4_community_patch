#pragma once
// Looks up function and data symbols in an ELF file's .symtab (the full symbol table; the EU4 Linux build ships it).

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace eu4cp::platform::linux_elf {

struct Symbol {
    uint64_t value  = 0; // address as linked (add the load bias for a PIE)
    uint64_t size   = 0;
    bool isFunction = false; // STT_FUNC; otherwise STT_OBJECT (data)
};

// Finds each wanted (mangled) name among the defined FUNC and OBJECT symbols. Names not found are absent from the
// result. Returns false if the file is not a readable 64-bit ELF with a .symtab.
bool FindSymbols(const std::filesystem::path& file,
                 const std::vector<std::string_view>& wanted,
                 std::unordered_map<std::string, Symbol>& found,
                 std::string& error);

} // namespace eu4cp::platform::linux_elf
