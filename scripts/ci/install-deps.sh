#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/../logging.sh"

step "Updating package index"
sudo apt-get update -y -qq

step "Installing shared C++ build dependencies"
bash "${SCRIPT_DIR}/../deps/install-cpp-build-deps.sh"

step "Installing build tools and runtime libraries"
sudo apt-get install -y \
    git \
    curl \
    wget \
    ccache \
    patchelf \
    libssl-dev \
    libgl-dev \
    libegl-dev \
    libvulkan-dev \
    libxcb-xinerama0 \
    libxcb-icccm4 \
    libxcb-image0 \
    libxcb-keysyms1 \
    libxcb-randr0 \
    libxcb-render-util0 \
    libxcb-xfixes0 \
    libxkbcommon-x11-0 \
    libdbus-1-3 \
    libfontconfig1 \
    libfreetype6 \
    libglib2.0-0 \
    libzstd-dev \
    file

success "System packages installed"

step "Upgrading CMake via pip"
pip3 install --quiet --upgrade cmake
CMAKE_VERSION="$(cmake --version | head -1)"
success "CMake ready: ${CMAKE_VERSION}"

step "Installing Meson for bundled WebRTC"
MESON_VENV="${RUNNER_TEMP:-${TMPDIR:-/tmp}}/synapsed-meson-venv"
python3 -m venv "${MESON_VENV}"
"${MESON_VENV}/bin/python" -m pip install --quiet "meson>=0.63,<2"
if [[ -n "${GITHUB_PATH:-}" ]]; then
    printf '%s\n' "${MESON_VENV}/bin" >> "${GITHUB_PATH}"
fi
export PATH="${MESON_VENV}/bin:${PATH}"
