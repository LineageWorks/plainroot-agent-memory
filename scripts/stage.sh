#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
source "$PROJECT_ROOT/scripts/dev-env.sh"
meson install -C "$PROJECT_ROOT/builddir" --no-rebuild \
  --destdir "$PROJECT_ROOT/.stage"
