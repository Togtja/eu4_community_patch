# measure

Game speed per month and start-up timings, for benchmarks.

Hooks `CGameState::HandleDailyTick` and `MonthlyUpdate` (tick time, days per second with pauses left out), the main
start-up phases and the save task. Writes to `eu4cp.log` and `eu4cp_measure.csv`.

- Results: observes only. Default off.
