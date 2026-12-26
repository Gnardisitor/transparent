#!/usr/bin/env bash
# Builds build/dist/Transparent-<version>-macos-arm64.dmg for Apple Silicon.
# Needs Qt's bin folder on PATH.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${repo_root}/build"
stage_dir="${build_dir}/dmg"
app="${stage_dir}/Transparent.app"
version="$(sed -n 's/^project(transparent VERSION \([0-9.]*\).*/\1/p' "${repo_root}/CMakeLists.txt")"
dmg="${build_dir}/dist/Transparent-${version}-macos-arm64.dmg"

if [[ ! -f "${build_dir}/build.ninja" ]]; then
  cmake --preset default -S "${repo_root}" -B "${build_dir}"
fi
cmake --build "${build_dir}"

rm -rf "${stage_dir}"
mkdir -p "${stage_dir}" "$(dirname "${dmg}")"
cp -R "${build_dir}/bin/transparent.app" "${app}"
cp "${build_dir}/bin/transparent-cli" "${app}/Contents/MacOS/"

licenses="${app}/Contents/Resources/licenses"
mkdir -p "${licenses}/transparent" "${licenses}/onnxruntime"
cp "${repo_root}/LICENSE" "${licenses}/transparent/"
cp "${build_dir}"/onnxruntime/onnxruntime-osx-arm64-*/{LICENSE,ThirdPartyNotices.txt} "${licenses}/onnxruntime/"

macdeployqt "${app}" -qmldir="${repo_root}/app/qml" -executable="${app}/Contents/MacOS/transparent-cli"

# Apple Silicon refuses to start unsigned code, an ad-hoc signature is enough
codesign --force --deep --sign - "${app}"
codesign --verify --deep --strict "${app}"

ln -s /Applications "${stage_dir}/Applications"
hdiutil create -volname Transparent -srcfolder "${stage_dir}" -ov -format UDZO "${dmg}"
echo "Disk image created: ${dmg}"
