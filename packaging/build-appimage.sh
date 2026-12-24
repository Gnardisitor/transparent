#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${1:-${repo_root}/build}"
tools_dir="${repo_root}/packaging/tools"
appdir="${build_dir}/AppDir"

# AppImage display/file name (leading 'v' stripped so the version reads e.g. 1.2.3)
version="${APPIMAGE_VERSION:-$(git -C "${repo_root}" describe --tags --always 2>/dev/null || true)}"
version="${version#v}"
export LINUXDEPLOY_OUTPUT_APP_NAME="Transparent"
export APPIMAGETOOL_APP_NAME="Transparent"
if [[ -n "${version}" ]]; then
  export LINUXDEPLOY_OUTPUT_VERSION="${version}"
  export VERSION="${version}"
fi
# Optional embedded update info, e.g.
#   zsync|https://host/owner/repo/releases/download/latest/Transparent-x86_64.AppImage.zsync
# (read by AppImageUpdate / Gear Lever's "check for updates")
if [[ -n "${APPIMAGE_UPDATE_INFO:-}" ]]; then
  export LDAI_UPDATE_INFORMATION="${APPIMAGE_UPDATE_INFO}"
fi

mkdir -p "${tools_dir}"

linuxdeploy="${tools_dir}/linuxdeploy-x86_64.AppImage"
linuxdeploy_qt="${tools_dir}/linuxdeploy-plugin-qt-x86_64.AppImage"

fetch_tool() {
  local url="$1" dest="$2"
  if [[ ! -x "${dest}" ]]; then
    echo "Fetching $(basename "${dest}")..."
    curl -sSL --fail -o "${dest}" "${url}"
    chmod +x "${dest}"
  fi
}

fetch_tool \
  "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" \
  "${linuxdeploy}"
fetch_tool \
  "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" \
  "${linuxdeploy_qt}"

if ! command -v qmake6 >/dev/null 2>&1 && ! command -v qmake >/dev/null 2>&1; then
  echo "error: no qmake6/qmake on PATH; linuxdeploy-plugin-qt needs it to locate Qt" >&2
  exit 1
fi
export QMAKE="$(command -v qmake6 || command -v qmake)"
export LD_LIBRARY_PATH="$("${QMAKE}" -query QT_INSTALL_LIBS)${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

if [[ ! -f "${build_dir}/build.ninja" ]]; then
  cmake --preset default -B "${build_dir}"
fi
cmake --build "${build_dir}"

rm -rf "${appdir}"
cmake --install "${build_dir}" --prefix "${appdir}/usr"

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1

cd "${build_dir}"

"${linuxdeploy}" \
  --appdir "${appdir}" \
  --executable "${appdir}/usr/bin/transparent" \
  --executable "${appdir}/usr/bin/transparent-cli" \
  --desktop-file "${repo_root}/packaging/transparent.desktop" \
  --icon-file "${repo_root}/resources/icon.png"

export QML_SOURCES_PATHS="${repo_root}/app/qml"
"${linuxdeploy_qt}" \
  --appdir "${appdir}" \
  --exclude-library="kimg_*.so"

qt_plugins_dir="$("${QMAKE}" -query QT_INSTALL_PLUGINS)"
bundle_args=()
bundle_plugin() {
  local target="${appdir}/usr/plugins/$(basename "$(dirname "$1")")"
  mkdir -p "${target}"
  cp "$1" "${target}/"
  # linuxdeploy sets this only for the plugins it copied itself
  patchelf --set-rpath '$ORIGIN/../../lib' "${target}/$(basename "$1")"
  bundle_args+=(--deploy-deps-only "${target}/$(basename "$1")")
}
bundle_plugin "${qt_plugins_dir}/platformthemes/libqxdgdesktopportal.so"
for plugin in "${qt_plugins_dir}"/platforms/libqwayland*.so \
  "${qt_plugins_dir}"/wayland-{decoration-client,graphics-integration-client,shell-integration}/*.so; do
  bundle_plugin "${plugin}"
done
# Qt loads OpenSSL by name, so linuxdeploy cannot see that downloads need it
libssl="$(ldconfig -p | awk '/libssl\.so\.3 .*x86-64/ { print $NF }')"
"${linuxdeploy}" --appdir "${appdir}" "${bundle_args[@]}" --library "${libssl}"

"${linuxdeploy}" \
  --appdir "${appdir}" \
  --output appimage

ls -t "${build_dir}"/Transparent*.AppImage | head -n1 | xargs -r echo "AppImage written to:"
