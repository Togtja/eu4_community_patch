// Linux GameBinding: every function and variable by its symbol name in the executable's .symtab.

#include <algorithm>
#include <link.h>
#include <span>
#include <string_view>

#include <vector>

#include "core/Log.h"
#include "game/GameBinding.h"
#include "platform/Platform.h"
#include "platform/linux/ElfSymbols.h"

namespace eu4cp {
namespace {

struct LinuxFn {
    GameFn fn;
    const char* symbol;
};
struct LinuxVar {
    GameVar var;
    const char* symbol;
};

#define EU4CP_LINUX_NONE(id) // an id this build has no symbol for (the table says why)
#define EU4CP_LINUX_VAR(id, symbol)
constexpr LinuxFn kFunctions[] = {
#define EU4CP_LINUX_FN(id, symbol) {GameFn::id, symbol},
#include "game/linux/LinuxSymbols.inc"
#undef EU4CP_LINUX_FN
};
#undef EU4CP_LINUX_VAR

#define EU4CP_LINUX_FN(id, symbol)
constexpr LinuxVar kVariables[] = {
#define EU4CP_LINUX_VAR(id, symbol) {GameVar::id, symbol},
#include "game/linux/LinuxSymbols.inc"
#undef EU4CP_LINUX_VAR
};
#undef EU4CP_LINUX_FN
#undef EU4CP_LINUX_NONE

// The ids the tables mark as having nothing in this build (each with its reason there): not reported as missing.
#define EU4CP_LINUX_FN(id, symbol)
#define EU4CP_LINUX_VAR(id, symbol)
#define EU4CP_LINUX_NONE(id) #id,
constexpr std::string_view kNoSymbol[] = {
#include "game/linux/LinuxSymbols.inc"
};
#undef EU4CP_LINUX_NONE
#undef EU4CP_LINUX_VAR
#undef EU4CP_LINUX_FN
#define EU4CP_LINUX_FIELD(id, offset)
#define EU4CP_LINUX_FIELD_NONE(id) #id,
constexpr std::string_view kNoField[] = {
#include "game/linux/LinuxFields.inc"
};
#undef EU4CP_LINUX_FIELD_NONE
#undef EU4CP_LINUX_FIELD

bool MarkedNone(std::span<const std::string_view> marked, std::string_view id) {
    return std::ranges::find(marked, id) != marked.end();
}

struct LinuxField {
    GameField field;
    int32_t offset;
};
#define EU4CP_LINUX_FIELD_NONE(id)
constexpr LinuxField kFields[] = {
#define EU4CP_LINUX_FIELD(id, offset) {GameField::id, offset},
#include "game/linux/LinuxFields.inc"
#undef EU4CP_LINUX_FIELD
};
#undef EU4CP_LINUX_FIELD_NONE

// Load bias of the main executable: 0 for the non-PIE EU4 build, kept for safety.
uintptr_t MainLoadBias() {
    uintptr_t bias = 0;
    dl_iterate_phdr(
        [](dl_phdr_info* info, size_t, void* out) {
            *static_cast<uintptr_t*>(out) = info->dlpi_addr;
            return 1; // the first entry is the main program
        },
        &bias);
    return bias;
}

} // namespace

size_t ResolveBinding(GameBinding& binding, std::string_view /*store*/) {
    std::vector<std::string_view> wanted;
    for (const auto& f : kFunctions)
        wanted.emplace_back(f.symbol);
    for (const auto& v : kVariables)
        wanted.emplace_back(v.symbol);

    std::unordered_map<std::string, platform::linux_elf::Symbol> found;
    std::string error;
    if (!platform::linux_elf::FindSymbols(platform::GameExecutable(), wanted, found, error)) {
        log::Error("binding: {}", error);
        return 0;
    }

    const uintptr_t bias = MainLoadBias();
    size_t resolved      = 0;
    for (const auto& f : kFunctions) {
        auto it = found.find(f.symbol);
        if (it == found.end() || !it->second.isFunction) {
            log::Warn("binding: function {} ({}) not found", GameFnId(f.fn), GameFnSignature(f.fn));
            continue;
        }
        binding.functions[size_t(f.fn)] = reinterpret_cast<void*>(bias + it->second.value);
        ++resolved;
    }
    for (const auto& v : kVariables) {
        auto it = found.find(v.symbol);
        if (it == found.end() || it->second.isFunction) {
            log::Warn("binding: variable {} ({}) not found", GameVarId(v.var), GameVarDeclaration(v.var));
            continue;
        }
        if (it->second.size != GameVarSize(v.var)) {
            log::Warn("binding: variable {} is {} bytes, expected {}; not used",
                      GameVarId(v.var),
                      it->second.size,
                      GameVarSize(v.var));
            continue;
        }
        binding.variables[size_t(v.var)] = reinterpret_cast<void*>(bias + it->second.value);
        ++resolved;
    }

    for (const auto& f : kFields)
        binding.fields[size_t(f.field)] = f.offset;
    for (size_t i = 0; i < size_t(GameField::Count); ++i)
        if (binding.fields[i] < 0 && !MarkedNone(kNoField, GameFieldId(GameField(i))))
            log::Warn("binding: field {} has no Linux offset", GameFieldId(GameField(i)));

    // An id without a Linux row stays unresolved; report it so the table cannot silently fall behind.
    for (size_t i = 0; i < size_t(GameFn::Count); ++i) {
        bool mapped = false;
        for (const auto& f : kFunctions)
            mapped |= size_t(f.fn) == i;
        if (!mapped && !MarkedNone(kNoSymbol, GameFnId(GameFn(i))))
            log::Warn("binding: function {} has no Linux symbol", GameFnId(GameFn(i)));
    }
    for (size_t i = 0; i < size_t(GameVar::Count); ++i) {
        bool mapped = false;
        for (const auto& v : kVariables)
            mapped |= size_t(v.var) == i;
        if (!mapped && !MarkedNone(kNoSymbol, GameVarId(GameVar(i))))
            log::Warn("binding: variable {} has no Linux symbol", GameVarId(GameVar(i)));
    }
    return resolved;
}

} // namespace eu4cp
