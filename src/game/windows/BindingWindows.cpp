// Windows GameBinding: eu4.exe has no symbols, so every function is found by a byte pattern in its code
// (WindowsSigs.inc), and every field offset is listed (WindowsFields.inc). A pattern must match exactly once.
// The Steam build lays some classes out differently from GOG's (Steam-only members) and some code differs: its rows in
// WindowsSteam.inc replace the shared row of the same id there.

#include <windows.h>

#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/Log.h"
#include "game/GameBinding.h"

namespace eu4cp {
namespace {

// disp < 0: the function starts where the pattern matches. Otherwise the pattern holds a call (or jmp) whose
// rel32 is at +disp and whose next instruction is at +end; the function is its target.
// A function (fn) or a variable (var; fn is Count then). disp >= 0: the address is the target of the rel32 at +disp,
// relative to the next instruction at +end (a call's target, a rip-relative operand's address); end < 0: the 32-bit
// value at +disp is an offset from the image base (an operand such as [r13 + rax*4 + table] with r13 the base).
struct WindowsRow {
    GameFn fn;
    GameVar var;
    const char* pattern;
    int disp;
    int end;
    bool steam; // from WindowsSteam.inc
};
constexpr WindowsRow kRows[] = {
#define EU4CP_WINDOWS_FN(id, pattern) {GameFn::id, GameVar::Count, pattern, -1, 0, false},
#define EU4CP_WINDOWS_CALL(id, pattern, disp, end) {GameFn::id, GameVar::Count, pattern, disp, end, false},
#define EU4CP_WINDOWS_VAR(id, pattern, disp, end) {GameFn::Count, GameVar::id, pattern, disp, end, false},
#define EU4CP_WINDOWS_RVA(id, pattern, disp) {GameFn::Count, GameVar::id, pattern, disp, -1, false},
#include "game/windows/WindowsSigs.inc"
#undef EU4CP_WINDOWS_RVA
#undef EU4CP_WINDOWS_VAR
#undef EU4CP_WINDOWS_CALL
#undef EU4CP_WINDOWS_FN
#define EU4CP_STEAM_FN(id, pattern) {GameFn::id, GameVar::Count, pattern, -1, 0, true},
#define EU4CP_STEAM_CALL(id, pattern, disp, end) {GameFn::id, GameVar::Count, pattern, disp, end, true},
#define EU4CP_STEAM_VAR(id, pattern, disp, end) {GameFn::Count, GameVar::id, pattern, disp, end, true},
#define EU4CP_STEAM_RVA(id, pattern, disp) {GameFn::Count, GameVar::id, pattern, disp, -1, true},
#define EU4CP_STEAM_FIELD(id, offset)
#include "game/windows/WindowsSteam.inc"
#undef EU4CP_STEAM_RVA
#undef EU4CP_STEAM_VAR
#undef EU4CP_STEAM_CALL
#undef EU4CP_STEAM_FN
#undef EU4CP_STEAM_FIELD
    {GameFn::Count, GameVar::Count, nullptr, -1, 0, false}, // end; keeps the table non-empty
};

struct WindowsField {
    GameField field;
    int32_t offset;
    bool steam;
};
constexpr WindowsField kFields[] = {
#define EU4CP_WINDOWS_FIELD(id, offset) {GameField::id, offset, false},
#include "game/windows/WindowsFields.inc"
#undef EU4CP_WINDOWS_FIELD
#define EU4CP_STEAM_FN(id, pattern)
#define EU4CP_STEAM_CALL(id, pattern, disp, end)
#define EU4CP_STEAM_VAR(id, pattern, disp, end)
#define EU4CP_STEAM_RVA(id, pattern, disp)
#define EU4CP_STEAM_FIELD(id, offset) {GameField::id, offset, true},
#include "game/windows/WindowsSteam.inc"
#undef EU4CP_STEAM_FIELD
#undef EU4CP_STEAM_RVA
#undef EU4CP_STEAM_VAR
#undef EU4CP_STEAM_CALL
#undef EU4CP_STEAM_FN
    {GameField::Count, -1, false}, // end
};

// Whether the Steam build has its own row for this one (then the shared row is not used there).
bool SteamRow(const WindowsRow& row) {
    for (const auto& r : kRows)
        if (r.steam && r.pattern && r.fn == row.fn && r.var == row.var)
            return true;
    return false;
}

// "48 8B ?? 05": bytes and which of them must match.
struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<bool> exact;
};
std::optional<Pattern> Parse(std::string_view text) {
    Pattern p;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == ' ') {
            ++i;
            continue;
        }
        if (i + 1 >= text.size())
            return std::nullopt;
        if (text[i] == '?' && text[i + 1] == '?') {
            p.bytes.push_back(0);
            p.exact.push_back(false);
        }
        else {
            unsigned value = 0;
            for (int k = 0; k < 2; ++k) {
                const char c = text[i + size_t(k)];
                value <<= 4;
                if (c >= '0' && c <= '9')
                    value |= unsigned(c - '0');
                else if (c >= 'A' && c <= 'F')
                    value |= unsigned(c - 'A' + 10);
                else if (c >= 'a' && c <= 'f')
                    value |= unsigned(c - 'a' + 10);
                else
                    return std::nullopt;
            }
            p.bytes.push_back(uint8_t(value));
            p.exact.push_back(true);
        }
        i += 2;
    }
    if (p.bytes.empty() || !p.exact[0])
        return std::nullopt; // the first byte is what the scan looks for
    return p;
}

// The executable sections of the game's image.
std::vector<std::span<const uint8_t>> CodeSections() {
    std::vector<std::span<const uint8_t>> code;
    auto* base      = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* s   = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
        if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE)
            code.emplace_back(base + s->VirtualAddress, s->Misc.VirtualSize);
    return code;
}

// Every place the pattern matches, up to two (more say nothing new).
std::vector<const uint8_t*> Find(const Pattern& p, const std::vector<std::span<const uint8_t>>& code) {
    std::vector<const uint8_t*> hits;
    for (const auto& section : code) {
        const uint8_t* at  = section.data();
        const uint8_t* end = section.data() + section.size();
        while (hits.size() < 2 && size_t(end - at) >= p.bytes.size()) {
            at = static_cast<const uint8_t*>(std::memchr(at, p.bytes[0], size_t(end - at) - p.bytes.size() + 1));
            if (!at)
                break;
            bool match = true;
            for (size_t k = 1; k < p.bytes.size() && match; ++k)
                match = !p.exact[k] || at[k] == p.bytes[k];
            if (match)
                hits.push_back(at);
            ++at;
        }
    }
    return hits;
}

} // namespace

size_t ResolveBinding(GameBinding& binding, std::string_view store) {
    const bool steam = store == "steam";
    const auto code  = CodeSections();
    size_t resolved  = 0;
    for (const auto& f : kRows) {
        if (!f.pattern || (f.steam && !steam) || (!f.steam && steam && SteamRow(f)))
            continue;
        const bool isFn    = f.fn != GameFn::Count;
        const auto name    = isFn ? GameFnId(f.fn) : GameVarId(f.var);
        const auto pattern = Parse(f.pattern);
        if (!pattern) {
            log::Error("binding: the pattern of {} cannot be read", name);
            continue;
        }
        const auto hits = Find(*pattern, code);
        if (hits.size() != 1) {
            log::Warn("binding: {} {}: its pattern matches {} places",
                      isFn ? "function" : "variable",
                      name,
                      hits.empty() ? "no" : "several");
            continue;
        }
        const uint8_t* at = hits[0];
        if (f.disp >= 0 && f.end < 0) {
            uint32_t rva = 0;
            std::memcpy(&rva, at + f.disp, sizeof rva);
            at = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr)) + rva;
        }
        else if (f.disp >= 0) {
            int32_t rel = 0;
            std::memcpy(&rel, at + f.disp, sizeof rel);
            at += f.end + rel;
        }
        if (isFn)
            binding.functions[size_t(f.fn)] = const_cast<uint8_t*>(at);
        else
            binding.variables[size_t(f.var)] = const_cast<uint8_t*>(at);
        ++resolved;
    }
    for (const auto& f : kFields) // the Steam rows come last, so they win there
        if (f.field != GameField::Count && (!f.steam || steam))
            binding.fields[size_t(f.field)] = f.offset;
    size_t noPattern = 0, noVarPattern = 0, noOffset = 0;
    for (size_t i = 0; i < size_t(GameFn::Count); ++i) {
        bool mapped = false;
        for (const auto& f : kRows)
            mapped |= f.fn != GameFn::Count && size_t(f.fn) == i;
        noPattern += mapped ? 0 : 1;
    }
    for (size_t i = 0; i < size_t(GameVar::Count); ++i) {
        bool mapped = false;
        for (const auto& f : kRows)
            mapped |= f.var != GameVar::Count && size_t(f.var) == i;
        noVarPattern += mapped ? 0 : 1;
    }
    for (size_t i = 0; i < size_t(GameField::Count); ++i)
        noOffset += binding.fields[i] < 0 ? 1 : 0;
    // One line, not one per id: most have no Windows row yet (PLAN.md phase 3).
    log::Info("binding: {} function(s) and {} variable(s) have no Windows pattern yet, {} field(s) no offset",
              noPattern,
              noVarPattern,
              noOffset);
    return resolved;
}

} // namespace eu4cp
