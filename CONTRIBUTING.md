# Contributing to OmarchyTV Desktop

Thank you for contributing! This project doubles as a **reference showcase for native Omarchy Linux C++ / Qt 6 Quick apps**, so we keep code quality, modularity, visual craft, and security invariants high.

## Prerequisites (Arch / Omarchy Linux)

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-multimedia \
  qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp
```

## Development Loop

```bash
# Build & run the full offscreen QtTest suite (unit + QML + i18n + MCP + ACP security)
./bin/test -V

# Static QML lint (must stay clean of layout/property/shadowing warnings)
/usr/lib/qt6/bin/qmllint -I src --unqualified disable src/Main.qml src/OmarchyUI/*.qml src/views/*.qml

# Visual offscreen verification across dark, light, Danish, RTL Arabic, and dialogs
omarchy agent look app --size 1180x700 -- ./build/omarchytv
omarchy agent look app --size 1180x700 --theme catppuccin-latte -- ./build/omarchytv
omarchy agent look app --size 1180x700 --keys "J" -- ./build/omarchytv
omarchy agent look app --size 1180x700 --keys "Shift+J" -- ./build/omarchytv
omarchy agent look app --size 1180x700 --language ar --keys "G" -- ./build/omarchytv

# Install locally to ~/.local/bin/omarchytv + desktop entry
cmake --install build --prefix ~/.local
```

## Coding & Architecture Rules

1. **Respect layer boundaries** (see [ARCHITECTURE.md](ARCHITECTURE.md)):
   - `src/platform/` (`omarchy_platform`) and `src/agent/{omarchy_host_probe,consent_store,acp_client,mcp_loopback}.*` (`omarchy_agent_os`) must remain **app-agnostic** (parameterized via `AppIdentity`, never hardcoded to TV logic).
   - `src/OmarchyUI/` must remain pure `QtQuick.Controls.Basic` + `QtQuick.Effects` — **no `QtQuick.Controls.Material` or KDE Frameworks imports**.
2. **Never block the Qt event loop:** All network, subprocess (`yt-dlp`, `agy acp`), and MCP tool calls must be asynchronous (no nested `QEventLoop` inside TCP/UI handlers).
3. **Zero compiler & QML warnings:** Builds compile with `-Wall -Wextra -Wnon-virtual-dtor`; `windowLoadsAndAnswersTheKeyboard()` fails on any runtime QML warning.
4. **Keep i18n catalogs synchronized:** Every user-facing string must use `qsTr(...)` / `tr(...)` and appear in both `src/i18n/en.json` and `src/i18n/da.json` (`englishCatalogListsEveryString` and `catalogsMatchTheEnglishOne` enforce this automatically).
5. **Preserve security invariants:** All secret/state writes use `omarchy::fs::writeAtomicFile(..., true)`; all subprocess inputs pass `--`; ACP permission checks must validate structured tool names rather than substring-matching arguments.

## Pull Request Checklist

- [ ] `./bin/test -V` passes 100% with 0 compiler and 0 QML warnings
- [ ] `qmllint` reports 0 layout, property, or shadowing warnings
- [ ] Visual changes verified with `omarchy agent look app` (dark + `catppuccin-latte` light + RTL)
- [ ] New strings added to `src/i18n/en.json` and `src/i18n/da.json`
- [ ] Security-sensitive changes include unit tests in `tests/omarchytv_tests.cpp`
