#!/usr/bin/env bash
# Installs what building and packaging need on Debian 13, whose own Qt is too old.
set -euo pipefail

qt_version=6.12.1
qt_root="${1:-/opt/qt}"

apt-get update
apt-get install -y --no-install-recommends \
  build-essential ca-certificates ccache cmake curl file git ninja-build patchelf pipx zsync \
  libdbus-1-3 libegl-dev libfontconfig1 libgl-dev libglib2.0-0t64 libice6 libsm6 libssl3t64 \
  libwayland-client0 libwayland-cursor0 libwayland-egl1 libx11-xcb1 libxcb-cursor0 libxcb-icccm4 \
  libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-sync1 \
  libxcb-xfixes0 libxcb-xkb1 libxkbcommon-dev libxkbcommon-x11-0

pipx run --spec aqtinstall==3.3.0 aqt install-qt linux desktop "${qt_version}" linux_gcc_64 \
  --archives icu qtbase qtdeclarative qtsvg qtwayland --modules qtimageformats --outputdir "${qt_root}"

qt_bin="${qt_root}/${qt_version}/gcc_64/bin"
if [[ -n "${GITHUB_PATH:-}" ]]; then
  echo "${qt_bin}" >> "${GITHUB_PATH}"
fi
echo "Qt is in ${qt_bin}"
