#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
source "${PROJECT_ROOT}/scripts/logging.sh"

APPDIR="${PROJECT_ROOT}/AppDir"
TOOLS_DIR="${PROJECT_ROOT}/.ci-tools"
ARCH="$(uname -m)"

case "${ARCH}" in
    x86_64)
        LINUXDEPLOY_ARCH="x86_64"
        APPIMAGE_ARCH="x86_64"
        ;;
    aarch64)
        LINUXDEPLOY_ARCH="aarch64"
        APPIMAGE_ARCH="aarch64"
        ;;
    *)
        error "Unsupported architecture: ${ARCH}"
        exit 1
        ;;
esac

LINUXDEPLOY="${TOOLS_DIR}/linuxdeploy-${LINUXDEPLOY_ARCH}.AppImage"
LINUXDEPLOY_QT="${TOOLS_DIR}/linuxdeploy-plugin-qt-${LINUXDEPLOY_ARCH}.AppImage"
OUTPUT_NAME="SynapseHomeInstaller-${APPIMAGE_ARCH}.AppImage"

step "Checking build outputs"

INSTALLER_BIN="${PROJECT_ROOT}/install/build/synapseHomeInstaller"
UIBRIDGE_BIN="${PROJECT_ROOT}/build/synapseUI"
TOUCH_DEVICE_BIN="${PROJECT_ROOT}/target/release/touch_device"
DOOR_DEVICE_BIN="${PROJECT_ROOT}/target/release/door_device"
UNINSTALLER_BIN="${PROJECT_ROOT}/uninstaller/build/synapseHomeUninstaller"
SYNAPSE_CLI="${PROJECT_ROOT}/packaging/synapse"

for f in "${INSTALLER_BIN}" "${UIBRIDGE_BIN}" "${TOUCH_DEVICE_BIN}" "${DOOR_DEVICE_BIN}" "${UNINSTALLER_BIN}" "${SYNAPSE_CLI}"; do
    if [[ ! -f "${f}" ]]; then
        error "Missing required binary: ${f}"
        exit 1
    fi
done

success "All build outputs present"

step "Ensuring linuxdeploy tools are available"
mkdir -p "${TOOLS_DIR}"

LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${ARCH}.AppImage"
LINUXDEPLOY_QT_URL="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-${ARCH}.AppImage"

if [[ ! -s "${LINUXDEPLOY}" ]]; then
    curl -fL --retry 3 -o "${LINUXDEPLOY}" "${LINUXDEPLOY_URL}"
    chmod +x "${LINUXDEPLOY}"
fi

if [[ ! -s "${LINUXDEPLOY_QT}" ]]; then
    curl -fL --retry 3 -o "${LINUXDEPLOY_QT}" "${LINUXDEPLOY_QT_URL}"
    chmod +x "${LINUXDEPLOY_QT}"
fi

file "${LINUXDEPLOY}" "${LINUXDEPLOY_QT}"

success "linuxdeploy tools ready for ${ARCH}"

step "Assembling AppDir payload"

rm -rf "${APPDIR}"

PAYLOAD_ROOT="${APPDIR}/usr/share/synapseHomeInstaller/payload"
INSTALLER_APP_DIR="${PAYLOAD_ROOT}/installerApp"
DEVICE_PAYLOAD_ROOT="${PAYLOAD_ROOT}/synapseHome"
LOCAL_DEVICE_PAYLOAD_ROOT="${PROJECT_ROOT}/packaging/payload/synapseHome"
GUI_DEVICE_PAYLOAD_DIR="${LOCAL_DEVICE_PAYLOAD_ROOT}/guiDevice"
DOOR_DEVICE_PAYLOAD_DIR="${LOCAL_DEVICE_PAYLOAD_ROOT}/doorDevice"
GUI_DEVICE_STAGE_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/synapseHome-gui-device.XXXXXX")"
GUI_DEVICE_STAGE_APPDIR="${GUI_DEVICE_STAGE_ROOT}/AppDir"
GUI_DEVICE_STAGE_DIR="${GUI_DEVICE_STAGE_ROOT}/payload/guiDevice"
DOOR_DEVICE_STAGE_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/synapseHome-door-device.XXXXXX")"
DOOR_DEVICE_STAGE_APPDIR="${DOOR_DEVICE_STAGE_ROOT}/AppDir"
DOOR_DEVICE_STAGE_DIR="${DOOR_DEVICE_STAGE_ROOT}/payload/doorDevice"
trap 'rm -rf -- "${GUI_DEVICE_STAGE_ROOT}" "${DOOR_DEVICE_STAGE_ROOT}"' EXIT

mkdir -p \
    "${GUI_DEVICE_STAGE_DIR}/config" \
    "${GUI_DEVICE_STAGE_DIR}/assets/audio/ringtones" \
    "${DOOR_DEVICE_STAGE_DIR}/config" \
    "${DOOR_DEVICE_STAGE_DIR}/assets/audio/ringtones" \
    "${INSTALLER_APP_DIR}"

BUILD_ID="${GITHUB_SHA:-$(git -C "${PROJECT_ROOT}" rev-parse HEAD)-$(date +%s)}"
printf '%s guiDevice\n' "${BUILD_ID}" > "${GUI_DEVICE_STAGE_DIR}/.synapseHome-build-id"
printf '%s doorDevice\n' "${BUILD_ID}" > "${DOOR_DEVICE_STAGE_DIR}/.synapseHome-build-id"

info "Copying runtime config, assets and system-service files"
cp "${PROJECT_ROOT}/config/mqtt.json"    "${GUI_DEVICE_STAGE_DIR}/config/"
cp "${PROJECT_ROOT}/config/devices.json" "${GUI_DEVICE_STAGE_DIR}/config/"
cp "${PROJECT_ROOT}/config/mqtt.json"    "${DOOR_DEVICE_STAGE_DIR}/config/"
cp "${PROJECT_ROOT}/config/devices.json" "${DOOR_DEVICE_STAGE_DIR}/config/"
cp "${PROJECT_ROOT}/assets/audio/ringtones/"*.mp3 \
    "${GUI_DEVICE_STAGE_DIR}/assets/audio/ringtones/"
cp "${PROJECT_ROOT}/assets/audio/ringtones/"*.mp3 \
    "${DOOR_DEVICE_STAGE_DIR}/assets/audio/ringtones"
cp "${GUI_DEVICE_PAYLOAD_DIR}/launchUi" "${GUI_DEVICE_STAGE_DIR}/"
cp "${GUI_DEVICE_PAYLOAD_DIR}/launchDaemon" "${GUI_DEVICE_STAGE_DIR}/"
chmod +x "${GUI_DEVICE_STAGE_DIR}/launchUi" "${GUI_DEVICE_STAGE_DIR}/launchDaemon"
cp "${DOOR_DEVICE_PAYLOAD_DIR}/launchDaemon" "${DOOR_DEVICE_STAGE_DIR}/"
chmod +x "${DOOR_DEVICE_STAGE_DIR}/launchDaemon"
cp "${GUI_DEVICE_PAYLOAD_DIR}/gui-synapsed.service" "${GUI_DEVICE_STAGE_DIR}/"
cp "${GUI_DEVICE_PAYLOAD_DIR}/synapse-ui.service" "${GUI_DEVICE_STAGE_DIR}/"
cp "${DOOR_DEVICE_PAYLOAD_DIR}/door-synapsed.service" "${DOOR_DEVICE_STAGE_DIR}/"
cp -a "${GUI_DEVICE_PAYLOAD_DIR}/icons" "${GUI_DEVICE_STAGE_DIR}/"
cp "${GUI_DEVICE_PAYLOAD_DIR}/synapse-ui.desktop" "${GUI_DEVICE_STAGE_DIR}/"
# Uninstaller
cp "${UNINSTALLER_BIN}" "${GUI_DEVICE_STAGE_DIR}/synapseHomeUninstaller"
cp "${UNINSTALLER_BIN}" "${DOOR_DEVICE_STAGE_DIR}/synapseHomeUninstaller"
chmod +x "${GUI_DEVICE_STAGE_DIR}/synapseHomeUninstaller" "${DOOR_DEVICE_STAGE_DIR}/synapseHomeUninstaller"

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

step "Bundling guiDevice runtime"

GUI_DEVICE_QML_SOURCES_PATHS="${PROJECT_ROOT}/src/iface/ui/qml:${PROJECT_ROOT}/assets/themes"

APPIMAGE_EXTRACT_AND_RUN=1 \
QMAKE="${QMAKE}" \
QML_SOURCES_PATHS="${GUI_DEVICE_QML_SOURCES_PATHS}" \
"${LINUXDEPLOY}" \
    --appdir "${GUI_DEVICE_STAGE_APPDIR}" \
    --executable "${UIBRIDGE_BIN}" \
    --executable "${TOUCH_DEVICE_BIN}" \
    --plugin qt

GUI_DEVICE_RUNTIME="${GUI_DEVICE_STAGE_APPDIR}/usr"
for executable in synapseUI touch_device; do
    if [[ ! -x "${GUI_DEVICE_RUNTIME}/bin/${executable}" ]]; then
        error "linuxdeploy did not place ${executable} in the guiDevice runtime."
        exit 1
    fi
done

if [[ -z "$(find "${GUI_DEVICE_RUNTIME}/lib" -name 'libQt6Core.so*' -print -quit 2>/dev/null)" ]]; then
    error "Qt runtime libraries were not bundled for guiDevice."
    exit 1
fi

QT_PLUGIN_DIR=""
for candidate in "${GUI_DEVICE_RUNTIME}/plugins" "${GUI_DEVICE_RUNTIME}/lib/qt6/plugins"; do
    if [[ -d "${candidate}/platforms" ]]; then
        QT_PLUGIN_DIR="${candidate}"
        break
    fi
done
if [[ -z "${QT_PLUGIN_DIR}" ]]; then
    error "Qt platform plugins were not bundled for guiDevice."
    exit 1
fi

QML_IMPORT_DIR=""
for candidate in "${GUI_DEVICE_RUNTIME}/qml" "${GUI_DEVICE_RUNTIME}/lib/qt6/qml"; do
    if [[ -d "${candidate}" ]]; then
        QML_IMPORT_DIR="${candidate}"
        break
    fi
done
if [[ -z "${QML_IMPORT_DIR}" ]]; then
    error "Qt QML imports were not bundled for guiDevice."
    exit 1
fi

for module in QtQuick QtQuick/Controls QtQuick/Layouts QtQuick/Shapes QtQuick/VectorImage; do
    if [[ ! -d "${QML_IMPORT_DIR}/${module}" ]]; then
        error "Required Qt QML module was not bundled for guiDevice: ${module}"
        exit 1
    fi
done

mkdir -p "${GUI_DEVICE_STAGE_DIR}/usr"
cp -a "${GUI_DEVICE_RUNTIME}/." "${GUI_DEVICE_STAGE_DIR}/usr/"

check_dependencies() {
    local file="$1"
    local library_path="$2"
    local dependencies

    if ! dependencies="$(LD_LIBRARY_PATH="${library_path}" ldd "${file}")"; then
        error "Could not inspect shared-library dependencies for ${file}."
        exit 1
    fi
    if grep -Fq "not found" <<<"${dependencies}"; then
        error "Unresolved shared-library dependency in ${file}."
        exit 1
    fi
}

for executable in synapseUI touch_device; do
    check_dependencies "${GUI_DEVICE_STAGE_DIR}/usr/bin/${executable}" "${GUI_DEVICE_STAGE_DIR}/usr/lib"
done

while IFS= read -r -d '' shared_object; do
    check_dependencies "${shared_object}" "${GUI_DEVICE_STAGE_DIR}/usr/lib"
done < <(
    find "${GUI_DEVICE_STAGE_DIR}/usr/lib" \
        "${GUI_DEVICE_STAGE_DIR}/usr/plugins" \
        "${GUI_DEVICE_STAGE_DIR}/usr/qml" \
        -type f \( -name '*.so' -o -name '*.so.*' \) \
        -print0
)

if [[ ! -f "${GUI_DEVICE_STAGE_DIR}/config/mqtt.json" || ! -f "${GUI_DEVICE_STAGE_DIR}/config/devices.json" ]]; then
    error "guiDevice is missing its bundled default configuration."
    exit 1
fi

if [[ -z "$(find "${GUI_DEVICE_STAGE_DIR}/assets/audio/ringtones" -maxdepth 1 -type f -name '*.mp3' -print -quit)" ]]; then
    error "guiDevice is missing its ringtone assets."
    exit 1
fi

for launcher in launchUi launchDaemon; do
    if [[ ! -x "${GUI_DEVICE_STAGE_DIR}/${launcher}" ]]; then
        error "guiDevice launcher is missing or not executable: ${launcher}"
        exit 1
    fi
done

if [[ ! -f "${DOOR_DEVICE_STAGE_DIR}/config/mqtt.json" || ! -f "${DOOR_DEVICE_STAGE_DIR}/config/devices.json" ]]; then
    error "doorDevice is missing its bundled default configuration."
    exit 1
fi

if [[ -z "$(find "${DOOR_DEVICE_STAGE_DIR}/assets/audio/ringtones" -maxdepth 1 -type f -name '*.mp3' -print -quit)" ]]; then
    error "doorDevice is missing its ringtone assets."
    exit 1
fi

if [[ ! -x "${DOOR_DEVICE_STAGE_DIR}/launchDaemon" ]]; then
    error "doorDevice launcher is missing or not executable: launchDaemon"
    exit 1
fi

success "guiDevice binaries, Qt libraries, QML modules, and plugins bundled"

step "Bundling doorDevice runtime"

APPIMAGE_EXTRACT_AND_RUN=1 \
"${LINUXDEPLOY}" \
    --appdir "${DOOR_DEVICE_STAGE_APPDIR}" \
    --executable "${DOOR_DEVICE_BIN}"

DOOR_DEVICE_RUNTIME="${DOOR_DEVICE_STAGE_APPDIR}/usr"
if [[ ! -x "${DOOR_DEVICE_RUNTIME}/bin/door_device" ]]; then
    error "linuxdeploy did not place door_device in the doorDevice runtime."
    exit 1
fi

mkdir -p "${DOOR_DEVICE_STAGE_DIR}/usr"
cp -a "${DOOR_DEVICE_RUNTIME}/." "${DOOR_DEVICE_STAGE_DIR}/usr/"
check_dependencies "${DOOR_DEVICE_STAGE_DIR}/usr/bin/door_device" "${DOOR_DEVICE_STAGE_DIR}/usr/lib"
while IFS= read -r -d '' shared_object; do
    check_dependencies "${shared_object}" "${DOOR_DEVICE_STAGE_DIR}/usr/lib"
done < <(
    find "${DOOR_DEVICE_STAGE_DIR}/usr/lib" \
        -type f \( -name '*.so' -o -name '*.so.*' \) \
        -print0
)

success "doorDevice daemon runtime bundled without the C++ UI"

step "Staging device payloads in the repository"

rm -rf -- "${GUI_DEVICE_PAYLOAD_DIR}" "${DOOR_DEVICE_PAYLOAD_DIR}"
mkdir -p "${GUI_DEVICE_PAYLOAD_DIR}" "${DOOR_DEVICE_PAYLOAD_DIR}"
cp -a "${GUI_DEVICE_STAGE_DIR}/." "${GUI_DEVICE_PAYLOAD_DIR}/"
cp -a "${DOOR_DEVICE_STAGE_DIR}/." "${DOOR_DEVICE_PAYLOAD_DIR}/"

success "Device payloads staged under packaging/payload/synapseHome"

step "Generating device manifests"
python3 "${PROJECT_ROOT}/packaging/generate_manifest.py" \
    --stage-dir "${GUI_DEVICE_STAGE_DIR}" \
    --device guiDevice \
    --output "${GUI_DEVICE_STAGE_DIR}/manifest.json"

python3 "${PROJECT_ROOT}/packaging/generate_manifest.py" \
    --stage-dir "${DOOR_DEVICE_STAGE_DIR}" \
    --device doorDevice \
    --output "${DOOR_DEVICE_STAGE_DIR}/manifest.json"

cp "${GUI_DEVICE_STAGE_DIR}/manifest.json" "${GUI_DEVICE_PAYLOAD_DIR}/manifest.json"
cp "${DOOR_DEVICE_STAGE_DIR}/manifest.json" "${DOOR_DEVICE_PAYLOAD_DIR}/manifest.json"

step "Running linuxdeploy"

INSTALLER_QML_SOURCES_PATHS="${PROJECT_ROOT}/install/qml:${PROJECT_ROOT}/assets/themes"

if ! grep -aFq 'Main 1.0 qml/Main.qml' "${INSTALLER_BIN}"; then
    error "Installer QML resources are missing from the built executable."
    exit 1
fi

APPIMAGE_EXTRACT_AND_RUN=1 \
QMAKE="${QMAKE}" \
QML_SOURCES_PATHS="${INSTALLER_QML_SOURCES_PATHS}" \
"${LINUXDEPLOY}" \
    --appdir "${APPDIR}" \
    --executable "${INSTALLER_BIN}" \
    --plugin qt \
    --desktop-file "${PROJECT_ROOT}/packaging/synapse-home-installer.desktop" \
    --icon-file "${PROJECT_ROOT}/packaging/synapse-home-installer.png"

INSTALLER_RUNTIME="${APPDIR}/usr"
if [[ -z "$(find "${INSTALLER_RUNTIME}/lib" -name 'libQt6Core.so*' -print -quit 2>/dev/null)" ]]; then
    error "Qt runtime libraries were not bundled for the installer."
    exit 1
fi

INSTALLER_QT_PLUGIN_DIR=""
for candidate in "${INSTALLER_RUNTIME}/plugins" "${INSTALLER_RUNTIME}/lib/qt6/plugins"; do
    if [[ -d "${candidate}/platforms" ]]; then
        INSTALLER_QT_PLUGIN_DIR="${candidate}"
        break
    fi
done
if [[ -z "${INSTALLER_QT_PLUGIN_DIR}" ]]; then
    error "Qt platform plugins were not bundled for the installer."
    exit 1
fi

INSTALLER_QML_IMPORT_DIR=""
for candidate in "${INSTALLER_RUNTIME}/qml" "${INSTALLER_RUNTIME}/lib/qt6/qml"; do
    if [[ -d "${candidate}" ]]; then
        INSTALLER_QML_IMPORT_DIR="${candidate}"
        break
    fi
done
if [[ -z "${INSTALLER_QML_IMPORT_DIR}" ]]; then
    error "Qt QML imports were not bundled for the installer."
    exit 1
fi

for module in QtQuick QtQuick/Controls QtQuick/Layouts QtQuick/Templates QtQuick/Window; do
    if [[ ! -d "${INSTALLER_QML_IMPORT_DIR}/${module}" ]]; then
        error "Required installer QML module was not bundled: ${module}"
        exit 1
    fi
done

check_dependencies "${INSTALLER_BIN}" "${INSTALLER_RUNTIME}/lib"

info "Adding the isolated guiDevice bundle to the synapseHome payload"
mkdir -p "${DEVICE_PAYLOAD_ROOT}"
cp -a "${GUI_DEVICE_PAYLOAD_DIR}" "${DEVICE_PAYLOAD_ROOT}/"
cp -a "${DOOR_DEVICE_PAYLOAD_DIR}" "${DEVICE_PAYLOAD_ROOT}/"

# Synapse command
cp "${SYNAPSE_CLI}" "${DEVICE_PAYLOAD_ROOT}/synapse"
chmod +x "${DEVICE_PAYLOAD_ROOT}/synapse"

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
