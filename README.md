# EU4 Community Patch

A runtime patch for vanilla **Europa Universalis IV 1.37.5** (`491d`): performance work and fixes for long-standing
bugs. No game files are changed, so the checksum, ironman and achievements are unaffected. Multiplayer is supported
when every player runs the patch with the same settings (in progress, see [PLAN.md](PLAN.md)).

Status: **early development**. Native Linux works; the Windows build (`version.dll`, cross-built with MinGW-w64)
runs every patch in the GOG and Steam Windows games (`borderless_fullscreen` is Linux only), and a Linux and a Windows
player can play together, also with the gameplay patches on (`multiplayer = 1`).

Each patch lives in `src/patches/<name>/` with a short README on how it works.

| Patch | Default | What it does |
|---|---|---|
| `speed5_frame_interval` | on | At speed 5, an in-between frame during a long tick every 0.25 s instead of 0.05 s; a waiting key press, click or wheel turn still gets a frame at once (`input_draw`, idea from Bellows' `frame_pacing`) |
| `modifiers_fast` | on | `CModifier::operator+=` without the per-element linear search; same result (self-tested against the game's own code). Counting a ship's cannons (monthly fleet score, AI naval checks) merges only the 8 modifier types the count reads (`cannon_count`, idea from Bellows' `cannon_merge`; checked in game: same count for every ship) |
| `zip_libdeflate` | on | Files read from zip archives (DLC music, meshes) are inflated by libdeflate in one call instead of miniz 16 KB at a time; same bytes (self-tested on the game's DLC zips). From EU4Perf's `startup_zip` |
| `music_parallel` | on | At start-up, the music tracks' length and format are read on worker threads instead of the main thread; same values (checked with `verify = 1`). From EU4Perf's `startup_music` |
| `trigger_ranks` | on | At start-up, each trigger gets its profile-guided rank without the game copying its whole subtree first; same ranks (self-tested against the game's lookup). Idea from EU4Perf's `startup_triggers` |
| `save_compress` | on | Compresses saves on several threads with the game's own zlib (autosave stutter ~190 ms → ~30 ms of compression). The compressed bytes differ from vanilla's; the unpacked content, CRC and save checksum are the same. Self-test: the game's own `inflate` gives back every input; ironman round trip patched → unpatched → patched checked. Idea: EU4 Performance Accelerator (nsYW), EU4Perf (neonbones52) |
| `save_numbers` | on | Writes the ~2 million numbers in a binary save without `sprintf` to text and `atoi` back (faster `CToken` constructors and `CWriter::Write`). Same tokens, same save bytes: self-test on ~966k cases through binary and text writers, plus an in-game `verify` option. Idea: EU4Perf (neonbones52) |
| `borderless_fullscreen` | on | Linux only: the borderless window is made as SDL's fullscreen desktop window, so a taskbar or panel is not drawn over it |
| `choose_screen` | on | Adds the screen the game opens on to the game's video settings; the unpatched game always opens on the main one |
| `ui_scale` | on | The whole interface larger on a 2K or 4K screen, with any mod: the game's own GUI scale (video settings) set to suit the resolution, unless you chose one there |
| `tall_windows` | on | Windows with lists use the height of a 2K or 4K screen, those of mods too: the peace window shows about 16 provinces instead of 5, the Holy Roman Empire's all princes |
| `choose_font` | on | A row in the game's accessibility settings: the font of the interface's text, at first one that is easier to read, as wide as the game's own; also for mods that use the game's fonts |
| `sharp_text` | on | Sharp text when the game's GUI scale (video settings) is above 1, for 2K and 4K screens: letters come from larger copies of the game's or a mod's fonts |
| `sharp_pictures` | on | Clean icons, frames and flags when the game's GUI scale (video settings) is above 1, instead of jagged ones, those of mods too: changes how the interface's shaders sample pictures |
| `menu_intro` | on | Skips the main menu's ~1.5 s intro animation (`menu_intro.scale`: 0 = none, 1 = as the game); memory only, `defines.lua` untouched |
| `menu_no_restart` | on | "Exit to main menu" returns to the menu in the same process instead of restarting the game; a game continued afterwards is the same as one from a fresh start (checked value by value after 30 days). Resets what the game leaves behind (console and tutorial switches, the AI's strength caches, the null ruler, heir and consort); turns on `fix_reset_leaks`; multiplayer stays available unless `-nudge`, a Random New World / custom nation, or a console command not yet cleared was used (324 of 375 commands are cleared by round-trip tests or a scan; reload and file commands, `canals` and `great_project` are not). Then the Multiplayer button's tooltip names the command, and a click offers a restart. Findings from Hamweard |
| `fix_reset_leaks` | on | Frees what the game's world reset (exit to menu without restarting, loading a save) never deletes: idea group tables, war-history battles, rulers/heirs/consorts read from the save, estate influence/loyalty changes, leaders, rebel factions, AI army agents, trade node definitions and centre-of-trade modifiers, plus each unloaded texture's click mask and the pan gesture each text box leaves (also in normal play). On the 1720 save one exit to the menu kept 10.8 MB before; now about 0.14 MB. Several of these follow Hamweard; memory only. Always on while `menu_no_restart` is |
| `fix_subject_modifier_leak` | on | Frees the per-subject modifiers the game allocates at each overlord modifier recalculation and never frees (found by Hamweard); memory only |
| `fix_support_independence_crash` | on in single player | Fixes a use-after-free crash when an overlord is annexed while its subject has independence supporters |
| `diplomacy_change_monthly`, `monthly_skip_dead_tags`, `estates_monthly_validity`, `tradition_refresh` | off | Gameplay-changing speedups (from EU4Perf), each with its drawback described in `eu4cp.ini` and the in-game menu |
| `update_notice` | on | Changes the patch's icon in the main menu when a newer version is out; a click on it offers the update, if the companion mod is used (see [Install](#install)); the patch never goes online |
| `join_settings` | on | Says why a multiplayer game could not be joined when the patch's settings are the reason, shows the host's settings code and takes it over if you want |
| `settings_menu` | on | A "Community Patch" button in the main menu and in the menu of a running game, with every option, tooltips, codes to share your settings and translations (`localisation/`); the game's checksum is unchanged |
| `measure` | off | Game speed per month to `eu4cp.log` and `eu4cp_measure.csv`, for benchmarking |

## Install

Close the game first. The command finds the Steam and GOG game by itself, shows what is installed and asks whether to
install, update or uninstall. It only adds files to the game's folder and changes none of the game's own, and no launch
option is needed.

**Linux** (also for the Windows game under Proton), in a terminal:

```sh
curl -fsSL https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.sh | bash
```

**Windows**, in PowerShell:

```powershell
irm https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.ps1 | iex
```

**The companion mod** ([mod/](mod/README.md), optional) is a launcher mod that keeps the game's checksum. With it the
patch follows the launcher: once the mod has been enabled, the patch runs only while it is enabled in the playset you
start with. It also lets the patch tell you when a newer version is out. `follow_mod = 0` in `eu4cp.ini` ignores it.

**Without questions** (`--install`, `--update`, `--uninstall`, `--status`; on Windows `-Install` and so on):

```sh
curl -fsSL https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.sh | bash -s -- --update
```
```powershell
& ([scriptblock]::Create((irm https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.ps1))) -Update
```

**Checking a download:** the [releases](https://github.com/Togtja/eu4_community_patch/releases) are built by GitHub from this
source code, which `gh attestation verify FILE --repo Togtja/eu4_community_patch` proves (from the version after 0.1.0), and
link to virus scans of their files.

Uninstalling keeps your settings in the game's user folder (`eu4cp/`). `--help` on Linux, and the first lines of
[install.ps1](install.ps1), list the other options, such as the game's folder.

## Linux (native build)

Build (needs GCC or Clang, CMake ≥ 3.25, Ninja):

```sh
cmake -S . -B build -G Ninja -DEU4CP_GAME_DIR="$HOME/.local/share/Steam/steamapps/common/Europa Universalis IV"
cmake --build build
./build/eu4cp_tests
```

`tools/test/selftest.sh` runs every patch self-test, in the real game binary under gdb (about 10 s, no Steam): each
compares a patch that should give the game's own results with the game's code, and the script fails if one differs.
`--copy win` does the same in the Windows game under Wine. All scripts: [tools/README.md](tools/README.md).

Code quality: `tools/lint.sh` checks the style (clang-format, `.clang-format`), bug-prone code (clang-tidy,
`.clang-tidy`) and runs Cppcheck; `tools/lint.sh --fix` reformats first. It needs clang-format, clang-tidy and
cppcheck, and a configured `build/`.

Tests in the game, without clicks: `tools/test/autotest.sh [--copy steam|gog|win|steamwin] <save> [days]` starts the game with
the library, continues the save, runs it at speed 5 and quits. `--copy win` runs the GOG Windows game under Wine (setup
in `tools/test/lib/game.sh`); that copy has no DLCs, so it uses saves without them: `tools/test/autotest.sh --copy gog
--new-game --save-as eu4cp_test_nodlc 5` makes one. `--copy steamwin` runs Steam's Windows game with Proton. `tools/test/headless.sh <command>` runs any of these in an invisible
desktop (KDE), also while the screen is asleep. `tools/test/mp_test.sh [days]` runs a passworded multiplayer game
between the GOG copy (host, with `-hardoos`) and the Steam copy (guest), driven through the game's own menus, and
reports any player that went out of sync. It needs a GOG copy logged in once to a second Paradox account.
`--guest-copy win` or `--host-copy win --guest-copy gog` puts the GOG Windows game on that side (Linux and Windows in
one game); log that copy in once too, with another account.

To install a build of your own: `tools/release/package.sh linux && ./install.sh --from dist`. How the game loads it is in
[src/loader/linux/loader.c](src/loader/linux/loader.c). For a single start, `LD_PRELOAD=/path/to/libeu4cp.so ./eu4` works
too (no spaces in the path).

`eu4cp.ini`, `eu4cp.log` and `eu4cp_measure.csv` are created in
`~/.local/share/Paradox Interactive/Europa Universalis IV/eu4cp/` (the game's user folder: Steam's runtime container
can mount the library's own folder read-only).

**Settings:** `eu4cp.ini` has one section per topic (`[performance]`, `[startup]`, `[diagnostics]`). Each patch has
an on/off line (`music_parallel = 1`), followed by its own options (`music_parallel.verify = 0`). The patch rewrites
the file in this layout when the game starts: your values are kept (also from the older layout), comments you add are
not. Settings this version does not know are kept as comments at the end.

The settings window in the game (main menu, or the menu while playing) changes most of them at once, without a restart;
the few that only work while the game starts are marked `*`. A change to the file itself counts from the next start.

If the game binary is not the exact build the patch was made for, nothing is installed and the log says so.

## Credits

This project builds on two earlier EU4 performance patches (Windows):

- [EU4Perf](https://github.com/neonbones52/eu4patch) by neonbones52 (GPL-3.0)
- [EU4 Performance Accelerator](https://github.com/nsYW/EU4-Perf-Accelerator) by nsYW (MIT layer, GPL-3.0 SDK)
- [Bellows](https://github.com/happy-dwarf-team/bellows) and [Hamweard](https://github.com/happy-dwarf-team/hamweard)
  by the Happy Dwarf Team (MIT); Hamweard builds on [EU4 Menu Patch](https://github.com/YozoraTempest/EU4-Menu-Patch)
  by VulonLok (MIT)

Third-party code: [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

## License

GPL-3.0, see [LICENSE](LICENSE).

Not affiliated with or endorsed by Paradox Interactive. Europa Universalis is a trademark of Paradox Interactive AB.
