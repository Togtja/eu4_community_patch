# Tools

`lint.sh` checks the code style and runs the static checks (`--fix` reformats). Each script explains its options at its
top.

## `test/`: tests in the real game

| Script | What it does |
|---|---|
| `selftest.sh` | Compares patches with the game's own code before the game starts; `--load` only loads the patch and shows its log |
| `autotest.sh` | Plays a save (or a new game) for some days without clicks, or clicks through the menus (`--ui`, `--menu`: no game); the scripts below are built on it |
| `autotest_compare.sh` | Speed of two settings, in alternating runs |
| `menu_roundtrip.sh` | Is a game continued after "exit to menu" the same as a fresh one? |
| `leak_per_exit.sh` | Memory that each exit to the menu keeps |
| `mod_test.sh` | The companion mod in the game: the icon about a new version, the off switch, ironman |
| `update_test.sh` | The companion mod bringing an update: install it, restart into it, and when it must not be installed |
| `update_win_test.sh` | The same in the Windows game, whose `version.dll` is in use while it is replaced |
| `play.sh` | To play this build by hand, with or without mods, in a user folder of its own |
| `try_mod.sh` | To try the companion mod by hand, in a sandbox with a copy of the game: without the patch, and with an outdated one |
| `windows-vm/run.sh` | `install.ps1` on real Windows, in a VirtualBox VM made with Vagrant |
| `join_test.sh` | Joining a host with other multiplayer settings: told why, takes them over, joins again, gets in |
| `live_test.sh` | Settings switched in a running game: they act, and the "same results" patches leave the game the same |
| `mp_test.sh` | Two games in multiplayer (Linux or Windows on either side): do they stay in sync? |
| `headless.sh` | Put before any of these to run it in an invisible desktop |

`selftest.sh` and `autotest.sh` take `--copy steam|gog|win|steamwin`; the Windows games (GOG's, Steam's) run under
Wine. `lib/` holds what the
scripts share; `lib/game.sh` has the game folders and the setup for Wine.

## `reverse/`: finding things in the Windows game

| Script | What it does |
|---|---|
| `winpdb.py` | Looks up functions, addresses and class layouts in GOG's `eu4.pdb` |
| `winsig.py` | Makes and checks the byte patterns of `src/game/windows/WindowsSigs.inc` |
| `wincompare.py` | Compares two Windows builds function by function for those rows (field offsets and code offsets included) |

## `release/`: the files players download

| Script | What it does |
|---|---|
| `release.sh` | Releases a version, start to end: version number, tag, GitHub, Workshop. The scripts below are its parts |
| `package.sh` | Builds `dist/`: the Linux and Windows packages and their checksums |
| `package_in_docker.sh` | The Linux package as releases have it, built on an old system so it runs on older ones; `.github/workflows/release.yml` uses it |
| `package_mod.sh` | Puts the companion mod together with the packages in `dist/`, which it then carries |
| `upload_mod.sh` | Uploads that mod to the Steam Workshop with `steamcmd`; the page's text is `workshop.txt` |
| `test_install.sh` | Tests `install.sh` against made-up home folders, with the packages in `dist/` (a few seconds) |
