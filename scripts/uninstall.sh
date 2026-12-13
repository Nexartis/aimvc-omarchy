#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Clean uninstaller for Omarchy Rocks (omarchy-rocks).
# Removes binaries, compat symlinks (aimvc, aimvc-omarchy), desktop/metainfo/icon entries,
# systemd user units (both share/systemd/user and legacy lib/systemd/user), bundled assets,
# and licenses while preserving user configuration, keys, and custom drop-in skins/prerolls.
#
# Usage:
#   ./scripts/uninstall.sh [--prefix <dir>] [--system] [--no-systemd]

set -euo pipefail

PREFIX="${HOME}/.local"
SYSTEM_INSTALL=0
RELOAD_SYSTEMD=1

usage() {
  cat <<'EOF'
Usage: scripts/uninstall.sh [options]

Options:
  --prefix <dir>      Install prefix to uninstall from (default: ~/.local)
  --system            Uninstall from /usr/local using sudo
  --no-systemd        Skip stopping/disabling or reloading systemd user units
  -h, --help          Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --prefix)
      [[ $# -ge 2 ]] || { echo "ERROR: --prefix requires a path" >&2; exit 2; }
      PREFIX="$2"
      shift 2
      ;;
    --prefix=*)
      PREFIX="${1#*=}"
      shift
      ;;
    --system)
      SYSTEM_INSTALL=1
      PREFIX="/usr/local"
      shift
      ;;
    --no-systemd)
      RELOAD_SYSTEMD=0
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "ERROR: unknown option: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

info() { printf '\033[1;36m[omarchy-rocks]\033[0m %s\n' "$*"; }
run_priv() {
  if [[ "$SYSTEM_INSTALL" -eq 1 ]]; then
    sudo "$@"
  else
    "$@"
  fi
}

if [[ ! -d "${PREFIX}" ]]; then
  info "Prefix directory does not exist: ${PREFIX} (nothing to uninstall)"
  exit 0
fi

PREFIX="$(cd -- "${PREFIX}" && pwd)"

if [[ "${SYSTEM_INSTALL}" -eq 0 && "${RELOAD_SYSTEMD}" -eq 1 ]] && command -v systemctl >/dev/null 2>&1; then
  if systemctl --user show-environment >/dev/null 2>&1; then
    systemctl --user disable --now \
      omarchy-rocks-acp.socket \
      omarchy-rocks-mcp.socket \
      omarchy-rocks-control.socket \
      omarchy-rocks.service >/dev/null 2>&1 || true
  fi
fi

MANIFEST_FILE="${PREFIX}/share/omarchy-rocks/install_manifest.txt"
if [[ -f "${MANIFEST_FILE}" ]]; then
  while IFS= read -r file_path; do
    [[ -n "${file_path}" ]] || continue
    case "${file_path}" in
      "${PREFIX}"/*)
        run_priv rm -f -- "${file_path}"
        ;;
    esac
  done < "${MANIFEST_FILE}"
  run_priv rm -f -- "${MANIFEST_FILE}"
fi

# Fallback cleanup for binaries, compat symlinks, desktop/metainfo/icon, and systemd units
run_priv rm -f -- \
  "${PREFIX}/bin/omarchy-rocks" \
  "${PREFIX}/bin/aimvc" \
  "${PREFIX}/bin/aimvc-omarchy" \
  "${PREFIX}/share/applications/omarchy-rocks.desktop" \
  "${PREFIX}/share/applications/aimvc.desktop" \
  "${PREFIX}/share/metainfo/omarchy-rocks.metainfo.xml" \
  "${PREFIX}/share/icons/hicolor/scalable/apps/omarchy-rocks.svg" \
  "${PREFIX}/share/systemd/user/omarchy-rocks.service" \
  "${PREFIX}/share/systemd/user/omarchy-rocks-acp.socket" \
  "${PREFIX}/share/systemd/user/omarchy-rocks-mcp.socket" \
  "${PREFIX}/share/systemd/user/omarchy-rocks-control.socket" \
  "${PREFIX}/lib/systemd/user/omarchy-rocks.service" \
  "${PREFIX}/lib/systemd/user/omarchy-rocks-acp.socket" \
  "${PREFIX}/lib/systemd/user/omarchy-rocks-mcp.socket" \
  "${PREFIX}/lib/systemd/user/omarchy-rocks-control.socket" \
  "${PREFIX}/lib64/systemd/user/omarchy-rocks.service" \
  "${PREFIX}/lib64/systemd/user/omarchy-rocks-acp.socket" \
  "${PREFIX}/lib64/systemd/user/omarchy-rocks-mcp.socket" \
  "${PREFIX}/lib64/systemd/user/omarchy-rocks-control.socket"

# Remove installed license notices and bundled stock skins/preroll assets
# without touching user-owned data (device.key, agent-workspace, custom drop-in skins/prerolls).
run_priv rm -rf -- \
  "${PREFIX}/share/licenses/omarchy-rocks" \
  "${PREFIX}/share/omarchy-rocks/skins/aimvc-lunar" \
  "${PREFIX}/share/omarchy-rocks/skins/musicvideoshow" \
  "${PREFIX}/share/omarchy-rocks/skins/solunaria"

run_priv rm -f -- \
  "${PREFIX}/share/omarchy-rocks/preroll/bezz-booth-decks.mp4" \
  "${PREFIX}/share/omarchy-rocks/preroll/bezz-clock-check.mp4" \
  "${PREFIX}/share/omarchy-rocks/preroll/bezz-walk-loop.mp4" \
  "${PREFIX}/share/omarchy-rocks/preroll/preroll-catalog.json"

# Prune empty directories created by install (never deleting non-empty dirs or PREFIX itself)
for d in \
  "${PREFIX}/bin" \
  "${PREFIX}/share/applications" \
  "${PREFIX}/share/metainfo" \
  "${PREFIX}/share/icons/hicolor/scalable/apps" \
  "${PREFIX}/share/icons/hicolor/scalable" \
  "${PREFIX}/share/icons/hicolor" \
  "${PREFIX}/share/icons" \
  "${PREFIX}/share/licenses" \
  "${PREFIX}/share/omarchy-rocks/skins" \
  "${PREFIX}/share/omarchy-rocks/preroll" \
  "${PREFIX}/share/omarchy-rocks" \
  "${PREFIX}/share/systemd/user" \
  "${PREFIX}/share/systemd" \
  "${PREFIX}/share" \
  "${PREFIX}/lib/systemd/user" \
  "${PREFIX}/lib/systemd" \
  "${PREFIX}/lib" \
  "${PREFIX}/lib64/systemd/user" \
  "${PREFIX}/lib64/systemd" \
  "${PREFIX}/lib64"; do
  if [[ -d "${d}" ]]; then
    run_priv rmdir "${d}" 2>/dev/null || true
  fi
done

# Refresh desktop/icon caches only if the directories remain present
if [[ -d "${PREFIX}/share/applications" ]] && command -v update-desktop-database >/dev/null 2>&1; then
  run_priv update-desktop-database "${PREFIX}/share/applications" >/dev/null 2>&1 || true
fi
if [[ -d "${PREFIX}/share/icons/hicolor" ]] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
  run_priv gtk-update-icon-cache -f -t "${PREFIX}/share/icons/hicolor" >/dev/null 2>&1 || true
fi

if [[ "${SYSTEM_INSTALL}" -eq 0 && "${RELOAD_SYSTEMD}" -eq 1 ]] && command -v systemctl >/dev/null 2>&1; then
  if systemctl --user show-environment >/dev/null 2>&1; then
    systemctl --user daemon-reload || true
  fi
fi

info "Uninstalled omarchy-rocks from ${PREFIX}"
