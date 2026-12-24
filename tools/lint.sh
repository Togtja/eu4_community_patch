#!/bin/bash
# Code quality checks: clang-format (style), clang-tidy (bug-prone code), Cppcheck (static analysis).
#
#   tools/lint.sh          check everything; exits non-zero if anything is found
#   tools/lint.sh --fix    reformat the code with clang-format first, then check
#
# The rules live in .clang-format and .clang-tidy at the top of the repository. clang-tidy and Cppcheck read the
# compile commands of build/ (CMake writes build/compile_commands.json), so configure build/ first.
set -uo pipefail
cd "$(dirname "$0")/.."

BUILD=${BUILD:-build}
JOBS=$(nproc)
mapfile -t FILES < <(git ls-files --cached --others --exclude-standard 'src/*.cpp' 'src/*.h' 'src/*.inc' 'tests/*.cpp' 'tests/*.h')
failed=0

if [ "${1:-}" = "--fix" ]; then
  clang-format -i "${FILES[@]}"
  echo "== clang-format: code reformatted"
fi

echo "== clang-format"
style=$(clang-format --dry-run --Werror "${FILES[@]}" 2>&1 | grep -E 'warning|error' | sed -E 's/^/   /')
if [ -z "$style" ]; then
  echo "   ok"
else
  head -40 <<< "$style"
  echo "   run tools/lint.sh --fix to reformat"
  failed=1
fi

[ -f "$BUILD/compile_commands.json" ] || { echo "no $BUILD/compile_commands.json: configure the build first"; exit 1; }

echo "== clang-tidy"
tidy=$(run-clang-tidy -quiet -p "$BUILD" -j "$JOBS" "$PWD/src/" "$PWD/tests/" 2>&1 | grep -E ': (warning|error):' | sort -u)
if [ -n "$tidy" ]; then
  echo "$tidy" | sed -E "s#$PWD/##; s/^/   /"
  failed=1
else
  echo "   ok"
fi

echo "== cppcheck"
if command -v cppcheck >/dev/null; then
  # Only our sources: the project file also lists the fetched dependencies (SafetyHook, Zydis, libdeflate, zlib) under build/.
  out=$(cppcheck --project="$BUILD/compile_commands.json" --file-filter="$PWD/src/*" --file-filter="$PWD/tests/*" \
      -i"$BUILD" --enable=warning,performance,portability --inline-suppr --suppress=missingIncludeSystem \
      --suppress=unmatchedSuppression --error-exitcode=1 -j "$JOBS" --quiet \
      --template='{file}:{line}: {severity}: {message} [{id}]' 2>&1)
  rc=$?
  if [ $rc = 0 ] && [ -z "$out" ]; then
    echo "   ok"
  else
    echo "$out" | sed -E "s#$PWD/##; s/^/   /"
    failed=1
  fi
else
  echo "   not installed (sudo pacman -S cppcheck)"
  failed=1
fi

exit $failed
