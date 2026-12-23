# The companion mod

A launcher mod with the newest version's number (`eu4cp/release.txt`) and a notice for the main menu. It has no file
the game's checksum covers, so ironman achievements and multiplayer stay as they are.

- **Switch:** once the mod has been enabled, the patch runs only while it is, in the playset the game is started with.
  Never enabled, or `follow_mod = 0` in `eu4cp.ini`: the patch does not care about the mod.
- **New versions:** Steam updates the mod, so the patch can say when it is older ([update_notice](../src/patches/update_notice)).
- **Not running:** a band in the main menu says that the patch is not on and points to the mod's page. A running patch hides the band, so it shows when the patch is not installed or has switched itself off. It is an
  interface file of its own ([00_eu4cp_not_running.gui](interface/00_eu4cp_not_running.gui)), so it does not clash with
  mods that replace the game's.
- **Updates:** the published mod also carries the patch's files. A mod cannot run code, so the first install is the
  [installer's](../README.md#install); after that the running patch installs a newer version from here once the player
  agrees, and only with the author's signature ([Update.h](../src/core/Update.h)).

How the patch reads it: [CompanionMod.h](../src/core/CompanionMod.h). For a release, the versions in `descriptor.mod` and
`release.txt` must be the one in `CMakeLists.txt`; a unit test checks it.

## Releasing

```
tools/release/release.sh 0.2.0 "What is new"
```

It sets the version, pushes the tag, waits until GitHub has built and published the packages, and signs and uploads the
mod. It needs the signing key, `gh` logged in with any account, and `steamcmd`. With the repository secret
`VIRUSTOTAL_API_KEY` the release also links to virus scans. The first upload to the Workshop is visible only to its author,
until that is changed on its page.
