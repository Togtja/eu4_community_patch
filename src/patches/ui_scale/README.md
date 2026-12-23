# ui_scale

The whole interface larger on a large screen, with any mod's interface too: 1.3 times at 2560x1440, 2 times at
3840x2160 ([GuiScale.h](../../core/GuiScale.h)), nothing at 1920x1080.

- It sets the game's own GUI scale (video settings, "TEST") when that is at 1.0. Another scale chosen there is kept.
- With a mod that enlarges the interface itself, such as Proper 2K UI (1.2 times), it scales by that much less.
- For a scale of 1.0 on a large screen, turn this patch off, and choose 1.0 in the video settings.
- A borderless window has the desktop's resolution, whatever the video settings say; the scale goes by that.
- `ui_scale.txt` in the data folder holds the scale the patch chose last, so it can tell it from one you chose.
- Tooltips stay as close to the mouse pointer as on a 1080p screen. The game would put them about three times as far away.
- [sharp_text](../sharp_text/README.md) keeps the text sharp.
- Results: interface only. Default on; on in multiplayer. Acts at the start of the game.
