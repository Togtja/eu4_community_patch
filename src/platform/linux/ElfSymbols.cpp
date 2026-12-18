#include "platform/linux/ElfSymbols.h"

#include <elf.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <unordered_set>

namespace eu4cp::platform::linux_elf {
namespace {

// Read-only mapping of a whole file, unmapped on scope exit.
struct Mapping {
    const uint8_t* data = nullptr;
    size_t size         = 0;
    ~Mapping() {
        if (data)
            munmap(const_cast<uint8_t*>(data), size);
    }
};

bool Map(const std::filesystem::path& file, Mapping& m) {
    const int fd = open(file.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    struct stat st{};
    bool ok = fstat(fd, &st) == 0 && st.st_size > 0;
    if (ok) {
        void* p = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
        ok      = p != MAP_FAILED;
        if (ok) {
            m.data = static_cast<const uint8_t*>(p);
            m.size = size_t(st.st_size);
        }
    }
    close(fd);
    return ok;
}

} // namespace

bool FindSymbols(const std::filesystem::path& file,
                 const std::vector<std::string_view>& wanted,
                 std::unordered_map<std::string, Symbol>& found,
                 std::string& error) {
    Mapping m;
    if (!Map(file, m)) {
        error = "cannot map " + file.string();
        return false;
    }
    if (m.size < sizeof(Elf64_Ehdr) || std::memcmp(m.data, ELFMAG, SELFMAG) != 0 || m.data[EI_CLASS] != ELFCLASS64) {
        error = "not a 64-bit ELF file";
        return false;
    }
    const auto* eh = reinterpret_cast<const Elf64_Ehdr*>(m.data);
    if (eh->e_shoff == 0 || eh->e_shentsize != sizeof(Elf64_Shdr) ||
        eh->e_shoff + uint64_t(eh->e_shnum) * sizeof(Elf64_Shdr) > m.size) {
        error = "bad section header table";
        return false;
    }
    const auto* sh = reinterpret_cast<const Elf64_Shdr*>(m.data + eh->e_shoff);

    const Elf64_Shdr* symtab = nullptr;
    for (unsigned i = 0; i < eh->e_shnum; ++i)
        if (sh[i].sh_type == SHT_SYMTAB)
            symtab = &sh[i];
    if (!symtab || symtab->sh_link >= eh->e_shnum) {
        error = "no .symtab (stripped binary?)";
        return false;
    }
    const Elf64_Shdr& strtab = sh[symtab->sh_link];
    if (symtab->sh_offset + symtab->sh_size > m.size || strtab.sh_offset + strtab.sh_size > m.size) {
        error = "symbol table outside the file";
        return false;
    }

    const std::unordered_set<std::string_view> want(wanted.begin(), wanted.end());
    const auto* syms    = reinterpret_cast<const Elf64_Sym*>(m.data + symtab->sh_offset);
    const size_t count  = symtab->sh_size / sizeof(Elf64_Sym);
    const char* strings = reinterpret_cast<const char*>(m.data + strtab.sh_offset);
    for (size_t i = 0; i < count; ++i) {
        const Elf64_Sym& s  = syms[i];
        const unsigned type = ELF64_ST_TYPE(s.st_info);
        if ((type != STT_FUNC && type != STT_OBJECT) || s.st_shndx == SHN_UNDEF || s.st_name >= strtab.sh_size)
            continue;
        const std::string_view name(strings + s.st_name, strnlen(strings + s.st_name, strtab.sh_size - s.st_name));
        if (want.contains(name))
            found[std::string(name)] = {s.st_value, s.st_size, type == STT_FUNC};
    }
    return true;
}

} // namespace eu4cp::platform::linux_elf
