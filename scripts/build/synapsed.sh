#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

step "Building synapsed"
if ! MESON_BINARY="$(command -v meson)"; then
    error "Meson is required to build synapsed."
    exit 1
fi

export SYNAPSE_REAL_MESON="${MESON_BINARY}"
export PATH="${SCRIPT_DIR}/meson-shim:${PATH}"

cargo build --manifest-path "${PROJECT_ROOT}/Cargo.toml" --release

success "synapsed built: target/release/synapsed ($(du -sh "${PROJECT_ROOT}/target/release/synapsed" | cut -f1))"
