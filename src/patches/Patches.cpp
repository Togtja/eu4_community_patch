#include "patches/Patches.h"

namespace eu4cp {

const char* PatchClassName(PatchClass cls) {
  switch (cls) {
    case PatchClass::Diagnostic: return "diagnostic";
    case PatchClass::Local: return "local";
    case PatchClass::Simulation: return "simulation";
    case PatchClass::HostPace: return "host-pace";
  }
  return "?";
}

namespace {

constexpr GameFn kMeasureNeeds[] = {GameFn::CGameState_HandleDailyTick, GameFn::CGameState_MonthlyUpdate};

constexpr GameVar kFrameIntervalVars[] = {GameVar::gGameSpeedRenderInterval};

constexpr GameFn kModifiersNeeds[] = {GameFn::CModifier_AddAssign, GameFn::CModifier_ElementsEmplaceBack,
                                      GameFn::CModifier_AddedGrowInsert, GameFn::CCountryCachedData_GetModifiers};
constexpr GameField kModifiersFields[] = {
    GameField::CModifier_bDense,   GameField::CModifier_AddedBegin,     GameField::CModifier_AddedEnd,
    GameField::CModifier_AddedCap, GameField::CModifier_Elements,       GameField::CModifier_ElementsData,
    GameField::CModifier_ElementsCapacity, GameField::CModifier_ElementsSize,
    GameField::CCountryCachedData_Modifiers, GameField::CCountryModifiers_State};

constexpr GameFn kZipNeeds[] = {GameFn::PhysFS_ZIP_read, GameFn::PhysFS_ZIP_destroy, GameFn::PHYSFS_setErrorCode};
constexpr GameField kZipFields[] = {
    GameField::PhysfsIo_Opaque,         GameField::PhysfsIo_Read,            GameField::PhysfsIo_Seek,
    GameField::PhysfsIo_Tell,           GameField::PhysfsIo_Destroy,         GameField::ZipFileInfo_Entry,        GameField::ZipFileInfo_ArchiveIo,
    GameField::ZipFileInfo_CompressedPos, GameField::ZipFileInfo_UncompressedPos, GameField::ZipFileInfo_AvailIn,
    GameField::ZipFileInfo_TotalOut,    GameField::ZipEntry_Offset,          GameField::ZipEntry_GeneralBits,
    GameField::ZipEntry_CompressionMethod, GameField::ZipEntry_CompressedSize, GameField::ZipEntry_UncompressedSize};

constexpr GameFn kMusicNeeds[] = {GameFn::AudioMusicCreate, GameFn::AudioMusicOpen, GameFn::AudioMusicClose,
                                   GameFn::NAssetFactoryAudio_LoadAssetsAudio};
constexpr GameField kMusicFields[] = {GameField::SMusicDesc_Path, GameField::SMusicDesc_Size,
                                      GameField::SMusicDesc_ResultBegin, GameField::SMusicDesc_ResultEnd};

constexpr GameFn kTriggerNeeds[] = {GameFn::CTriggerDataBase_OptimizeTriggers,
                                     GameFn::CTriggerOptimizer_GetProfileGuidedRank};
constexpr GameField kTriggerFields[] = {
    GameField::CTrigger_Children,        GameField::CTrigger_ChildCount,          GameField::CTrigger_Token,
    GameField::STriggerNode_Token,       GameField::STriggerNode_ChildListHead,   GameField::TriggerSetNode_Child,
    GameField::TriggerOptimizer_ProfileListHead, GameField::TriggerOptimizer_ProfileCount,
    GameField::TriggerProfileNode_Key,   GameField::TriggerProfileNode_Rank};

constexpr GameFn kMenuIntroNeeds[] = {GameFn::NDefines_LoadDefines};
constexpr GameVar kMenuIntroVars[] = {GameVar::NFrontend_TIME_FROZEN, GameVar::NFrontend_GUI_START_MOVE_TIME,
                                      GameVar::NFrontend_FADE_IN_DONE_TIME};

const PatchDef kPatches[] = {
    {
        .key = "measure",
        .description = "Log game speed per month to eu4cp.log and eu4cp_measure.csv (for benchmarking)",
        .cls = PatchClass::Diagnostic,
        .defaultOn = false,
        .needs = kMeasureNeeds,
        .declareOptions = measure::DeclareOptions,
        .install = measure::Install,
    },
    {
        // From EU4Perf (neonbones52): speed5_frame_interval.
        .key = "speed5_frame_interval",
        .description = "At speed 5, draw an in-between frame during a long tick every [speed5_frame_interval] "
                       "seconds instead of every 0.05 s (more time for the simulation)",
        // Render cadence only: the simulation is untouched, so it is safe in multiplayer.
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needsVars = kFrameIntervalVars,
        .declareOptions = frame_interval::DeclareOptions,
        .install = frame_interval::Install,
    },
    {
        // Idea from EU4Perf (neonbones52) and EU4 Performance Accelerator (nsYW); code written for the Linux build.
        .key = "modifiers_fast",
        .description = "Add modifiers into each other (CModifier::operator+=) without the per-element linear search, "
                       "and read a country's modifiers without a thread-local lookup; same results",
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needs = kModifiersNeeds,
        .needsFields = kModifiersFields,
        .install = modifiers_fast::Install,
    },
    {
        // From EU4Perf (neonbones52): startup_zip.
        .key = "zip_libdeflate",
        .description = "Inflate files read from zip archives (DLC music, meshes) with libdeflate in one call "
                       "instead of miniz 16 KB at a time; same bytes, faster startup",
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needs = kZipNeeds,
        .needsFields = kZipFields,
        .declareOptions = zip_libdeflate::DeclareOptions,
        .install = zip_libdeflate::Install,
        .report = zip_libdeflate::Report,
    },
    {
        // From EU4Perf (neonbones52): startup_music.
        .key = "music_parallel",
        .description = "At start-up, read the music files' length and format on worker threads instead of the main "
                       "thread; the same four values end up in each track",
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needs = kMusicNeeds,
        .needsFields = kMusicFields,
        .declareOptions = music_parallel::DeclareOptions,
        .install = music_parallel::Install,
        .report = music_parallel::Report,
    },
    {
        // From EU4Perf (neonbones52): startup_triggers.
        .key = "trigger_ranks",
        .description = "At start-up, give each trigger its profile-guided rank without copying its whole subtree "
                       "for the lookup; same ranks",
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needs = kTriggerNeeds,
        .needsFields = kTriggerFields,
        .install = trigger_ranks::Install,
        .report = trigger_ranks::Report,
    },
    {
        .key = "menu_intro",
        .description = "Skip the main menu's intro (camera hold, panels sliding in, fade-in); [menu_intro] scale "
                       "brings it back (1 = as the game). In memory only, defines.lua is untouched",
        // Main-menu presentation only (the three defines are read by CFrontEnd alone).
        .cls = PatchClass::Local,
        .defaultOn = true,
        .needs = kMenuIntroNeeds,
        .needsVars = kMenuIntroVars,
        .declareOptions = menu_intro::DeclareOptions,
        .install = menu_intro::Install,
    },
};

}  // namespace

std::span<const PatchDef> AllPatches() { return kPatches; }

}  // namespace eu4cp
