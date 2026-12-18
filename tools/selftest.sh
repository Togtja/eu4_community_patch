#!/bin/sh
# Runs every patch self-test (each compares a patch with the game's own code, in the real game binary, before main;
# see tools/check_in_game.sh) and fails if one reports a difference or does not report at all. About a minute; needs
# gdb and the game, not Steam. The five patches must be on in eu4cp.ini (they are by default).
set -u
here=$(cd "$(dirname "$0")" && pwd)
failed=0
for t in modifiers:modifiers_fast numbers:save_numbers save:save_compress triggers:trigger_ranks zip:zip_libdeflate; do
  name=${t%%:*} patch=${t#*:}
  out=$(EU4CP_SELFTEST=$name "$here/check_in_game.sh" 2>&1)
  if printf '%s\n' "$out" | grep -q "ERROR .*$patch"; then
    echo "FAIL $patch:"; printf '%s\n' "$out" | grep "ERROR .*$patch" | head -5; failed=1
  elif ! printf '%s\n' "$out" | grep -q "INFO  $patch self-test: "; then
    echo "FAIL $patch: no self-test result in the log"; failed=1
  else
    echo "ok   $(printf '%s\n' "$out" | grep -m1 "INFO  $patch self-test: " | sed 's/.*INFO  //' | cut -c1-110)"
  fi
done
exit $failed
