// Windows entry point. We are loaded as version.dll (see VersionProxy.cpp), during the game's process start-up and
// under the loader lock, where little may be done. So DllMain only redirects the game's WinMain to MainDetour; that
// runs eu4cp::Start() on the main thread, outside the loader lock, after the game's C runtime is set up (its heap:
// self-tests call the game's own code) and before any of the game's own code (as the Linux constructor does), puts
// WinMain's bytes back and goes on to it.
//
// WinMain is found at its call in MSVC's start-up code (invoke_main): WinMain(image base, NULL, command line, show).
// If that call is not found, the executable's entry point is redirected instead: early enough for every hook, but
// before the C runtime, so the self-tests must not run then.

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "core/Runtime.h"
#include "platform/Platform.h"

namespace {

using MainFn               = int(WINAPI*)(HINSTANCE, HINSTANCE, LPSTR, int);
using EntryFn              = DWORD(WINAPI*)(void*);
constexpr size_t kJumpSize = 12; // mov rax, imm64; jmp rax
void* g_target             = nullptr;
uint8_t g_saved[kJumpSize];

void Restore() {
    eu4cp::platform::PatchCode(g_target, g_saved, kJumpSize);
}

int WINAPI MainDetour(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show) {
    Restore();
    eu4cp::Start();
    return reinterpret_cast<MainFn>(g_target)(instance, previous, command, show);
}

DWORD WINAPI EntryDetour(void* peb) {
    Restore();
    eu4cp::Start();
    return reinterpret_cast<EntryFn>(g_target)(peb);
}

// invoke_main: mov r9d, ebx; mov r8, rax; xor edx, edx; lea rcx, [image base]; call WinMain; mov ebx, eax
void* FindWinMain(uint8_t* base, const IMAGE_NT_HEADERS64* nt) {
    static const uint8_t kHead[] = {0x44, 0x8B, 0xCB, 0x4C, 0x8B, 0xC0, 0x33, 0xD2, 0x48, 0x8D, 0x0D};
    const auto* s                = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        uint8_t* at        = base + s->VirtualAddress;
        uint8_t* const end = at + s->Misc.VirtualSize - (sizeof kHead + 4 + 7);
        for (; at < end; ++at) {
            if (std::memcmp(at, kHead, sizeof kHead) != 0 || at[15] != 0xE8 || at[20] != 0x8B || at[21] != 0xD8)
                continue;
            int32_t lea = 0, call = 0;
            std::memcpy(&lea, at + 11, 4);
            std::memcpy(&call, at + 16, 4);
            if (at + 15 + lea != base) // the lea must load the image base: hInstance
                continue;
            return at + 20 + call;
        }
    }
    return nullptr;
}

bool Redirect(void* target, void* detour) {
    g_target = target;
    std::memcpy(g_saved, target, kJumpSize);
    uint8_t jump[kJumpSize] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    const auto address      = reinterpret_cast<uint64_t>(detour);
    std::memcpy(jump + 2, &address, sizeof address);
    return eu4cp::platform::PatchCode(target, jump, kJumpSize);
}

void RedirectStart() {
    auto* base      = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (void* main = FindWinMain(base, nt))
        Redirect(main, reinterpret_cast<void*>(&MainDetour));
    else
        Redirect(base + nt->OptionalHeader.AddressOfEntryPoint, reinterpret_cast<void*>(&EntryDetour));
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        if (eu4cp::platform::IsGameProcess())
            RedirectStart();
    }
    return TRUE;
}
