# Contributing to AI Music Video Channel (`aimvc`)

Thank you for contributing! This project also serves as a **reference showcase for native Omarchy Linux C++17 / Qt 6 Quick apps**, so we keep code quality, modularity, visual craft, and security invariants high.

## Prerequisites (Arch / Omarchy Linux)

```bash
sudo pacman -S --needed base-devel cmake openssl qt6-base qt6-declarative \
  qt6-multimedia qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp
```

## Development Loop

```bash
# Build & run the full offscreen QtTest suite (unit + QML + i18n + Ed25519 + MCP + ACP + skins)
./bin/test -V

# Live 8-surface OAEI E2E QA harness (requires running aimvc instance)
./bin/qa-oaei

# Static QML lint (must stay clean of layout/property/shadowing warnings)
/usr/lib/qt6/bin/qmllint -I src --unqualified disable src/Main.qml src/OmarchyUI/*.qml src/views/*.qml

# Validate AppStream metadata
appstreamcli validate --no-net share/aimvc.metainfo.xml

# Visual offscreen verification across tile sizes, dark, light, Danish, and RTL Arabic
omarchy agent look app --size 1280x760 -- ./build/aimvc
omarchy agent look app --size 460x380 --keys "j" -- ./build/aimvc
omarchy agent look app --size 1280x760 --theme catppuccin-latte -- ./build/aimvc
omarchy agent look app --size 1280x760 --language da --keys "g" -- ./build/aimvc
omarchy agent look app --size 1280x760 --language ar --keys "g" -- ./build/aimvc

# Install locally to ~/.local/bin/aimvc + desktop entry
cmake --install build --prefix ~/.local
```

## Coding & Architecture Rules

1. **Respect layer boundaries** (see [ARCHITECTURE.md](ARCHITECTURE.md)):
   - `src/platform/` (`omarchy_platform`) and `src/agent/{omarchy_host_probe,consent_store,acp_client,cli_agent_client,mcp_loopback}.*` (`omarchy_agent_os`) must remain **app-agnostic** (parameterized via `AppIdentity`).
   - `src/OmarchyUI/` must remain pure `QtQuick.Controls.Basic` + `QtQuick.Effects` — **no `QtQuick.Controls.Material` or KDE Frameworks imports**.
2. **Never block the Qt event loop:** All network, subprocess (`yt-dlp`, `agy acp`), and MCP tool calls must be asynchronous.
3. **Zero compiler & QML warnings:** Builds compile with `-Wall -Wextra -Wnon-virtual-dtor`; `windowLoadsAndAnswersTheKeyboard()` fails on any runtime QML warning. Use `Font.DemiBold` (never `Font.SemiBold`).
4. **Keep i18n catalogs synchronized:** Every user-facing string must use `qsTr(...)` / `tr(...)` and appear in both `src/i18n/en.json` and `src/i18n/da.json` (`englishCatalogListsEveryString` and `catalogsMatchTheEnglishOne` enforce this automatically).
5. **Preserve security invariants:** All secret/state writes (`device.key`, `enrollment.json`, `agent-os-token`, `runtime.json`) use `omarchy::fs::writeAtomicFile(..., true)`; all subprocess inputs pass `--`; ACP permission checks validate structured tool names rather than substring-matching arguments.

## Pull Request & Review Process

1. Fork the repository and branch from `master` (never push directly to protected branches).
2. Keep PRs focused, include unit tests for any logic/security/protocol changes, and attach screenshots for UI or skin updates.
3. Open a Pull Request using our PR template — CI automatically runs build, `./bin/test -V`, headless CLI/install checks, and `qmllint`, and `@tony-nexartis` is automatically assigned via `.github/CODEOWNERS` for review and approval before merge.

## Pull Request Checklist

- [ ] `./bin/test -V` passes 100% with 0 compiler and 0 QML warnings
- [ ] `./bin/qa-oaei` passes all 8 live surfaces
- [ ] `qmllint` and `appstreamcli validate --no-net share/aimvc.metainfo.xml` report 0 warnings
- [ ] Visual changes verified with `omarchy agent look app` (quarter-tile + desktop + `catppuccin-latte` light + RTL)
- [ ] New strings added to `src/i18n/en.json` and `src/i18n/da.json`
- [ ] Security-sensitive changes include unit tests in `tests/aimvc_tests.cpp`
