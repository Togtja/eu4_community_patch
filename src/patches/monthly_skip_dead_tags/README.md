# monthly_skip_dead_tags

The monthly tick skips countries that own no provinces.

Skips the `CCountry::MonthlyUpdateSerial` call from `CGameState::MonthlyUpdate` (recognised by return address) for
tags with no provinces, so their own state stays as it was when they died. A tag that comes back is updated by
`CreateCountry` as usual.

- Results: dead tags' state (relations, modifiers, corruption) stops ageing until they return.
- Gameplay patch: off by default; in multiplayer only with `multiplayer = 1`.
- From EU4Perf (neonbones52).
