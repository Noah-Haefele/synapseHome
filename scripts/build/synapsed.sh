#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

step "Building synapsed"
cargo build --manifest-path "${PROJECT_ROOT}/Cargo.toml" --release

success "synapsed built: target/release/synapsed ($(du -sh "${PROJECT_ROOT}/target/release/synapsed" | cut -f1))"
