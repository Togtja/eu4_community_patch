# diplomacy_change_monthly

The daily "diplomacy changed" sweep runs on the 1st of the month only.

Skips `CCountry::DailyUpdateSerialCheckDiplomacyChange` except on the 1st and while a save loads. The bit it clears is
read only by the save writer and the save loader.

- Results: no game rule changes, but a save marks relations changed since the 1st instead of since yesterday.
- Gameplay patch: off by default; in multiplayer only with `multiplayer = 1`.
- From EU4Perf (neonbones52).
