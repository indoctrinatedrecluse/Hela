#!/usr/bin/env bash
set -euo pipefail

RUN_APP=0
SKIP_TESTS=0

usage() {
  echo "Usage: $0 [-run|--run] [--skip-tests]"
}

for arg in "$@"; do
  case "$arg" in
    -run|--run)
      RUN_APP=1
      ;;
    --skip-tests|-skip-tests)
      SKIP_TESTS=1
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "[Hela Build] Unknown option: $arg" >&2
      usage >&2
      exit 1
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# 'set -euo pipefail' is exported to children through SHELLOPTS/BASHOPTS.
# The POSIX shell scripts that git runs inherit those options and break under
# them (git-sh-i18n dies with "GIT_TEXTDOMAINDIR: unbound variable" under
# nounset), which makes the FetchContent update steps of CMake fail. Start
# every child process without the exported shell options.
run_clean() {
  env -u SHELLOPTS -u BASHOPTS "$@"
}

echo "[Hela Build] Repository: $REPO_ROOT"
echo "[Hela Build] Verifying Hela icon assets..."
for asset in assets/hela.ico assets/hela.rc assets/hela_icon.png; do
  if [[ ! -f "$REPO_ROOT/$asset" ]]; then
    echo "[Hela Build] Missing Hela icon asset: $REPO_ROOT/$asset" >&2
    exit 1
  fi
done

UNAME_S="$(uname -s)"
case "$UNAME_S" in
  CYGWIN*|MINGW*|MSYS*)
    echo "[Hela Build] Detected Windows POSIX layer ($UNAME_S) — delegating to MSVC/Ninja via PowerShell..."
    if ! command -v powershell.exe >/dev/null 2>&1; then
      echo "[Hela Build] powershell.exe was not found in PATH." >&2
      exit 1
    fi
    if ! command -v cygpath >/dev/null 2>&1; then
      echo "[Hela Build] cygpath was not found; cannot convert $REPO_ROOT/scripts/build.ps1 to a Windows path." >&2
      exit 1
    fi
    WIN_SCRIPT="$(cygpath -w "$REPO_ROOT/scripts/build.ps1")"
    PS_ARGS=()
    if [[ "$RUN_APP" -eq 1 ]]; then PS_ARGS+=("-Run"); fi
    if [[ "$SKIP_TESTS" -eq 1 ]]; then PS_ARGS+=("-SkipTests"); fi
    run_clean powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$WIN_SCRIPT" ${PS_ARGS[@]+"${PS_ARGS[@]}"} || exit $?
    exit 0
    ;;
esac

for tool in cmake ninja; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "[Hela Build] Required build tool '$tool' was not found in PATH." >&2
    exit 1
  fi
done

BUILD_DIR="$REPO_ROOT/build/unix-ninja"
TESTS_FLAG="ON"
if [[ "$SKIP_TESTS" -eq 1 ]]; then
  TESTS_FLAG="OFF"
  echo "[Hela Build] Skipping tests (--skip-tests)."
fi

# Raven compiles its Vulkan backend against the Vulkan *headers* only; the
# Vulkan loader (libvulkan.so.1) is opened at run time, so nothing is linked.
# Prefer an installed Vulkan SDK, then a previously fetched Khronos checkout,
# and otherwise let Raven download Vulkan-Headers with FetchContent.
VULKAN_INCLUDE_DIR=""
if [[ -n "${VULKAN_SDK:-}" && -f "$VULKAN_SDK/include/vulkan/vulkan.h" ]]; then
  VULKAN_INCLUDE_DIR="$VULKAN_SDK/include"
elif [[ -f "$BUILD_DIR/_deps/raven_vulkan_headers-src/include/vulkan/vulkan.h" ]]; then
  VULKAN_INCLUDE_DIR="$BUILD_DIR/_deps/raven_vulkan_headers-src/include"
fi
if [[ -n "$VULKAN_INCLUDE_DIR" ]]; then
  echo "[Hela Build] Vulkan headers: $VULKAN_INCLUDE_DIR"
else
  echo "[Hela Build] No Vulkan SDK detected; CMake will fetch the Khronos Vulkan-Headers."
fi

if [[ "$UNAME_S" == "Linux" ]] && command -v ldconfig >/dev/null 2>&1; then
  if ! ldconfig -p 2>/dev/null | grep -q 'libvulkan\.so\.1'; then
    echo "[Hela Build] Warning: libvulkan.so.1 was not found; Hela's Vulkan backend needs the Vulkan loader at run time." >&2
  fi
fi

echo "[Hela Build] Configuring CMake (Ninja, HELA_BUILD_TESTS=$TESTS_FLAG)..."
run_clean cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DHELA_BUILD_TESTS="$TESTS_FLAG" \
  -DRAVEN_BACKEND_VULKAN=ON \
  -DRAVEN_FETCH_VULKAN_HEADERS=ON \
  -DRAVEN_VULKAN_INCLUDE_DIR="$VULKAN_INCLUDE_DIR"

echo "[Hela Build] Building Hela..."
run_clean cmake --build "$BUILD_DIR"

if [[ "$SKIP_TESTS" -eq 0 ]]; then
  echo "[Hela Build] Running Catch2 tests..."
  run_clean ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

EXE="$BUILD_DIR/hela"
if [[ ! -x "$EXE" ]]; then
  echo "[Hela Build] Build finished but $EXE was not produced." >&2
  exit 1
fi

echo "[Hela Build] Build succeeded: $EXE"
if [[ "$RUN_APP" -eq 1 ]]; then
  echo "[Hela Build] Launching Hela (-run)..."
  "$EXE"
fi
