#!/usr/bin/env bash
set -euo pipefail

RUN_APP=0
SKIP_TESTS=0

for arg in "$@"; do
  case "$arg" in
    -run|--run)
      RUN_APP=1
      ;;
    --skip-tests|-skip-tests)
      SKIP_TESTS=1
      ;;
    -h|--help)
      echo "Usage: $0 [-run|--run] [--skip-tests]"
      exit 0
      ;;
    *)
      echo "[Hela Build] Unknown option: $arg" >&2
      exit 1
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "[Hela Build] Repository: $REPO_ROOT"
echo "[Hela Build] Verifying Hela icon assets..."
test -f "$REPO_ROOT/assets/hela.ico"
test -f "$REPO_ROOT/assets/hela.rc"
test -f "$REPO_ROOT/assets/hela_icon.png"

UNAME_S="$(uname -s)"
if [[ "$UNAME_S" == CYGWIN* || "$UNAME_S" == MINGW* || "$UNAME_S" == MSYS* ]]; then
  echo "[Hela Build] Detected Cygwin/Windows environment ($UNAME_S) — delegating to MSVC/Ninja via PowerShell..."
  WIN_SCRIPT="$(cygpath -w "$REPO_ROOT/scripts/build.ps1" 2>/dev/null || echo "$REPO_ROOT/scripts/build.ps1")"
  PS_ARGS=()
  if [[ "$RUN_APP" -eq 1 ]]; then PS_ARGS+=("-Run"); fi
  if [[ "$SKIP_TESTS" -eq 1 ]]; then PS_ARGS+=("-SkipTests"); fi
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$WIN_SCRIPT" "${PS_ARGS[@]}"
  exit $?
fi

BUILD_DIR="$REPO_ROOT/build/unix-ninja"
TESTS_FLAG="ON"
if [[ "$SKIP_TESTS" -eq 1 ]]; then
  TESTS_FLAG="OFF"
  echo "[Hela Build] Skipping tests (--skip-tests)."
fi

echo "[Hela Build] Configuring CMake (Ninja, HELA_BUILD_TESTS=$TESTS_FLAG)..."
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DHELA_BUILD_TESTS="$TESTS_FLAG"

echo "[Hela Build] Building Hela..."
cmake --build "$BUILD_DIR"

if [[ "$SKIP_TESTS" -eq 0 ]]; then
  echo "[Hela Build] Running Catch2 tests..."
  ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

echo "[Hela Build] Build succeeded: $BUILD_DIR/hela"
if [[ "$RUN_APP" -eq 1 ]]; then
  echo "[Hela Build] Launching Hela (-run)..."
  "$BUILD_DIR/hela"
fi
