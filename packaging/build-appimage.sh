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
INSTALLER_APP_DIR="${PAYLOAD_ROOT}/installerApp"
MAIN_APP_STAGE_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/synapseHome-mainapp.XXXXXX")"
MAIN_APP_STAGE_APPDIR="${MAIN_APP_STAGE_ROOT}/AppDir"
MAIN_APP_DIR="${MAIN_APP_STAGE_ROOT}/payload/mainApp"
trap 'rm -rf -- "${MAIN_APP_STAGE_ROOT}"' EXIT

mkdir -p \
    "${MAIN_APP_DIR}/config" \
    "${MAIN_APP_DIR}/assets/audio/ringtones" \
    "${INSTALLER_APP_DIR}"

info "Copying runtime config and assets"
cp "${PROJECT_ROOT}/config/mqtt.json"    "${MAIN_APP_DIR}/config/"
cp "${PROJECT_ROOT}/config/devices.json" "${MAIN_APP_DIR}/config/"
cp "${PROJECT_ROOT}/assets/audio/ringtones/"*.mp3 \
    "${MAIN_APP_DIR}/assets/audio/ringtones/"
cp "${PROJECT_ROOT}/packaging/payload/mainApp/launchUi" "${MAIN_APP_DIR}/"
cp "${PROJECT_ROOT}/packaging/payload/mainApp/launchDaemon" "${MAIN_APP_DIR}/"
chmod +x "${MAIN_APP_DIR}/launchUi" "${MAIN_APP_DIR}/launchDaemon"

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

step "Bundling mainApp runtime"

MAIN_APP_QML_SOURCES_PATHS="${PROJECT_ROOT}/src/iface/ui/qml:${PROJECT_ROOT}/assets/themes"

APPIMAGE_EXTRACT_AND_RUN=1 \
QMAKE="${QMAKE}" \
QML_SOURCES_PATHS="${MAIN_APP_QML_SOURCES_PATHS}" \
"${LINUXDEPLOY}" \
    --appdir "${MAIN_APP_STAGE_APPDIR}" \
    --executable "${UIBRIDGE_BIN}" \
    --executable "${SYNAPSED_BIN}" \
    --plugin qt

MAIN_APP_RUNTIME="${MAIN_APP_STAGE_APPDIR}/usr"
for executable in sHUiBridge synapsed; do
    if [[ ! -x "${MAIN_APP_RUNTIME}/bin/${executable}" ]]; then
        error "linuxdeploy did not place ${executable} in the mainApp runtime."
        exit 1
    fi
done

if [[ -z "$(find "${MAIN_APP_RUNTIME}/lib" -name 'libQt6Core.so*' -print -quit 2>/dev/null)" ]]; then
    error "Qt runtime libraries were not bundled for mainApp."
    exit 1
fi

QT_PLUGIN_DIR=""
for candidate in "${MAIN_APP_RUNTIME}/plugins" "${MAIN_APP_RUNTIME}/lib/qt6/plugins"; do
    if [[ -d "${candidate}/platforms" ]]; then
        QT_PLUGIN_DIR="${candidate}"
        break
    fi
done
if [[ -z "${QT_PLUGIN_DIR}" ]]; then
    error "Qt platform plugins were not bundled for mainApp."
    exit 1
fi

QML_IMPORT_DIR=""
for candidate in "${MAIN_APP_RUNTIME}/qml" "${MAIN_APP_RUNTIME}/lib/qt6/qml"; do
    if [[ -d "${candidate}" ]]; then
        QML_IMPORT_DIR="${candidate}"
        break
    fi
done
if [[ -z "${QML_IMPORT_DIR}" ]]; then
    error "Qt QML imports were not bundled for mainApp."
    exit 1
fi

for module in QtQuick QtQuick/Controls QtQuick/Layouts QtQuick/Shapes QtQuick/VectorImage; do
    if [[ ! -d "${QML_IMPORT_DIR}/${module}" ]]; then
        error "Required Qt QML module was not bundled: ${module}"
        exit 1
    fi
done

mkdir -p "${MAIN_APP_DIR}/usr"
cp -a "${MAIN_APP_RUNTIME}/." "${MAIN_APP_DIR}/usr/"

check_main_app_dependencies() {
    local file="$1"
    local dependencies

    if ! dependencies="$(LD_LIBRARY_PATH="${MAIN_APP_DIR}/usr/lib" ldd "${file}")"; then
        error "Could not inspect shared-library dependencies for ${file}."
        exit 1
    fi
    if grep -Fq "not found" <<<"${dependencies}"; then
        error "Unresolved shared-library dependency in ${file}."
        exit 1
    fi
}

for executable in sHUiBridge synapsed; do
    check_main_app_dependencies "${MAIN_APP_DIR}/usr/bin/${executable}"
done

while IFS= read -r -d '' shared_object; do
    check_main_app_dependencies "${shared_object}"
done < <(
    find "${MAIN_APP_DIR}/usr/lib" \
        "${MAIN_APP_DIR}/usr/plugins" \
        "${MAIN_APP_DIR}/usr/qml" \
        -type f \( -name '*.so' -o -name '*.so.*' \) \
        -print0
)

if [[ ! -f "${MAIN_APP_DIR}/config/mqtt.json" || ! -f "${MAIN_APP_DIR}/config/devices.json" ]]; then
    error "mainApp is missing its bundled default configuration."
    exit 1
fi

if [[ -z "$(find "${MAIN_APP_DIR}/assets/audio/ringtones" -maxdepth 1 -type f -name '*.mp3' -print -quit)" ]]; then
    error "mainApp is missing its ringtone assets."
    exit 1
fi

for launcher in launchUi launchDaemon; do
    if [[ ! -x "${MAIN_APP_DIR}/${launcher}" ]]; then
        error "mainApp launcher is missing or not executable: ${launcher}"
        exit 1
    fi
done

success "mainApp binaries, Qt libraries, QML modules, and plugins bundled"

step "Running linuxdeploy"

INSTALLER_QML_SOURCES_PATHS="${PROJECT_ROOT}/install/qml:${PROJECT_ROOT}/assets/themes"

APPIMAGE_EXTRACT_AND_RUN=1 \
QMAKE="${QMAKE}" \
QML_SOURCES_PATHS="${INSTALLER_QML_SOURCES_PATHS}" \
"${LINUXDEPLOY}" \
    --appdir "${APPDIR}" \
    --executable "${INSTALLER_BIN}" \
    --plugin qt \
    --desktop-file "${PROJECT_ROOT}/packaging/synapse-home-installer.desktop" \
    --icon-file "${PROJECT_ROOT}/packaging/synapse-home-installer.png"

info "Adding the isolated mainApp bundle to the installer payload"
mkdir -p "${PAYLOAD_ROOT}"
cp -a "${MAIN_APP_DIR}" "${PAYLOAD_ROOT}/"

step "Creating installer AppImage"

"${LINUXDEPLOY}" \
    --appdir "${APPDIR}" \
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
