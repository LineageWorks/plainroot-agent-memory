#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
source "$PROJECT_ROOT/scripts/dev-env.sh"
source "$PROJECT_ROOT/scripts/shared-scripts.sh"
meson_lib="$(plainroot_shared_script "$PROJECT_ROOT" lib/meson.sh)"
source "$meson_lib"

MESON_ARGS=(
  --prefix "${PLAINROOT_PREFIX:-/usr}"
  --buildtype "${PLAINROOT_BUILD_TYPE:-debugoptimized}"
  --pkg-config-path "$PKG_CONFIG_PATH"
)

plainroot_meson_configure "$PROJECT_ROOT" "$BUILD_ROOT" "${MESON_ARGS[@]}"
meson compile -C "$BUILD_ROOT" "-j" "${PLAINROOT_BUILD_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf '2')}"
dependency_info="$(meson introspect --dependencies "$BUILD_ROOT")"
expected_core_build="$(cd -- "$API_BUILD_ROOT/plainroot-core" && pwd -P)"
grep -Fq "$expected_core_build/" <<<"$dependency_info" || {
  printf 'error: Agent Memory did not resolve plainroot-core from %s\n' "$expected_core_build" >&2
  exit 1
}
