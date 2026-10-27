#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
DESKTOP_ROOT="${PLAINROOT_DESKTOP_ROOT:-$PROJECT_ROOT/../plainroot-desktop}"
STAGE_ROOT="${PLAINROOT_AGENT_MEMORY_STAGE:-$DESKTOP_ROOT/.stage}"

if [[ ! -f "$STAGE_ROOT/usr/lib/pkgconfig/plainroot-core.pc" ||
      ! -f "$STAGE_ROOT/usr/include/plainroot/core/log.h" ||
      ! -e "$STAGE_ROOT/usr/lib/libplainroot-core.so" ]]; then
  printf 'error: staged plainroot-core is missing under %s\n' "$STAGE_ROOT" >&2
  printf 'Run the Plainroot desktop workspace stage step first.\n' >&2
  exit 1
fi

export PKG_CONFIG_PATH="$STAGE_ROOT/usr/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export PKG_CONFIG_SYSROOT_DIR="$STAGE_ROOT"
export LD_LIBRARY_PATH="$STAGE_ROOT/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  exec "$@"
fi
