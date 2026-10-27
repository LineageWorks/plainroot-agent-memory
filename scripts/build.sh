#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
source "$PROJECT_ROOT/scripts/dev-env.sh"

if [[ -f "$PROJECT_ROOT/builddir/meson-private/coredata.dat" ]]; then
  meson setup --reconfigure "$PROJECT_ROOT/builddir" "$PROJECT_ROOT"
else
  meson setup "$PROJECT_ROOT/builddir" "$PROJECT_ROOT" --prefix=/usr
fi
meson compile -C "$PROJECT_ROOT/builddir"
