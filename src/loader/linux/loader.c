// The Linux loader: how the game loads the patch without a launch option and without changing a game file.
//
// eu4 links against libpops_api.so and looks for it in its own folder ($ORIGIN). glibc first tries that folder's
// glibc-hwcaps/x86-64-v2/ (meant for builds for newer CPUs; glibc before 2.33: x86_64/), so this file, there under that
// name, is loaded instead. It needs the game's own library through the link libpops_api_game.so beside it, so the game
// finds every function it imports, and it opens libeu4cp.so. If that fails the game still starts, without the patch.
//
//   <game>/libpops_api.so                                        the game's own, untouched
//   <game>/glibc-hwcaps/x86-64-v2/libpops_api.so                 this file
//   <game>/glibc-hwcaps/x86-64-v2/libpops_api_game.so            link to ../../libpops_api.so
//   <game>/glibc-hwcaps/x86-64-v2/libeu4cp.so, eu4cp_localisation/
//   <game>/x86_64                                                link to glibc-hwcaps/x86-64-v2, for older glibc
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

// NOLINTBEGIN(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling): the C11 _s functions are not in glibc
__attribute__((constructor)) static void Eu4cpLoader(void) {
    static const char kLibrary[] = "libeu4cp.so";
    char path[4096];
    Dl_info info;
    if (!dladdr((void*)&Eu4cpLoader, &info) || !info.dli_fname)
        return;
    const char* slash = strrchr(info.dli_fname, '/');
    const size_t dir  = slash ? (size_t)(slash - info.dli_fname) + 1 : 0;
    if (dir + sizeof kLibrary > sizeof path)
        return;
    memcpy(path, info.dli_fname, dir);
    memcpy(path + dir, kLibrary, sizeof kLibrary);
    if (!dlopen(path, RTLD_NOW | RTLD_LOCAL))
        fprintf(stderr, "eu4cp: the patch was not loaded, the game runs without it: %s\n", dlerror());
}
// NOLINTEND(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)
