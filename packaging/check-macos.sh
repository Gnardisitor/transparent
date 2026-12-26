#!/usr/bin/env bash
# Runs the programs on the disk image, because macdeployqt succeeds even when it misses a library.
# Needs a GPU, a desktop session, and a connection to download the smallest model.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work_dir="$(mktemp -d /tmp/transparent.XXXXXX)"
volume="${work_dir}/volume"
programs="${volume}/Transparent.app/Contents/MacOS"
app_pid=""

cleanup() {
  if [[ -n "${app_pid}" ]]; then
    kill "${app_pid}" 2>/dev/null || true
    wait "${app_pid}" 2>/dev/null || true
  fi
  hdiutil detach "${volume}" -force >/dev/null || true
}

fail() {
  echo "error: $1" >&2
  grep -v '^dyld\[' "$2" >&2 || true
  exit 1
}

check_libraries() {
  grep -q '^dyld\[.*libonnxruntime' "$1" || fail "ONNX Runtime was not loaded" "$1"
  if grep '^dyld\[' "$1" | grep -F -e "${HOME}/" -e /opt/homebrew/ -e /usr/local/; then
    fail "libraries outside the bundle were loaded" "$1"
  fi
}

mkdir "${volume}"
hdiutil attach "$1" -mountpoint "${volume}" -nobrowse -readonly
trap cleanup EXIT
codesign --verify --deep --strict "${volume}/Transparent.app"

for processor in "" --cpu; do
  log="${work_dir}/cli${processor}.log"
  DYLD_PRINT_LIBRARIES=1 "${programs}/transparent-cli" "${repo_root}/resources/icon.png" "${work_dir}/large.png" \
    --upscale 2 --upscale-model compact-2x ${processor} 2>"${log}" || fail "the edit failed ${processor}" "${log}"
  check_libraries "${log}"
  if grep 'Using the processor' "${log}"; then
    fail "the GPU was not used" "${log}"
  fi
  [[ "$(sips -g pixelWidth "${work_dir}/large.png" | awk '/pixelWidth/ { print $2 }')" == 512 ]] ||
    fail "the edited picture has the wrong size" "${log}"
  rm "${work_dir}/large.png"
done

log="${work_dir}/app.log"
DYLD_PRINT_LIBRARIES=1 "${programs}/transparent" "${repo_root}/resources/icon.png" 2>"${log}" &
app_pid=$!
sleep 15
kill -0 "${app_pid}" 2>/dev/null || fail "the app did not stay open" "${log}"
check_libraries "${log}"
if grep -E '\.qml|plugin' "${log}" | grep -v '^dyld\['; then
  fail "the app reported problems" "${log}"
fi
echo "The disk image works"
