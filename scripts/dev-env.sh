#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
API_ROOT="${PLAINROOT_AGENT_MEMORY_API_ROOT:-$PROJECT_ROOT/../plainroot-api}"
API_BUILD_ROOT="${PLAINROOT_AGENT_MEMORY_API_BUILD_ROOT:-$API_ROOT/build}"
[[ "$API_ROOT" == /* ]] || API_ROOT="$PROJECT_ROOT/$API_ROOT"
[[ "$API_BUILD_ROOT" == /* ]] || API_BUILD_ROOT="$PROJECT_ROOT/$API_BUILD_ROOT"
API_ROOT="$(realpath -m -- "$API_ROOT")"
API_BUILD_ROOT="$(realpath -m -- "$API_BUILD_ROOT")"
BUILD_ROOT="${PLAINROOT_AGENT_MEMORY_BUILD_ROOT:-$PROJECT_ROOT/builddir}"
STAGE_ROOT="${PLAINROOT_AGENT_MEMORY_STAGE_ROOT:-$PROJECT_ROOT/.stage}"
[[ "$BUILD_ROOT" == /* ]] || BUILD_ROOT="$PROJECT_ROOT/$BUILD_ROOT"
[[ "$STAGE_ROOT" == /* ]] || STAGE_ROOT="$PROJECT_ROOT/$STAGE_ROOT"
BUILD_ROOT="$(realpath -m -- "$BUILD_ROOT")"
STAGE_ROOT="$(realpath -m -- "$STAGE_ROOT")"
CORE_BUILD_ROOT="$API_BUILD_ROOT/plainroot-core"
CORE_PKGCONFIG_DIR="$CORE_BUILD_ROOT/meson-uninstalled"
CORE_PACKAGE="$CORE_PKGCONFIG_DIR/plainroot-core-uninstalled.pc"

if [[ ! -f "$API_ROOT/plainroot-core/meson.build" ||
      ! -f "$CORE_PACKAGE" || ! -e "$CORE_BUILD_ROOT/libplainroot-core.so" ]]; then
  printf 'error: uninstalled plainroot-core build is missing under %s\n' "$CORE_BUILD_ROOT" >&2
  printf 'Build plainroot-core from the neighboring plainroot-api root first.\n' >&2
  exit 1
fi

export PLAINROOT_AGENT_MEMORY_API_ROOT="$API_ROOT"
export PLAINROOT_AGENT_MEMORY_API_BUILD_ROOT="$API_BUILD_ROOT"
export PLAINROOT_AGENT_MEMORY_BUILD_ROOT="$BUILD_ROOT"
export PLAINROOT_AGENT_MEMORY_STAGE_ROOT="$STAGE_ROOT"
export PKG_CONFIG_PATH="$CORE_PKGCONFIG_DIR${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export LD_LIBRARY_PATH="$CORE_BUILD_ROOT${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

resolved_core_prefix="$(pkg-config --variable=prefix plainroot-core)"
resolved_core_prefix="$(realpath -m -- "$resolved_core_prefix")"
if [[ "$resolved_core_prefix" != "$(realpath -m -- "$CORE_BUILD_ROOT")" ]]; then
  printf 'error: plainroot-core metadata points at %s, not the current API build tree %s\n' \
    "$resolved_core_prefix" "$(realpath -m -- "$CORE_BUILD_ROOT")" >&2
  printf 'Refresh the API Meson build from its current checkout path before building Agent Memory.\n' >&2
  exit 1
fi

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  exec "$@"
fi
