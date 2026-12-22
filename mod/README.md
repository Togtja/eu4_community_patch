# The companion mod

A launcher mod with the newest version's number (`eu4cp/release.txt`) and a notice for the main menu. It has no file
the game's checksum covers, so ironman achievements and multiplayer stay as they are.

- **Switch:** once the mod has been enabled, the patch runs only while it is, in the playset the game is started with.
  Never enabled, or `follow_mod = 0` in `eu4cp.ini`: the patch does not care about the mod.
- **New versions:** Steam updates the mod, so the patch can say when it is older ([update_notice](../src/patches/update_notice)).
- **Not running:** a band in the main menu says that the patch is not on and points to the mod's page. A running patch hides the band, so it shows when the patch is not installed or has switched itself off. It is an
  interface file of its own ([00_eu4cp_not_running.gui](interface/00_eu4cp_not_running.gui)), so it does not clash with
  mods that replace the game's.
- It does not contain the patch: a mod cannot run code. The patch comes from the [installer](../README.md#install).

How the patch reads it: [CompanionMod.h](../src/core/CompanionMod.h). For a release, the versions in `descriptor.mod` and
`release.txt` must be the one in `CMakeLists.txt`; a unit test checks it. Upload the mod after the release is published.
