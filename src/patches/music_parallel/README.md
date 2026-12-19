# music_parallel

Music tracks opened on worker threads at start-up.

During `NAssetFactoryAudio::LoadAssetsAudio`, the `AudioMusicOpen` calls from `AudioMusicCreate` (recognised by return
address) are queued to up to 8 workers, which run the game's own `AudioMusicOpen`/`AudioMusicClose`. The patch waits
for all of them before `LoadAssetsAudio` returns, and for a track's worker before that track is redefined.
`verify = 1` reruns each track on the main thread and compares the four fields written. On Windows
`AudioMusicClose` is inlined, so the workers do its two steps: `ov_clear` and the game's sized delete.

- Results: identical (same function, same input). Default on; on in multiplayer.
- Ported from EU4Perf's `startup_music` (neonbones52).
