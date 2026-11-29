#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
BUILD_ROOT="${PLAINROOT_AGENT_MEMORY_BUILD_ROOT:-$PROJECT_ROOT/builddir}"
[[ "$BUILD_ROOT" == /* ]] || BUILD_ROOT="$PROJECT_ROOT/$BUILD_ROOT"
exec meson compile -C "$BUILD_ROOT" --clean
