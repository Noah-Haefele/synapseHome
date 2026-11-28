#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

APPDIR="${PROJECT_ROOT}/AppDir"
TOOLS_DIR="${PROJECT_ROOT}/.ci-tools"
LINUXDEPLOY="${TOOLS_DIR}/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT="${TOOLS_DIR}/linuxdeploy-plugin-qt-x86_64.AppImage"
OUTPUT_NAME="SynapseHomeInstaller-x86_64.AppImage"

step "Checking build outputs"

INSTALLER_BIN="${PROJECT_ROOT}/install/build/synapseHomeInstaller"
UIBRIDGE_BIN="${PROJECT_ROOT}/build/sHUiBridge"
SYNAPSED_BIN="${PROJECT_ROOT}/target/release/synapsed"

for f in "${INSTALLER_BIN}" "${UIBRIDGE_BIN}" "${SYNAPSED_BIN}"; do
    if [[ ! -f "${f}" ]]; then
        error "Missing required binary: ${f}"
        exit 1
    fi
done

success "All build outputs present"

step "Ensuring linuxdeploy tools are available"
mkdir -p "${TOOLS_DIR}"

LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT_URL="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"

if [[ ! -f "${LINUXDEPLOY}" ]]; then
    info "Downloading linuxdeploy..."
    wget -q --show-progress -O "${LINUXDEPLOY}" "${LINUXDEPLOY_URL}"
    chmod +x "${LINUXDEPLOY}"
fi

if [[ ! -f "${LINUXDEPLOY_QT}" ]]; then
    info "Downloading linuxdeploy-plugin-qt..."
    wget -q --show-progress -O "${LINUXDEPLOY_QT}" "${LINUXDEPLOY_QT_URL}"
    chmod +x "${LINUXDEPLOY_QT}"
fi

success "linuxdeploy tools ready"

step "Assembling AppDir payload"

rm -rf "${APPDIR}"

PAYLOAD_ROOT="${APPDIR}/usr/share/synapseHomeInstaller/payload"
MAIN_APP_DIR="${PAYLOAD_ROOT}/mainApp"
INSTALLER_APP_DIR="${PAYLOAD_ROOT}/installerApp"

mkdir -p \
    "${MAIN_APP_DIR}/config" \
    "${MAIN_APP_DIR}/assets/audio/ringtones" \
    "${INSTALLER_APP_DIR}"

info "Copying mainApp binaries"
# These executables are deployed by the installer, not run from the AppImage.
cp "${SYNAPSED_BIN}" "${MAIN_APP_DIR}/synapsed"
strip --strip-unneeded "${MAIN_APP_DIR}/synapsed" || true

cp "${UIBRIDGE_BIN}" "${MAIN_APP_DIR}/sHUiBridge"
strip --strip-unneeded "${MAIN_APP_DIR}/sHUiBridge" || true

info "Copying runtime config and assets"
cp "${PROJECT_ROOT}/config/mqtt.json"    "${MAIN_APP_DIR}/config/"
cp "${PROJECT_ROOT}/config/devices.json" "${MAIN_APP_DIR}/config/"
cp "${PROJECT_ROOT}/assets/audio/ringtones/"*.mp3 \
    "${MAIN_APP_DIR}/assets/audio/ringtones/"

info "Copying installerApp payload"
cp -r "${PROJECT_ROOT}/packaging/payload/installerApp/." "${INSTALLER_APP_DIR}/"

success "AppDir payload assembled"

if [[ -n "${QT_ROOT_DIR:-}" ]]; then
    QMAKE="${QT_ROOT_DIR}/bin/qmake"
elif command -v qmake6 &>/dev/null; then
    QMAKE="$(command -v qmake6)"
elif command -v qmake &>/dev/null; then
    QMAKE="$(command -v qmake)"
else
    error "Cannot find qmake. Set QT_ROOT_DIR or add Qt to PATH."
    exit 1
fi

info "Using qmake: ${QMAKE} ($(${QMAKE} --version 2>&1 | head -1))"

step "Running linuxdeploy"

QML_SOURCES_PATHS="${PROJECT_ROOT}/install/qml:${PROJECT_ROOT}/assets/themes"

APPIMAGE_EXTRACT_AND_RUN=1 \
QMAKE="${QMAKE}" \
QML_SOURCES_PATHS="${QML_SOURCES_PATHS}" \
"${LINUXDEPLOY}" \
    --appdir "${APPDIR}" \
    --executable "${INSTALLER_BIN}" \
    --plugin qt \
    --desktop-file "${PROJECT_ROOT}/packaging/synapse-home-installer.desktop" \
    --icon-file "${PROJECT_ROOT}/packaging/synapse-home-installer.png" \
    --output appimage

step "Finalising AppImage"

GENERATED_APPIMAGE="$(find "${PROJECT_ROOT}" -maxdepth 1 -name "*.AppImage" ! -name "${OUTPUT_NAME}" | head -1)"
if [[ -n "${GENERATED_APPIMAGE}" ]]; then
    mv "${GENERATED_APPIMAGE}" "${PROJECT_ROOT}/${OUTPUT_NAME}"
elif [[ -f "${PROJECT_ROOT}/${OUTPUT_NAME}" ]]; then
    :
else
    error "No AppImage file found after linuxdeploy run."
    ls -la "${PROJECT_ROOT}/"*.AppImage 2>/dev/null || true
    exit 1
fi

chmod +x "${PROJECT_ROOT}/${OUTPUT_NAME}"

APPIMAGE_SIZE="$(du -sh "${PROJECT_ROOT}/${OUTPUT_NAME}" | cut -f1)"
success "AppImage ready: ${OUTPUT_NAME} (${APPIMAGE_SIZE})"
info "Trigger with: ./${OUTPUT_NAME}"
