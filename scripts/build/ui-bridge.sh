#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/../.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

SOURCE_DIR="${PROJECT_ROOT}/src/iface/ui"
BUILD_DIR="${PROJECT_ROOT}/build"
CONFIG_LOG="${BUILD_DIR}/configure.log"
BUILD_LOG="${BUILD_DIR}/build.log"
VERBOSE=false
STRIP_RPATH=false

while (($#)); do
    case "$1" in
    -v | --verbose)
        VERBOSE=true
        ;;
    --strip-rpath)
        STRIP_RPATH=true
        ;;
    *)
        error "Unknown option: $1"
        exit 1
        ;;
    esac
    shift
done

mkdir -p "${BUILD_DIR}"
trap 'error "UI build failed. Check logs at: ${CONFIG_LOG} and ${BUILD_LOG}"; exit 1' ERR

step "Building sHUiBridge"

CMAKE_ARGS=()
if [[ -n "${QT_ROOT_DIR:-}" ]]; then
    CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=${QT_ROOT_DIR}")
fi
if [[ -n "${CMAKE_GENERATOR:-}" ]]; then
    CMAKE_ARGS+=(-G "${CMAKE_GENERATOR}")
fi
if [[ -n "${CMAKE_BUILD_TYPE:-}" ]]; then
    CMAKE_ARGS+=("-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
fi
if command -v ccache &>/dev/null; then
    CMAKE_ARGS+=("-DCMAKE_CXX_COMPILER_LAUNCHER=ccache")
fi

if [[ "${VERBOSE}" == true ]]; then
    cmake -S "${SOURCE_DIR}" -B "${BUILD_DIR}" "${CMAKE_ARGS[@]}" 2>&1 | tee "${CONFIG_LOG}"
    cmake --build "${BUILD_DIR}" --parallel "$(nproc)" 2>&1 | tee "${BUILD_LOG}"
else
    cmake -S "${SOURCE_DIR}" -B "${BUILD_DIR}" "${CMAKE_ARGS[@]}" >"${CONFIG_LOG}" 2>&1
    cmake --build "${BUILD_DIR}" --parallel "$(nproc)" >"${BUILD_LOG}" 2>&1
fi

if [[ "${STRIP_RPATH}" == true ]]; then
    step "Clearing sHUiBridge RPATH"
    patchelf --remove-rpath "${BUILD_DIR}/sHUiBridge"
fi

trap - ERR
info "Configure log: ${CONFIG_LOG}"
info "Build log: ${BUILD_LOG}"
success "sHUiBridge built: build/sHUiBridge ($(du -sh "${BUILD_DIR}/sHUiBridge" | cut -f1))"
