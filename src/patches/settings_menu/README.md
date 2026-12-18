# settings_menu

The patch's settings in the game's Options, Game tab.

Writes `interface/eu4cp.gui` and the localisation files into `<data folder>/ui` and mounts that folder at the lowest
priority. It adds a "Community Patch" button to the tab, which opens a `CEU3Dialog` with a checkbox per switch, saved
back to `eu4cp.ini`; a hook on the dialog's tooltip function supplies the tooltips. The UI folders are outside the
checksum, and the log shows the checksum result every run.

- Results: interface only; changes apply at the next start. Default on.
