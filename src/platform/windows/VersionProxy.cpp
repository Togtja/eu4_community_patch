// We are loaded as version.dll from the game's folder: eu4.exe imports it, and Windows looks next to the
// executable first. Every export forwards to the real System32\version.dll, loaded on first use (never inside
// DllMain). Nothing is replaced. The approach and the export list follow EU4Perf (src/proxy, GPL-3.0).

#include <windows.h>

#include <string>

namespace {

HMODULE RealVersion() {
    static HMODULE module = [] {
        wchar_t dir[MAX_PATH] = {};
        GetSystemDirectoryW(dir, MAX_PATH);
        return LoadLibraryW((std::wstring(dir) + L"\\version.dll").c_str());
    }();
    return module;
}

template<class F>
F Real(const char* name) {
    HMODULE module = RealVersion();
    return module ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}

} // namespace

#define EU4CP_FORWARD(ret, name, params, args, fail)                                                                             \
    extern "C" ret WINAPI Proxy_##name params {                                                                                  \
        using Fn         = ret(WINAPI*) params;                                                                                  \
        static Fn realFn = Real<Fn>(#name);                                                                                      \
        return realFn ? realFn args : fail;                                                                                      \
    }

EU4CP_FORWARD(BOOL, GetFileVersionInfoA, (LPCSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d), FALSE)
EU4CP_FORWARD(BOOL, GetFileVersionInfoByHandle, (DWORD a, HANDLE b, LPVOID c, DWORD d), (a, b, c, d), FALSE)
EU4CP_FORWARD(BOOL, GetFileVersionInfoExA, (DWORD a, LPCSTR b, DWORD c, DWORD d, LPVOID e), (a, b, c, d, e), FALSE)
EU4CP_FORWARD(BOOL, GetFileVersionInfoExW, (DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e), (a, b, c, d, e), FALSE)
EU4CP_FORWARD(DWORD, GetFileVersionInfoSizeA, (LPCSTR a, LPDWORD b), (a, b), 0)
EU4CP_FORWARD(DWORD, GetFileVersionInfoSizeExA, (DWORD a, LPCSTR b, LPDWORD c), (a, b, c), 0)
EU4CP_FORWARD(DWORD, GetFileVersionInfoSizeExW, (DWORD a, LPCWSTR b, LPDWORD c), (a, b, c), 0)
EU4CP_FORWARD(DWORD, GetFileVersionInfoSizeW, (LPCWSTR a, LPDWORD b), (a, b), 0)
EU4CP_FORWARD(BOOL, GetFileVersionInfoW, (LPCWSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d), FALSE)
EU4CP_FORWARD(DWORD,
              VerFindFileA,
              (DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h),
              (a, b, c, d, e, f, g, h),
              0)
EU4CP_FORWARD(DWORD,
              VerFindFileW,
              (DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h),
              (a, b, c, d, e, f, g, h),
              0)
EU4CP_FORWARD(DWORD,
              VerInstallFileA,
              (DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h),
              (a, b, c, d, e, f, g, h),
              0)
EU4CP_FORWARD(DWORD,
              VerInstallFileW,
              (DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h),
              (a, b, c, d, e, f, g, h),
              0)
EU4CP_FORWARD(DWORD, VerLanguageNameA, (DWORD a, LPSTR b, DWORD c), (a, b, c), 0)
EU4CP_FORWARD(DWORD, VerLanguageNameW, (DWORD a, LPWSTR b, DWORD c), (a, b, c), 0)
EU4CP_FORWARD(BOOL, VerQueryValueA, (LPCVOID a, LPCSTR b, LPVOID* c, PUINT d), (a, b, c, d), FALSE)
EU4CP_FORWARD(BOOL, VerQueryValueW, (LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d), (a, b, c, d), FALSE)
