#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

DEVICE="${1:-}"
if [[ "$#" -ne 1 || ( "${DEVICE}" != "touch_device" && "${DEVICE}" != "door_device" ) ]]; then
    error "Usage: $0 {touch_device|door_device}"
    exit 1
fi

step "Building SynapseHome daemon: ${DEVICE}"
if ! MESON_BINARY="$(command -v meson)"; then
    error "Meson is required to build the Rust device daemon."
    exit 1
fi

export SYNAPSE_REAL_MESON="${MESON_BINARY}"
export PATH="${SCRIPT_DIR}/meson-shim:${PATH}"

cargo build \
    --manifest-path "${PROJECT_ROOT}/Cargo.toml" \
    --release \
    --bin "${DEVICE}" \
    --features "${DEVICE}"

success "${DEVICE} built: target/release/${DEVICE} ($(du -sh "${PROJECT_ROOT}/target/release/${DEVICE}" | cut -f1))"
