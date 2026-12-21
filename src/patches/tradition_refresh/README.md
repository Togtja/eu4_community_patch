# tradition_refresh

Monthly tradition decay no longer forces a full country refresh.

Takes back the "needs refresh" flag raised by the two decay calls in `CCountry::MonthlyUpdateSerial` (recognised by
return address, and only if the flag was not already set). That function recalculates the modifiers itself right
after.

- Results: data refreshed only by a full refresh (loan size, average unrest, AI opinions...) updates later.
- Windows: the decay goes through `AddArmyTradition` / `AddNavyTradition` (inlined on Linux), which the patch hooks
  there instead.
- Gameplay patch: off by default; in multiplayer only with `multiplayer = 1`.
- From EU4Perf (neonbones52).
