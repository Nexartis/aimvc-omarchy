# OmarchyTV (Native Omarchy Desktop + Bezz AI Curator Showcase)

An independent open-source native C++ / Qt 6 Quick live TV & AI-curated channel player built by Nexartis for Omarchy Linux — designed as a **reference architecture and UI/UX showcase** for future Omarchy desktop apps.

## Showcase Architecture (Borrowable by Future Omarchy Apps)

Zero KDE/KF6 dependencies, zero Material chrome leaks, zero Node/Python runtime — built strictly on pure Qt 6 (`QtQuick.Controls.Basic` + `QtQuick.Effects.MultiEffect` + `Qt6::DBus` + `Qt6::Multimedia`):

- **`src/OmarchyUI/` (`import OmarchyUI`):** Reusable QML design system mirroring Omarchy shell's grammar — tokenized spacing/typography/motion (`Tokens`), GPU-tinted Retina SVG iconography (`Icon` + 32 MIT Lucide-style SVGs), frosted glass surfaces (`GlassPanel`), `EdgeMist`-inspired gradient scrims (`EdgeScrim`), `ActionButton`, `IconButton`, `PillBadge`, `SearchField`, `ToggleRow`, `ModalSheet`, and `ToastOverlay`.
- **Native Omarchy Agent OS (`src/agent/`):** Mirrors `dj-squircle-studio`'s native Omarchy Agent OS standard in pure C++20:
  - `OmarchyHostProbe` — detects `omarchy-default-agent`, installed harnesses, `superwhisper` dictation, `omarchy-local-ai`, `agy mcp`, and `yt-dlp`.
  - `AcpClient` — persistent `agy acp` stdio JSON-RPC client with zero API-key pasting and strict `session/request_permission` scoping to `bezz_*` / `omarchytv` tools.
  - `McpLoopbackServer` — embedded `QTcpServer` (`127.0.0.1:<port>/mcp`, `0600` bearer token, `~/.local/state/omarchytv/runtime.json`) + single-binary **`omarchytv --mcp-bridge`** (`agy mcp add omarchytv omarchytv --mcp-bridge`).
  - `ConsentStore` — `0600` scoped OS-Agent grant (`Observe` / `Co-Drive` / `Autopilot`), instant **Take the Wheel**, and built-in **Local Curator** fallback.
- **Open & Configurable Connectors (`src/connectors/`):**
  - **YouTube (`yt-dlp`):** Zero-key flat metadata search, channel/playlist import, and just-in-time stream resolution + next-track prefetch.
  - **Internet Archive (`archive.org`):** Zero-key public-domain cinema & concert search + direct MP4 resolution.
  - **Partner Broadcasters, IPTV/M3U, & Local Media (`~/Videos`):** Stateless OmarchyTV partner door (`musicvideochannel.ai`), M3U parser, and local folder scanner.
- **OS Platform Bridges (`src/`):** Live `Theme` tonal elevation ladder (`colors.toml` + Hyprland rounding), `MprisService` (`org.mpris.MediaPlayer2`), `IdleInhibitor` (`org.freedesktop.ScreenSaver`), `SingleInstance` (`QLocalServer`), and `Translator` (`en`, `da`, RTL).

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Enter` | Watch selected channel |
| `Space` | Play or pause |
| `↑` / `↓` or `PgUp` / `PgDn` | Previous / next channel |
| `G` | Toggle glass channel guide |
| `J` / `Ctrl+J` | Toggle **Bezz** AI curator & smart channel builder |
| `Shift+N` | Next track in active Smart Channel |
| `Ctrl+K` | Open command palette |
| `/` | Focus channel filter |
| `F` | Toggle fullscreen |
| `P` | Toggle mini / PiP player |
| `B` | Toggle ambient cinema glow |
| `I` | Toggle stream telemetry HUD |
| `M` | Mute or unmute |
| `R` | Reload current stream |
| `A` | Add M3U playlist (URL or local file) |
| `S` | Channel & connector settings |
| `?` | Keyboard shortcuts |
| `Esc` | Close popup / rail / guide / exit mini or fullscreen |
| `Q` | Quit |

## Build, Test & Install

```bash
./bin/test -V
cmake --install build --prefix ~/.local
```

CLI modes & environment overrides:

```bash
omarchytv --channel mvc-live
omarchytv --mcp-bridge
OMARCHYTV_MVC_ORIGIN=http://127.0.0.1:8787 omarchytv
```
