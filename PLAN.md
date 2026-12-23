# EU4 Community Patch — Plan

Runtime patch for vanilla Europa Universalis IV 1.37.5 (checksum `491d`): performance improvements plus
long-standing bug fixes, ironman/achievement compatible, multiplayer capable when every player runs the patch.

## Credits / licensing

- [EU4Perf](https://github.com/neonbones52/eu4patch) by neonbones52 — GPL-3.0 (since 1.0.4).
- [EU4 Performance Accelerator](https://github.com/nsYW/EU4-Perf-Accelerator) by nsYW — MIT thin layer,
  GPL-3.0 SDK (`algo_core`, `sig_engine`, `engine_core`, `clausewitz_kit`).
- This project is therefore **GPL-3.0**; README credits both, `THIRD_PARTY_NOTICES.txt` lists their code and
  third-party libraries (funchook with diStorm, libdeflate). Each ported patch names its origin.
- Reference clones live in `reference/` (not part of the build).

## Assumptions

- **Ironman:** the game's ironman/achievement gate is the checksum over `checksum_manifest.txt` files
  (`CEU4Application::UpdateChecksumIfNeeded` compares it and calls `CAchievementsManager::SetValidated`; which mods are
  enabled does not matter). We never change files of the game, and the companion mod has none the checksum covers; all
  other changes are in-memory hooks, so the checksum stays `491d`.
- **Version-locked:** only 1.37.5. At start the patch verifies the binary (hash); unknown binary → install nothing,
  game runs vanilla, log says why.
- **No game code is redistributed** — only our hooks.

## Platforms

Native Linux first (game is an unstripped, non-PIE ELF: every function and global by symbol name; its DWARF covers
only the bundled SDL, so game struct layouts come from the disassembly). Windows (`eu4.exe`, MSVC, no symbols → signatures, as the reference patches do) follows. Layout:

```
src/core/        platform-independent: config, logging, patch registry, MP handshake, measurement, patch logic
src/platform/    Platform interface: module/binary identity, symbol/address resolution, hooking, memory, threads
  linux/         LD_PRELOAD loader, ELF symtab resolution, process guard (/proc/self/exe == eu4)
  windows/       version.dll proxy, signature scan (later)
src/game/        GameBinding: per-platform table of functions, variables and field offsets (GameFunctions.inc,
                 GameVariables.inc, GameFields.inc; Linux values in game/linux/, Windows from signatures).
                 Patches only ever see this table, never raw platform details.
src/patches/     one file per patch, written against core + GameBinding
```

Rule: a patch must not `#include` anything under `platform/<os>/`. Where the two compilers inline or lay out code
differently, the patch gets a small per-platform hook adapter, but the logic stays shared.

## Multiplayer

Goal: works in MP when **all** players have the patch, with identical settings.

- Patches are classed:
  - **local** — result-identical, never affect the simulation (save compression, startup, allocator, prefetch,
    `modifiers_fast` once proven bit-identical). Always allowed in MP.
  - **simulation** — change game results or timing (diplomacy/estates/dead-tags scheduling, `tradition_refresh`,
    future gameplay bug fixes). Allowed in MP only when every peer agrees.
  (`days_per_frame`, which would have set the host's pace, was dropped. The speed-5 frame interval only changes how
  often a frame is drawn inside a tick, so it is **local**.)
- **Handshake (done):** with `multiplayer = 1`, `+eu4cp-<patch version>-<settings code>` is appended to the session's
  version (`CSession::SetVersion`). Only players with the same text can join; the rest are refused at the connect
  window. Decided at session start, never mid-game: a session keeps the switches it was made with.
  - The **settings code** (`src/core/SettingsCode.h`) has one bit per switch, five to a character: `7zz1-2`, the part
    after the dash for the `multiplayer.*` switches. The settings window shows it and takes another player's.
  - The game that is refused has the host's version text, so the patch can tell the player why (`join_settings`) and
    take over the host's switches. `tools/test/join_test.sh` plays this through.
- **Cross-platform MP** (Linux ↔ Windows players): simulation patches must give identical results on both builds,
  so their logic lives in shared code and gets tested against both binaries.
- Out-of-sync risk is tested with two local clients (`tools/test/mp_test.sh`: GOG copy hosts, Steam copy joins; each
  records the 140 sync checksums per day, `--desync` proves a difference is caught) before any simulation patch is
  enabled in MP.

## Phases

**0 — Framework (Linux):** CMake project, platform layer, LD_PRELOAD loader (Steam launch option
`LD_PRELOAD=…/libeu4cp.so %command%`, activates only inside `eu4`, not the Paradox launcher), hooking, log, ini,
version guard, measurement mode for benchmarking against vanilla.

**1 — Port performance patches** (re-located in the Linux binary from symbols + disassembly; byte signatures/offsets
don't carry over from MSVC). Each patch that replaces game code gets an in-process self-test against the game's own
function (`tools/test/selftest.sh <name>`), mutation-tested to prove it catches differences.

Status: done — `speed5_frame_interval`, `modifiers_fast` (self-test: 6000 cases identical, no scenario slower than
the game), `zip_libdeflate` (EU4Perf `startup_zip`; self-test on 160 DLC zip files × 5 read patterns; also frees
shadow copies EU4Perf kept after a backward seek). Order chosen from the Linux profiles:
1. `modifiers_fast` tuning + `GetModifiers` shortcut — done.
2. startup and saves — startup profile (14.4 s to menu): ~2.6 s main-thread zip inflate (→ `zip_libdeflate`),
   ~1.7 s trigger optimisation, picture verifier spinning a core, MD5 checksum thread. Done: 14.4 → ~11.2 s
   (+ ~1.5 s intro skipped). Picture verifier / checksum contention cost the Linux main thread ~0.05 s: deferred to
   the Windows port.
   Saves (ironman autosave profile, 2026-12-07): ~600 ms main thread per autosave: ~190 ms zlib deflate
   (→ `save_compress`, off until a patched save loads in an unpatched game), ~76 ms writing, ~55 ms numbers printed
   and parsed back (→ `save_numbers`: in the CToken constructors and CWriter::Write, so every call site; same
   bytes). Result (2026-12-07): autosave ~510 ms vanilla -> 258 ms. Left (perf): memcpy 41 ms (millions of small
   WriteData copies), save checksum 26 ms (must stay identical), save_numbers' own hooks ~44 ms, WriteData 19 ms;
   diffuse, stopped here. Loading via libdeflate (same bytes) not done yet.
   Done: `music_parallel` (EU4Perf `startup_music`, plus a guard for reloaded tracks; verify launch: 0 of 139
   differ), `trigger_ranks` (the game's lookup only ever ranks childless triggers - libstdc++ set == compares
   unique_ptrs by address - so EU4Perf's structural numbering would differ; ours matches, self-tested).
   Not touched: the DLC ownership check (MD5 of every DLC archive on some launches, ~1.9 s) - DLC protection.
3. MP handshake, then simulation patches — only after the user has seen the drawbacks write-up.
1. local: saves (parallel compression, libdeflate load), startup, `modifiers_fast`, allocator (mimalloc, THP
   instead of Windows large pages), prefetch, speed-5 frame interval.
2. simulation: diplomacy-change monthly, estates monthly validity, skip dead tags (defaults as EU4Perf);
   `tradition_refresh` off by default.
3. dropped on Linux: Windows-heap and D3D9-specific items (Linux renders with OpenGL).

**2 — Return to menu without restart:** with REA, trace callers of `CApplication::Restart`/`DoRestart` from the
"return to menu" path and find what the restart avoids (likely missing teardown of global game state). If an
in-process reset is feasible, hook it (works in MP too). Fallback: fast restart — skip the launcher on relaunch,
rely on Phase 1 startup gains.

**3 — Windows:** version.dll proxy + signature-based GameBinding, same patches; then cross-platform MP testing.
- Done: MinGW-w64 cross-build (`cmake/mingw-w64.cmake`), `version.dll` with all 17 exports forwarded to System32,
  start-up from the exe's entry point (outside the loader lock, before the game's code), the pattern scanner, the
  GOG Windows build registered. `tools/test/selftest.sh --copy win` runs it under Wine unattended; the game reaches
  the menu with checksum 491d.
- GOG ships `eu4.pdb` next to the Windows `eu4.exe`, for exactly that build: every function's name and address and
  every class's layout. `tools/reverse/winpdb.py` looks them up, `tools/reverse/winsig.py --make` turns an address
  into a pattern. The patch itself still finds everything by pattern.
- Next: the patterns (EU4Perf's `SigTable.inc` first) and the MSVC field offsets, patch by patch; then patterns for
  what EU4Perf does not cover (return to menu, leak fixes, settings menu, the autotest driver).
- Done (2026-12-22): every patch runs on the GOG Windows build, including the gameplay patches and the multiplayer
  handshake; `tools/test/mp_test.sh` plays Linux against Windows (either side hosting), in sync with every gameplay
  patch on.
- Done (2026-12-22): Steam's Windows build (depot 236852). It has no DRM wrapper, but is a build of its own with some
  classes laid out differently: its rows are in `src/game/windows/WindowsSteam.inc`. Tested with
  Proton, also as the guest of a Linux host with every gameplay patch on (in sync).

**4 — Easy installation (Linux and Windows):** a player should not have to edit launch options by hand.
- Done (2026-12-22): one command in a terminal ([install.sh](install.sh), [install.ps1](install.ps1)) that installs,
  updates and uninstalls, for Steam, GOG and Proton, and changes no game file; releases built by a workflow. Not yet:
  a first release, a run on a real Windows computer.
- Done (2026-12-22): the companion mod ([mod/](mod/README.md)). It keeps the checksum; once it has been enabled,
  disabling it switches the whole patch off; it names the newest version, so the patch can say it is outdated. Not yet:
  uploading it to the Workshop.
- Built, but not for players yet: the mod carries the patch itself (`src/core/Update.h`), installed after the player
  clicks the update icon in the main menu and says yes. It works only with `EU4CP_TEST_UPDATES=1` until updates are signed. Tested on Linux and
  Windows (GOG): `tools/test/update_test.sh`, `update_win_test.sh`.

**5 — Docs:** README (install, credits, ironman/MP notes), per-patch docs like EU4Perf's `docs/PATCHES.md`.
