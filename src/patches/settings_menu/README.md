# settings_menu

The patch's settings, opened from the main menu and from the menu in a running game.

Writes `interface/eu4cp.gui` and the localisation files into `<data folder>/ui` and mounts that folder at the lowest
priority. Its "Community Patch" buttons (`MenuEntries.cpp`) open a `CEU3Dialog` with a checkbox per switch, saved
back to `eu4cp.ini`; a hook on the dialog's tooltip function supplies the tooltips. The UI folders are outside the
checksum, and the log shows the checksum result every run.

An icon beside the main menu's button shows that the patch is running; its tooltip has the version, and a click opens
the settings. Another picture takes its place when there is an update ([update_notice](../update_notice), [gfx/](../../../gfx)).

The two fields at the bottom show the ticks as [codes](../../core/SettingsCode.h): everything (`fgfzz1-2`), and
the multiplayer switches alone (`2`). A click selects the code for Ctrl+C; another player's code typed or pasted there sets the ticks.

Save switches the patches at once, also in a running game. Those that only work while the game starts are marked `*` and
wait for the next start (`PatchDef::live`); after changing one, a dialog offers to restart now.

- Results: interface only. Default on.
