# settings_menu

The patch's settings, opened from the main menu and from the menu in a running game.

Writes `interface/eu4cp.gui` and the localisation files into `<data folder>/ui` and mounts that folder at the lowest
priority. Its "Community Patch" buttons (`MenuEntries.cpp`) open a `CEU3Dialog` with a checkbox per switch, saved
back to `eu4cp.ini`; a hook on the dialog's tooltip function supplies the tooltips. The UI folders are outside the
checksum, and the log shows the checksum result every run.

An icon beside the main menu's button shows that the patch is running; its tooltip has the version, and a click opens
the settings. Another picture takes its place when there is an update ([update_notice](../update_notice), [gfx/](../../../gfx)).

- Results: interface only; changes apply at the next start. Default on.
