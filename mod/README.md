# The companion mod

A launcher mod with nothing in it but `eu4cp/release.txt`, the newest version of the patch. It has no file the game's
checksum covers, so ironman achievements and multiplayer stay as they are.

- **Switch:** once the mod has been enabled, the patch runs only while it is, in the playset the game is started with.
  Never enabled, or `follow_mod = 0` in `eu4cp.ini`: the patch does not care about the mod.
- **New versions:** Steam updates the mod, so the patch can say when it is older ([update_notice](../src/patches/update_notice)).
- It does not contain the patch: a mod cannot run code. The patch comes from the [installer](../README.md#install).

How the patch reads it: [CompanionMod.h](../src/core/CompanionMod.h). For a release, the versions in `descriptor.mod` and
`release.txt` must be the one in `CMakeLists.txt`; a unit test checks it. Upload the mod after the release is published.
