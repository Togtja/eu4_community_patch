cmake_minimum_required(VERSION 3.28)
project(eu4cp VERSION 0.2.0 LANGUAGES C CXX)

# EU4 Community Patch: runtime patch library loaded into the game process.
#   Linux:   libeu4cp.so, loaded by loader/libpops_api.so (installed in the game's folder) or with LD_PRELOAD.
#   Windows: version.dll next to eu4.exe (a proxy of System32\version.dll); cross-compiled with
#            cmake/mingw-w64.cmake.

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF) # no modules here, and clang-tidy does not know the flags
set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # for clang-tidy, Cppcheck and editors
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(EU4CP_BUILD_TESTS "Build the offline tests" ON)
set(EU4CP_GAME_DIR "" CACHE PATH "EU4 install folder; tests that read the game binary use it")

# --- third party ----------------------------------------------------------------------------------------------
include(FetchContent)
# SafetyHook (Boost licence) with Zydis (MIT), which it fetches: function detours. The patch is a fix for its Linux side
# that no release has yet.
FetchContent_Declare(safetyhook
  GIT_REPOSITORY https://github.com/cursey/safetyhook.git
  GIT_TAG v0.8.0
  GIT_SHALLOW TRUE
  PATCH_COMMAND git checkout -q -- . COMMAND git apply ${CMAKE_CURRENT_SOURCE_DIR}/cmake/safetyhook-pr151.patch
  UPDATE_DISCONNECTED TRUE
  EXCLUDE_FROM_ALL
  SYSTEM)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10) # Zydis asks for older ones, which newer CMakes warn about
FetchContent_MakeAvailable(safetyhook)
unset(CMAKE_POLICY_VERSION_MINIMUM)

# libdeflate (MIT): whole-buffer deflate decompression for zip entries, and CRC-32 for saves (part of its gzip
# support). No compression, static, PIC.
set(LIBDEFLATE_BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
set(LIBDEFLATE_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
set(LIBDEFLATE_BUILD_GZIP OFF CACHE BOOL "" FORCE)
set(LIBDEFLATE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LIBDEFLATE_COMPRESSION_SUPPORT OFF CACHE BOOL "" FORCE)
set(LIBDEFLATE_GZIP_SUPPORT ON CACHE BOOL "" FORCE)
set(LIBDEFLATE_ZLIB_SUPPORT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(libdeflate
  GIT_REPOSITORY https://github.com/ebiggers/libdeflate.git
  GIT_TAG v1.27
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(libdeflate)

# Monocypher (BSD-2-Clause or CC0): checks the Ed25519 signature of updates. It has no CMakeLists.txt.
FetchContent_Declare(monocypher
  GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
  GIT_TAG 4.0.3
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC ${monocypher_SOURCE_DIR}/src/monocypher.c
                              ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c)
target_include_directories(monocypher SYSTEM PUBLIC ${monocypher_SOURCE_DIR}/src ${monocypher_SOURCE_DIR}/src/optional)

# nanosvg (zlib licence): draws the icons. Two headers, no releases.
FetchContent_Declare(nanosvg
  GIT_REPOSITORY https://github.com/memononen/nanosvg.git
  GIT_TAG 239e102ec2c691f2902e20ace2ed36ee4a35cfe6 # 2026-07-09
  SOURCE_SUBDIR none) # not its CMakeLists.txt
FetchContent_MakeAvailable(nanosvg)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/nanosvg.c @ONLY CONTENT "#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NANOSVG_IMPLEMENTATION
#include <nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvgrast.h>
")
add_library(nanosvg STATIC ${CMAKE_BINARY_DIR}/generated/nanosvg.c)
target_include_directories(nanosvg SYSTEM PUBLIC ${nanosvg_SOURCE_DIR}/src)

# stb_truetype (public domain or MIT): draws the letters of our own font. One header, no releases.
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7 # 2026-12-11
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(stb)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/stb_truetype.c @ONLY CONTENT "#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
")
add_library(stb_truetype STATIC ${CMAKE_BINARY_DIR}/generated/stb_truetype.c)
target_include_directories(stb_truetype SYSTEM PUBLIC ${stb_SOURCE_DIR})

# --- sources --------------------------------------------------------------------------------------------------
# Shared code (core, game binding, patches): nothing in it may include src/platform/<os>/.
set(EU4CP_SHARED_SOURCES
  src/core/CompanionMod.cpp
  src/core/Config.cpp
  src/core/FontSheet.cpp
  src/core/GuiLayout.cpp
  src/core/Picture.cpp
  src/core/Hook.cpp
  src/core/Log.cpp
  src/core/Runtime.cpp
  src/core/Session.cpp
  src/core/SettingsCode.cpp
  src/core/Sha256.cpp
  src/core/Shaders.cpp
  src/core/Svg.cpp
  src/core/Update.cpp
  src/core/Version.cpp
  src/game/GameBinding.cpp
  src/game/Dialog.cpp
  src/game/GameTypes.cpp
  src/game/GameFiles.cpp
  src/game/Gui.cpp
  src/patches/Patches.cpp
  src/patches/speed5_frame_interval/FrameInterval.cpp
  src/patches/measure/Measure.cpp
  src/patches/modifiers_fast/Modifiers.cpp
  src/patches/zip_libdeflate/ZipInflate.cpp
  src/patches/music_parallel/MusicParallel.cpp
  src/patches/trigger_ranks/TriggerRanks.cpp
  src/patches/menu_intro/MenuIntro.cpp
  src/patches/borderless_fullscreen/BorderlessFullscreen.cpp
  src/patches/choose_screen/ChooseScreen.cpp
  src/patches/menu_no_restart/MenuNoRestart.cpp
  src/patches/fix_reset_leaks/FixResetLeaks.cpp
  src/patches/fix_subject_modifier_leak/FixSubjectModifierLeak.cpp
  src/patches/settings_menu/MenuEntries.cpp
  src/patches/settings_menu/SettingsMenu.cpp
  src/patches/join_settings/JoinSettings.cpp
  src/patches/choose_font/ChooseFont.cpp
  src/patches/sharp_text/SharpText.cpp
  src/patches/sharp_pictures/SharpPictures.cpp
  src/patches/tall_windows/TallWindows.cpp
  src/patches/ui_scale/UiScale.cpp
  src/patches/update_notice/UpdateNotice.cpp
  src/patches/save_compress/SaveCompress.cpp
  src/patches/save_numbers/SaveNumbers.cpp
  src/patches/diplomacy_change_monthly/DiplomacyChange.cpp
  src/patches/monthly_skip_dead_tags/DeadTags.cpp
  src/patches/estates_monthly_validity/Estates.cpp
  src/patches/tradition_refresh/Tradition.cpp
  src/patches/fix_support_independence_crash/FixSupportIndependence.cpp
  src/patches/autotest/Autotest.cpp
  src/patches/autotest/AutotestScenario.cpp
  src/patches/autotest/UiDriver.cpp)

# Platform layer: implements platform/Platform.h and ResolveBinding() for one OS.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(EU4CP_PLATFORM_SOURCES
    src/platform/linux/ElfSymbols.cpp
    src/platform/linux/PlatformLinux.cpp
    src/game/linux/BindingLinux.cpp)
  set(EU4CP_ENTRY_SOURCE src/platform/linux/Entry.cpp)
elseif(WIN32)
  set(EU4CP_PLATFORM_SOURCES
    src/platform/windows/PlatformWindows.cpp
    src/game/windows/BindingWindows.cpp)
  set(EU4CP_ENTRY_SOURCE
    src/platform/windows/Entry.cpp
    src/platform/windows/VersionProxy.cpp
    src/platform/windows/version.def)
endif()

# The main menu's icons and the fonts to choose from, built into the library: each file as the bytes of a C++ array.
foreach(file gfx/eu4cp_menu_icon.svg gfx/eu4cp_update_icon.svg
             fonts/NotoSerifCondensed-Medium.ttf fonts/NotoSerifCondensed-Bold.ttf
             fonts/NotoSansCondensed-Medium.ttf fonts/NotoSansCondensed-Bold.ttf
             fonts/FiraSansCondensed-Medium.ttf fonts/FiraSansCondensed-Bold.ttf)
  cmake_path(GET file STEM name)
  set(EU4CP_FILE ${CMAKE_CURRENT_SOURCE_DIR}/${file})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${EU4CP_FILE})
  file(READ ${EU4CP_FILE} EU4CP_HEX HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," EU4CP_BYTES "${EU4CP_HEX}")
  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/${name}.inc CONTENT "@EU4CP_BYTES@\n" @ONLY)
endforeach()

# Everything but the entry point, so the tests link the same code the game loads.
add_library(eu4cp_lib STATIC ${EU4CP_SHARED_SOURCES} ${EU4CP_PLATFORM_SOURCES})
target_include_directories(eu4cp_lib PUBLIC src PRIVATE ${CMAKE_BINARY_DIR}/generated)
find_package(Threads REQUIRED) # its own library before glibc 2.34
target_link_libraries(eu4cp_lib PUBLIC safetyhook::safetyhook libdeflate_static monocypher nanosvg stb_truetype Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
  target_link_libraries(eu4cp_lib PUBLIC psapi) # GetProcessMemoryInfo
endif()
set(EU4CP_TEST_VERSION "" CACHE STRING "Build with this version number instead, to try out updating")
if(EU4CP_TEST_VERSION)
  target_compile_definitions(eu4cp_lib PUBLIC EU4CP_VERSION="${EU4CP_TEST_VERSION}")
  set(EU4CP_TEST_UPDATE_KEY "" CACHE STRING "Take updates signed with this public key (hex) instead of the author's")
  if(EU4CP_TEST_UPDATE_KEY)
    target_compile_definitions(eu4cp_lib PRIVATE EU4CP_TEST_UPDATE_KEY="${EU4CP_TEST_UPDATE_KEY}")
  endif()
else()
  target_compile_definitions(eu4cp_lib PUBLIC EU4CP_VERSION="${PROJECT_VERSION}")
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(eu4cp_lib PUBLIC -Wall -Wextra -fvisibility=hidden -fvisibility-inlines-hidden)
endif()

add_library(eu4cp SHARED ${EU4CP_ENTRY_SOURCE})
target_link_libraries(eu4cp PRIVATE eu4cp_lib)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # The game links the system libstdc++; keep ours private so neither sees the other's symbols.
  target_link_options(eu4cp PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -Wl,-z,defs)
elseif(WIN32)
  # version.dll, with nothing of MinGW's runtime to ship beside it.
  set_target_properties(eu4cp PROPERTIES OUTPUT_NAME version PREFIX "")
  target_link_libraries(eu4cp PRIVATE shell32 ole32)
  target_link_options(eu4cp PRIVATE -static -static-libstdc++ -static-libgcc)
endif()

# --- the Linux loader -----------------------------------------------------------------------------------------
# loader/libpops_api.so: loads the patch from the game's folder without a launch option (src/loader/linux/loader.c).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(eu4cp_game_library SHARED src/loader/linux/game_library.c)
  set_target_properties(eu4cp_game_library PROPERTIES OUTPUT_NAME pops_api_game
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader/link)
  add_library(eu4cp_loader SHARED src/loader/linux/loader.c)
  set_target_properties(eu4cp_loader PROPERTIES OUTPUT_NAME pops_api LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/loader
    BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
  target_compile_options(eu4cp_loader PRIVATE -Wall -Wextra -fvisibility=hidden)
  target_link_libraries(eu4cp_loader PRIVATE ${CMAKE_DL_LIBS})
  target_link_options(eu4cp_loader PRIVATE -static-libgcc
    "LINKER:--no-as-needed,$<TARGET_FILE:eu4cp_game_library>,--as-needed")
  add_dependencies(eu4cp_loader eu4cp_game_library)
endif()

# --- tests ----------------------------------------------------------------------------------------------------
if(EU4CP_BUILD_TESTS)
  enable_testing()
  add_executable(eu4cp_tests tests/test_core.cpp)
  target_link_libraries(eu4cp_tests PRIVATE eu4cp_lib)
  target_compile_definitions(eu4cp_tests PRIVATE EU4CP_GAME_DIR="${EU4CP_GAME_DIR}"
                             EU4CP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME eu4cp_tests COMMAND eu4cp_tests)
endif()

# The settings window's translations (see localisation/README.md), installed by settings_menu from next to the library.
add_custom_command(TARGET eu4cp POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/localisation $<TARGET_FILE_DIR:eu4cp>/eu4cp_localisation)
