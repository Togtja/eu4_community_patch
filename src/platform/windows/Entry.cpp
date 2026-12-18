// Windows entry point. We are loaded as version.dll (see VersionProxy.cpp), during the game's process start-up and
// under the loader lock, where little may be done. So DllMain only redirects the game executable's entry point to
// EntryDetour; that runs eu4cp::Start() on the main thread, outside the loader lock and before any of the game's own
// code (as the Linux constructor does), puts the entry point's bytes back and goes on to the game's entry point.

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "core/Runtime.h"
#include "platform/Platform.h"

namespace {

using EntryFn              = DWORD(WINAPI*)(void*);
EntryFn g_entry            = nullptr;
constexpr size_t kJumpSize = 12; // mov rax, imm64; jmp rax
uint8_t g_saved[kJumpSize];

DWORD WINAPI EntryDetour(void* peb) {
    eu4cp::platform::PatchCode(reinterpret_cast<void*>(g_entry), g_saved, kJumpSize);
    eu4cp::Start();
    return g_entry(peb);
}

bool RedirectEntryPoint() {
    auto* base      = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_entry         = reinterpret_cast<EntryFn>(base + nt->OptionalHeader.AddressOfEntryPoint);
    std::memcpy(g_saved, reinterpret_cast<const void*>(g_entry), kJumpSize);
    uint8_t jump[kJumpSize] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    const auto target       = reinterpret_cast<uint64_t>(&EntryDetour);
    std::memcpy(jump + 2, &target, sizeof target);
    return eu4cp::platform::PatchCode(reinterpret_cast<void*>(g_entry), jump, kJumpSize);
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        if (eu4cp::platform::IsGameProcess())
            RedirectEntryPoint();
    }
    return TRUE;
}
