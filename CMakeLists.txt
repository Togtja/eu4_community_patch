cmake_minimum_required(VERSION 3.25)
project(eu4cp VERSION 0.1.0 LANGUAGES C CXX)

# EU4 Community Patch: runtime patch library loaded into the game process.
#   Linux:   libeu4cp.so, loaded with LD_PRELOAD.
#   Windows: version.dll proxy (not implemented yet, see PLAN.md).

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(EU4CP_BUILD_TESTS "Build the offline tests" ON)
set(EU4CP_GAME_DIR "" CACHE PATH "EU4 install folder; tests that read the game binary use it")

# --- third party ----------------------------------------------------------------------------------------------
include(FetchContent)
set(FUNCHOOK_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(FUNCHOOK_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(FUNCHOOK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FUNCHOOK_INSTALL OFF CACHE BOOL "" FORCE)
set(FUNCHOOK_DISASM distorm CACHE STRING "" FORCE)
FetchContent_Declare(funchook
  GIT_REPOSITORY https://github.com/kubo/funchook.git
  GIT_TAG v1.1.3
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(funchook)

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

# --- sources --------------------------------------------------------------------------------------------------
# Shared code (core, game binding, patches): nothing in it may include src/platform/<os>/.
set(EU4CP_SHARED_SOURCES
  src/core/Config.cpp
  src/core/Hook.cpp
  src/core/Log.cpp
  src/core/Runtime.cpp
  src/core/Session.cpp
  src/core/Sha256.cpp
  src/core/Version.cpp
  src/game/GameBinding.cpp
  src/patches/Patches.cpp
  src/patches/FrameInterval.cpp
  src/patches/Measure.cpp
  src/patches/Modifiers.cpp
  src/patches/ZipInflate.cpp
  src/patches/MusicParallel.cpp
  src/patches/TriggerRanks.cpp
  src/patches/MenuIntro.cpp
  src/patches/MenuNoRestart.cpp
  src/patches/FixResetLeaks.cpp
  src/patches/FixSubjectModifierLeak.cpp
  src/patches/SettingsMenu.cpp
  src/patches/SaveCompress.cpp
  src/patches/SaveNumbers.cpp
  src/patches/DiplomacyChange.cpp
  src/patches/DeadTags.cpp
  src/patches/Estates.cpp
  src/patches/Tradition.cpp
  src/patches/FixSupportIndependence.cpp
  src/patches/Autotest.cpp
  src/patches/AutotestScenario.cpp)

# Platform layer: implements platform/Platform.h and ResolveBinding() for one OS.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(EU4CP_PLATFORM_SOURCES
    src/platform/linux/ElfSymbols.cpp
    src/platform/linux/PlatformLinux.cpp
    src/game/linux/BindingLinux.cpp)
  set(EU4CP_ENTRY_SOURCE src/platform/linux/Entry.cpp)
elseif(WIN32)
  message(FATAL_ERROR "Windows platform layer not implemented yet (PLAN.md phase 3)")
endif()

# Everything but the entry point, so the tests link the same code the game loads.
add_library(eu4cp_lib STATIC ${EU4CP_SHARED_SOURCES} ${EU4CP_PLATFORM_SOURCES})
target_include_directories(eu4cp_lib PUBLIC src)
target_link_libraries(eu4cp_lib PUBLIC funchook-static libdeflate_static ${CMAKE_DL_LIBS})
target_compile_definitions(eu4cp_lib PUBLIC EU4CP_VERSION="${PROJECT_VERSION}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(eu4cp_lib PUBLIC -Wall -Wextra -fvisibility=hidden -fvisibility-inlines-hidden)
endif()

add_library(eu4cp SHARED ${EU4CP_ENTRY_SOURCE})
target_link_libraries(eu4cp PRIVATE eu4cp_lib)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # The game links the system libstdc++; keep ours private so neither sees the other's symbols.
  target_link_options(eu4cp PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -Wl,-z,defs)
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
