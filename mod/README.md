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

After publishing a release on GitHub:

```
gh release download v0.1.0 -D dist --clobber && (cd dist && sha256sum -c SHA256SUMS)
tools/release/package_mod.sh ~/eu4cp_mod      # asks for the key's password
tools/release/upload_mod.sh ~/eu4cp_mod STEAM_LOGIN_NAME
```

The first upload is visible only to its author, until that is changed on its Workshop page. To try a version before players
get it, publish it on GitHub as a pre-release: the installers take that only with `--version` (`-Version`).
