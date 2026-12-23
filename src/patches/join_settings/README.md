# join_settings

Says why you could not join a multiplayer game when the Community Patch's settings are the reason.

The game only says "The host has another version of the game!". This compares what the patch adds to the version
([Session.h](../../core/Session.h)), shows the host's [settings code](../../core/SettingsCode.h) and yours, and Ok takes
over the host's multiplayer settings, after which you can join again; no restart is needed. With another version of the patch, Ok opens the install page.

- Results: interface only. Default on. A player without the patch still gets the game's own message.
