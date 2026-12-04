# OmarchyTV (Native Omarchy Desktop Showcase)

An independent open-source native C++ / Qt 6 Quick live TV & channel player built by Nexartis for Omarchy Linux — designed as a **reference architecture and UI/UX showcase** for future Omarchy desktop apps.

## Showcase Architecture (Borrowable by Future Omarchy Apps)

Zero KDE/KF6 dependencies, zero Material chrome leaks — built strictly on pure Qt 6 (`QtQuick.Controls.Basic` + `QtQuick.Effects.MultiEffect` + `Qt6::DBus` + `Qt6::Multimedia`):

- **`src/OmarchyUI/` (`import OmarchyUI`):** Reusable QML design system mirroring Omarchy shell's grammar — tokenized spacing/typography/motion (`Tokens`), GPU-tinted Retina SVG iconography (`Icon` + 26 MIT Lucide-style SVGs), frosted glass surfaces (`GlassPanel`), `EdgeMist`-inspired gradient scrims (`EdgeScrim`), `ActionButton`, `IconButton`, `PillBadge`, `SearchField`, `ToggleRow`, `ModalSheet`, and `ToastOverlay`.
- **Platform Bridges (`src/`):**
  - `Theme` — watches `~/.local/state/omarchy/current/theme/colors.toml` + Hyprland `decoration:rounding` live and derives a balanced dark/light tonal surface ladder (`canvas`, `surface1`, `surface2`, `surfaceRaised`, `glassFill`, `glassBorder`, `hairline`, `accentSoft`, `accentGlow`).
  - `MprisService` — native `org.mpris.MediaPlayer2` + `.Player` D-Bus service (hardware media keys + Omarchy bar media widget).
  - `IdleInhibitor` — `org.freedesktop.ScreenSaver` D-Bus inhibit during active playback (releases immediately on pause/stop).
  - `SingleInstance` — `QLocalServer` IPC so launching `omarchytv` or `omarchytv --channel mvc-live` focuses the existing window instead of duplicating.
  - `Translator` — live Omarchy language switching with RTL mirroring and plural JSON catalogs (`en`, `da`).
- **Typed C++ MVVM Core:** `ChannelModel` (`QAbstractListModel`) + `ChannelFilterModel` (`QSortFilterProxyModel`) with live search, category filters, favorites persistence, rich `#EXTINF` M3U parsing, and stateless OmarchyTV partner-door session bootstrap (`platform: "omarchy-linux"`).

## Features

- **Full-Bleed Cinema Stage & Ambient Glow:** Edge-to-edge hardware-accelerated video with toggleable `MultiEffect` ambient color bleed (`B`) and an editorial landing hero.
- **Auto-Hiding Floating Glass HUD:** Centered frosted-glass transport dock, top channel badge (`● LIVE` + resolution pill), soft `EdgeScrim` bands, and blank cursor after inactivity.
- **Slide-Over Glass Channel Guide (`G`):** Instant `/` search, category pills (`All`, `Live`, `Favorites`, `Open`, `Custom`), and one-click favorite stars.
- **Command Palette (`Ctrl+K`):** Keyboard-first Raycast/Linear-style switcher for every channel and action.
- **Stream Telemetry (`I`) & Mini / PiP Mode (`P`):** Monospace "Stats for Nerds" HUD and compact borderless 16:9 corner player.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Enter` | Watch selected channel |
| `Space` | Play or pause |
| `↑` / `↓` or `PgUp` / `PgDn` | Previous / next channel |
| `G` | Toggle glass channel guide |
| `Ctrl+K` | Open command palette |
| `/` | Focus channel filter |
| `F` | Toggle fullscreen |
| `P` | Toggle mini / PiP player |
| `B` | Toggle ambient cinema glow |
| `I` | Toggle stream telemetry HUD |
| `M` | Mute or unmute |
| `R` | Reload current stream |
| `A` | Add M3U playlist (URL or local file) |
| `S` | Channel settings |
| `?` | Keyboard shortcuts |
| `Esc` | Close popup / guide / exit mini or fullscreen |
| `Q` | Quit |

## Build, Test & Install

```bash
./bin/test -V
cmake --install build --prefix ~/.local
```

Optional CLI flags & environment overrides:

```bash
omarchytv --channel mvc-live
OMARCHYTV_MVC_ORIGIN=http://127.0.0.1:8787 omarchytv
```
