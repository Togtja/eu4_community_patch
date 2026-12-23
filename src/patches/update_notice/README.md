# update_notice

Says in the main menu that a newer version of the patch is out.

The [companion mod](../../../mod/README.md) names the newest version; if it is enabled and names a newer one than this,
the patch's icon in the main menu changes to an arrow, and a click on it opens a dialog. If the mod carries the update
and it may be installed ([Update.h](../../core/Update.h): not yet for players, as updates are not signed), Ok installs it
and offers to restart the game. Else Ok opens the install instructions in the web browser.

- Results: interface only. Default on; without the mod it does nothing. The patch itself never goes online.
