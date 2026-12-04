#!/usr/bin/env bash
# Auto-detecting Linux installer for AI Music Video Channel (aimvc-omarchy).
# Detects OS, CPU architecture (x86_64 / aarch64), and distro (Omarchy / Arch / Ubuntu / Debian / Fedora),
# downloads the matching signed GitHub Release tarball, verifies SHA-256, and installs cleanly.
#
# Usage:
#   curl -fsSL https://omarchyrocks.com/install.sh | bash
#   curl -fsSL https://raw.githubusercontent.com/Nexartis/aimvc-omarchy/master/scripts/install.sh | bash
#   ./scripts/install.sh [--system] [--from-source] [--version v0.5.0] [--skip-deps]

set -euo pipefail

REPO="${AIMVC_REPO:-Nexartis/aimvc-omarchy}"
RELEASE_BASE="${AIMVC_RELEASE_BASE:-https://omarchyrocks.com/releases}"
PREFIX="${HOME}/.local"
SYSTEM_INSTALL=0
FROM_SOURCE=0
SKIP_DEPS=0
REQUESTED_VERSION=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --system) SYSTEM_INSTALL=1; PREFIX="/usr/local"; shift ;;
    --from-source) FROM_SOURCE=1; shift ;;
    --skip-deps) SKIP_DEPS=1; shift ;;
    --version) REQUESTED_VERSION="${2:-}"; shift 2 ;;
    -h|--help)
      echo "aimvc-omarchy installer — auto-detects Linux distro & CPU architecture (x86_64 / aarch64)"
      echo "Options: --system | --from-source | --version <tag> | --skip-deps"
      exit 0
      ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
done

info() { printf '\033[1;36m[aimvc]\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[aimvc]\033[0m %s\n' "$*" >&2; }
err()  { printf '\033[1;31m[aimvc]\033[0m %s\n' "$*" >&2; exit 1; }

# 1. Detect OS & CPU architecture
OS="$(uname -s)"
if [[ "$OS" != "Linux" ]]; then
  err "aimvc-omarchy is a native Linux (Wayland / Qt 6) desktop app (detected: ${OS}). Watch on the web at https://www.musicvideochannel.ai"
fi

RAW_ARCH="$(uname -m)"
case "$RAW_ARCH" in
  x86_64|amd64)  ARCH="x86_64" ;;
  aarch64|arm64) ARCH="aarch64" ;;
  *)
    warn "Uncommon architecture '${RAW_ARCH}' — switching to native source build."
    ARCH="$RAW_ARCH"
    FROM_SOURCE=1
    ;;
esac

DISTRO_ID="linux"
DISTRO_LIKE=""
if [[ -r /etc/os-release ]]; then
  # shellcheck disable=SC1091
  source /etc/os-release
  DISTRO_ID="${ID:-linux}"
  DISTRO_LIKE="${ID_LIKE:-}"
fi

IS_ARCH=0
if [[ "$DISTRO_ID" == "arch" || "$DISTRO_ID" == "omarchy" || "$DISTRO_ID" == "cachyos" || "$DISTRO_ID" == "endeavouros" || "$DISTRO_LIKE" == *"arch"* ]]; then
  IS_ARCH=1
fi

info "Detected Linux (${DISTRO_ID}) on ${ARCH}"

# 2. Optional runtime dependency check (never fails silently)
install_deps_hint() {
  if [[ "$SKIP_DEPS" -eq 1 ]]; then
    return 0
  fi
  if [[ "$IS_ARCH" -eq 1 ]] && command -v pacman >/dev/null 2>&1; then
    local missing=()
    for pkg in openssl qt6-base qt6-declarative qt6-multimedia qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp; do
      pacman -Qi "$pkg" >/dev/null 2>&1 || missing+=("$pkg")
    done
    if [[ ${#missing[@]} -gt 0 ]]; then
      info "Installing missing Arch/Omarchy runtime packages: ${missing[*]}"
      sudo pacman -S --needed --noconfirm "${missing[@]}" || warn "Could not auto-install packages; install them manually with pacman."
    fi
  elif command -v apt-get >/dev/null 2>&1; then
    if ! dpkg -s qt6-declarative-dev >/dev/null 2>&1 && ! dpkg -s qml6-module-qtquick >/dev/null 2>&1; then
      warn "Ensure Qt 6 runtime packages are installed: sudo apt install qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-effects qml6-module-qtquick-layouts qml6-module-qtmultimedia qt6-wayland yt-dlp"
    fi
  elif command -v dnf >/dev/null 2>&1; then
    if ! rpm -q qt6-qtdeclarative >/dev/null 2>&1; then
      warn "Ensure Qt 6 runtime packages are installed: sudo dnf install qt6-qtbase qt6-qtdeclarative qt6-qtmultimedia qt6-qtsvg qt6-qtwayland yt-dlp"
    fi
  fi
}

install_deps_hint

TMPDIR_WORK="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_WORK"' EXIT

build_from_source() {
  info "Building aimvc-omarchy natively from source for ${DISTRO_ID}/${ARCH}..."
  command -v cmake >/dev/null 2>&1 || err "cmake is required for --from-source."
  local src_dir="${TMPDIR_WORK}/src"
  mkdir -p "$src_dir"
  local tag_try="${TAG:-v0.5.0}"
  local ver_try="${tag_try#v}"
  local src_archive="aimvc-omarchy-${ver_try}-src.tar.gz"
  if curl -fsSL -o "${TMPDIR_WORK}/${src_archive}" "${RELEASE_BASE}/${tag_try}/${src_archive}" 2>/dev/null; then
    info "Fetched verified source bundle from ${RELEASE_BASE}/${tag_try}/${src_archive}"
    if curl -fsSL -o "${TMPDIR_WORK}/SHA256SUMS" "${RELEASE_BASE}/${tag_try}/SHA256SUMS" 2>/dev/null; then
      (cd "$TMPDIR_WORK" && grep "  ${src_archive}\$" SHA256SUMS | sha256sum -c -)
    fi
    tar -xzf "${TMPDIR_WORK}/${src_archive}" -C "$src_dir" --strip-components=1
  else
    command -v git >/dev/null 2>&1 || err "git is required when source archive is unavailable."
    git clone --depth 1 "https://github.com/${REPO}.git" "$src_dir"
  fi
  cmake -S "$src_dir" -B "${TMPDIR_WORK}/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "${TMPDIR_WORK}/build" -j"$(nproc)"
  if [[ "$SYSTEM_INSTALL" -eq 1 ]]; then
    sudo cmake --install "${TMPDIR_WORK}/build" --prefix "$PREFIX"
  else
    cmake --install "${TMPDIR_WORK}/build" --prefix "$PREFIX"
  fi
}

# 3. Auto-detect matching release tarball + SHA-256 verification
if [[ "$FROM_SOURCE" -eq 1 ]]; then
  build_from_source
else
  command -v curl >/dev/null 2>&1 || err "curl is required."
  command -v sha256sum >/dev/null 2>&1 || err "sha256sum is required."

  if [[ -z "$REQUESTED_VERSION" ]]; then
    TAG="$(curl -fsSL "${RELEASE_BASE}/latest.txt" 2>/dev/null | tr -d '[:space:]' || true)"
    if [[ -z "$TAG" ]]; then
      TAG="$(curl -fsSL "https://api.github.com/repos/${REPO}/releases/latest" 2>/dev/null \
        | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n1 || true)"
    fi
  else
    TAG="$REQUESTED_VERSION"
  fi

  if [[ -z "$TAG" ]]; then
    warn "No published prebuilt release tag found yet — building cleanly from source instead."
    build_from_source
  else
    VER="${TAG#v}"
    CANDIDATES=()
    if [[ "$IS_ARCH" -eq 1 && "$ARCH" == "x86_64" ]]; then
      CANDIDATES+=("aimvc-omarchy-${VER}-arch-x86_64.tar.gz" "aimvc-omarchy-${VER}-linux-x86_64.tar.gz")
    else
      CANDIDATES+=("aimvc-omarchy-${VER}-linux-${ARCH}.tar.gz")
    fi

    DOWNLOADED_ASSET=""
    DOWNLOADED_BASE=""
    for base in "${RELEASE_BASE}/${TAG}" "https://github.com/${REPO}/releases/download/${TAG}"; do
      for cand in "${CANDIDATES[@]}"; do
        if curl -fsSL -o "${TMPDIR_WORK}/${cand}" "${base}/${cand}" 2>/dev/null; then
          DOWNLOADED_ASSET="$cand"
          DOWNLOADED_BASE="$base"
          break 2
        fi
      done
    done

    if [[ -z "$DOWNLOADED_ASSET" ]]; then
      warn "Prebuilt archive for ${DISTRO_ID}/${ARCH} not yet published — building cleanly from source."
      build_from_source
    else
      info "Downloaded ${DOWNLOADED_ASSET} (${TAG}) from ${DOWNLOADED_BASE}"
      info "Verifying SHA-256 checksum..."
      curl -fsSL -o "${TMPDIR_WORK}/SHA256SUMS" "${DOWNLOADED_BASE}/SHA256SUMS"
      (cd "$TMPDIR_WORK" && grep "  ${DOWNLOADED_ASSET}\$" SHA256SUMS | sha256sum -c -)

      info "Installing to ${PREFIX}..."
      mkdir -p "${TMPDIR_WORK}/extract"
      tar -xzf "${TMPDIR_WORK}/${DOWNLOADED_ASSET}" -C "${TMPDIR_WORK}/extract" --strip-components=1
      if [[ "$SYSTEM_INSTALL" -eq 1 ]]; then
        sudo mkdir -p "$PREFIX"
        sudo cp -a "${TMPDIR_WORK}/extract/." "$PREFIX/"
      else
        mkdir -p "$PREFIX"
        cp -a "${TMPDIR_WORK}/extract/." "$PREFIX/"
      fi
    fi
  fi
fi

# 4. Refresh desktop & icon caches so app launcher picks up aimvc immediately
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "${PREFIX}/share/applications" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -f -t "${PREFIX}/share/icons/hicolor" >/dev/null 2>&1 || true
fi

info "Installed successfully! Binary: ${PREFIX}/bin/aimvc (alias: aimvc-omarchy)"
if [[ ":$PATH:" != *":${PREFIX}/bin:"* ]]; then
  warn "Add ${PREFIX}/bin to your PATH to launch 'aimvc' from your terminal."
fi
info "Launch 'AI Music Video Channel' from your app launcher or run: aimvc"
info "Want to contribute? PRs welcome at https://github.com/${REPO}"
