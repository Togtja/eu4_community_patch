# autotest

Lets the game run a benchmark or test by itself and quit (test tooling, not a patch).

`tools/test/autotest.sh` writes `autotest.ini` and starts the game with `-continuelastsave`. `Autotest.cpp` sets speed
5, unpauses, runs the requested days, writes `autotest_result.txt` and quits. It can also exit to the menu and continue,
run a console command, or save. `AutotestScenario.cpp` sets up the support-independence crash on purpose.

- Only active when `autotest.ini` exists; the file is deleted at start-up.
