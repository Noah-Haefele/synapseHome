#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

if [[ -z "${QT_ROOT_DIR:-}" ]]; then
    error "QT_ROOT_DIR is not set. Install Qt before running this script."
    exit 1
fi

step "Configuring synapseHomeInstaller"
CMAKE_ARGS=(
    -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_PREFIX_PATH=${QT_ROOT_DIR}"
)
if command -v ccache &>/dev/null; then
    CMAKE_ARGS+=("-DCMAKE_CXX_COMPILER_LAUNCHER=ccache")
fi

cmake \
    -S "${PROJECT_ROOT}/install" \
    -B "${PROJECT_ROOT}/install/build" \
    "${CMAKE_ARGS[@]}"

step "Building synapseHomeInstaller"
cmake --build "${PROJECT_ROOT}/install/build" --parallel "$(nproc)"

success "synapseHomeInstaller built: install/build/synapseHomeInstaller"
