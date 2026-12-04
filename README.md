# AI Music Video Channel (`aimvc-omarchy`)

![AI Music Video Channel](docs/screenshot.png)

An open-source native **C++17 / Qt 6 Quick** broadcast & personal VoD archive player built for **Omarchy Linux** — pairing the 24/7 **AI Music Video Channel** (`musicvideochannel.ai`) with **Bezz**, an Omarchy Agent OS AI curator for building, organizing, and sharing playlists from open internet video sources.

## Highlights

- **24/7 Flagship Broadcast:** Live HLS playback from `musicvideochannel.ai` with real-time On Air show/track progress, weekly schedule guide, and **one-time passwordless Sentinel email + Ed25519 machine enrollment** (provisions a Nexartis Sentinel login usable across `musicvideochannel.ai` and `musicvideoshow.ai`).
- **Bezz — Native Omarchy Agent OS Curator (`J`):** Connects to your configured Omarchy OS agent (`agy`, `opencode`, `claude`, `codex`, `pi`, or local curator fallback) with zero API keys, live `0600` loopback MCP (`aimvc --mcp-bridge`), `Observe` / `Co-Drive` / `Autopilot` authority modes, instant **Take the Wheel**, animated VJ equalizer, **Surprise Me** crate-digging, and interactive playlist cards with **Watch / Save / Edit / Share**.
- **Personal VoD & Open Internet Archive (100% Local, Zero Account Required):**
  - Search and curate across **YouTube** (`yt-dlp` + Atom RSS), **PeerTube / SepiaSearch**, **Internet Archive**, **NASA 4K**, **media.ccc.de**, **iptv-org** (legal Free-to-Air live TV), custom **M3U/M3U8**, and local **`~/Videos`**.
  - **Playlist Studio (`E` or double-click):** Drag-and-drop track reordering, drag-to-merge playlists in the guide, deduplicate, shuffle, link health checking, Bezz recursive expansion, and 20-step Undo (`Ctrl+Z`).
  - **4-Way Zero-Lock-In Sharing:** Serverless `aimvc://` compressed links (with legacy `omarchytv://` import support), `.m3u8`, `.aimvc.json`, and optional `gh gist` publishing with safe host-inspection preview on import.
- **Multi-Protocol LAN Casting (`C`):** Native Chromecast (CastV2 TLS), DLNA/UPnP Smart TVs & Roku, AirPlay (with automatic Safari QR fallback), Kodi, secondary HDMI/DP monitors, and an opt-in read-only LAN Web Receiver + crisp native QR code.
- **Native Omarchy Craft (`src/OmarchyUI/` & `src/platform/`):** Pure `QtQuick.Controls.Basic` + `MultiEffect` glassmorphism + GPU-accelerated Mandelbrot micro-detail gradient swirl backdrop, bundled **Poppins** + **JetBrains Mono** fonts, Studio Obsidian brand theme with live Omarchy `colors.toml` toggle, TV-first floating controls over full-bleed video (`Fill`/`Fit`), VoD scrubber/speed/captions, Hyprland window rounding, fluid responsive tiling (vertical splits, quarter-tiles, 4K TVs), full MPRIS2 + PipeWire video role, idle inhibition, and live Omarchy language switching (`en`, `da`, RTL).

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Enter` | Watch selected channel |
| `Space` | Play or pause |
| `↑` / `↓` or `PgUp` / `PgDn` | Previous / next channel |
| `G` | Toggle AIMVC Guide & Weekly Schedule |
| `J` / `Ctrl+J` | Toggle **Bezz** AI curator |
| `Shift+J` | Bezz OS Agent permissions & harness/model picker |
| `E` | Edit active smart playlist in Playlist Studio |
| `Ctrl+Z` | Undo last playlist edit |
| `Shift+N` | Next track in active Smart Channel |
| `Ctrl+K` | Open Command Palette |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Scale / reset UI zoom |
| `/` | Focus guide search filter |
| `F` | Toggle fullscreen |
| `P` | Toggle mini / PiP player |
| `B` | Toggle ambient cinema glow |
| `I` | Toggle stream telemetry HUD |
| `M` | Mute or unmute (mouse wheel over video adjusts volume) |
| `R` | Reload current stream |
| `A` / `S` | Add M3U or share link / Channel settings |
| `?` / `Esc` / `Q` | Shortcuts / Close overlay / Quit |

## Build, Test & Install (Arch / Omarchy Linux)

```bash
sudo pacman -S --needed base-devel cmake openssl qt6-base qt6-declarative \
  qt6-multimedia qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp

./bin/test -V
cmake --install build --prefix ~/.local
```

CLI modes:

```bash
aimvc --channel mvc-live
aimvc --mcp-bridge
aimvc --version
```

## License

Source code is licensed under the **MIT License** — see [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for bundled fonts, icons, and Nexartis brand asset notices.
