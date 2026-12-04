# AI Music Video Channel (`aimvc-omarchy`)

![AIMVC Lunar](docs/screenshot.png)

An open-source native **C++17 / Qt 6 Quick** Wayland broadcast & personal VoD archive player built for **Omarchy Linux** — pairing the 24/7 **AI Music Video Channel** (`musicvideochannel.ai`) with **Bezz**, an Omarchy Agent OS AI curator for building, organizing, and sharing playlists from open internet video sources.

## Highlights

- **24/7 Flagship Broadcast & Unified Cinema Stage:** Live HLS playback from `musicvideochannel.ai` floating cleanly in front of the lunar watcher, with real-time On Air show/track progress, weekly schedule guide, and **one-time passwordless Sentinel email + Ed25519 machine enrollment**.
- **Declarative Skin Engine (`AIMVC Lunar` + `Solunaria` + User Drop-Ins):**
  - **AIMVC Lunar** *(default)*: Cyber-lunar astronaut watching a real-time waving **AI Music Video** flag over a living Mandelbrot micro-detail night sky, electric cyan/indigo obsidian palette, and bespoke Teenage Engineering broadcast iconography (47 original geometric SVGs).
  - **Solunaria · Anunnaki Archive**: Observatory terrace featuring the eight-pointed Star of Inanna (Dingir), Sharru ziggurats, Gaia-BH21 black hole, hammered-gold/lapis/Eridu-teal palette, 7 sacred-geometry icon overrides, and 3 matching Solunaria Bezz bumpers.
  - Switch live via the top-right **Skin** button, **Settings (`S`)**, **Command Palette (`Ctrl+K`)**, or **Bezz MCP** (`bezz_set_skin`). Drop custom skin folders into `~/.local/share/aimvc/skins/<id>/skin.json` and hit **Reload skins**.
- **Desktop-Anchored Minimize UI (`X`):** Collapses the outer desktop shell down to just the floating video player at its exact desktop coordinates on Hyprland — drag it anywhere on screen, then expand the shell contextually around wherever you placed it.
- **Instant Local Bezz Pre-Roll Bumpers:** Seamless 30fps H.264 looping Bezz broadcast bumpers play instantly while tuning or buffering (zero generic spinning loaders). Drop extra `.mp4`/`.webm` clips into `~/.local/share/aimvc/preroll/` to expand the rotation automatically.
- **Bezz — Native Omarchy Agent OS Curator (`J`):** Connects to your configured Omarchy OS agent (`agy`, `opencode`, `claude`, `codex`, `pi`, or deterministic Local Curator) with zero API keys, live `0600` loopback MCP (`aimvc --mcp-bridge`, 13 strict Gemini/OpenAI JSON Schema tools), `Observe` / `Co-Drive` / `Autopilot` authority modes, instant **Take the Wheel**, **Surprise Me** crate-digging, and interactive playlist cards.
- **Personal VoD & Open Internet Archive (100% Local, Zero Account Required):**
  - Search and curate across **YouTube** (`yt-dlp` + Atom RSS), **PeerTube / SepiaSearch**, **Internet Archive**, **NASA 4K**, **media.ccc.de**, **iptv-org** (legal Free-to-Air live TV), custom **M3U/M3U8**, and local **`~/Videos`**.
  - **Playlist Studio (`E` or double-click):** Drag-and-drop track reordering, drag-to-merge playlists in the guide, deduplicate, shuffle, link health checking, Bezz recursive expansion, and 20-step Undo (`Ctrl+Z`).
  - **4-Way Zero-Lock-In Sharing:** Serverless `aimvc://` compressed links (with legacy `omarchytv://` import support), `.m3u8`, `.aimvc.json`, and optional `gh gist` publishing with safe host-inspection preview on import.
- **Multi-Protocol LAN Casting (`C`):** Native Chromecast (CastV2 TLS), DLNA/UPnP Smart TVs & Roku, AirPlay (with automatic Safari QR fallback), Kodi, secondary HDMI/DP monitors, and an opt-in read-only LAN Web Receiver + crisp native QR code.
- **Native Omarchy Craft (`src/OmarchyUI/` & `src/platform/`):** Pure `QtQuick.Controls.Basic` + `MultiEffect` glassmorphism, bundled **Poppins** + **JetBrains Mono** fonts, optional live Omarchy `colors.toml` theme toggle, Hyprland window rounding, fluid responsive tiling (vertical splits, quarter-tiles, 4K TVs), full MPRIS2 + PipeWire video role, idle inhibition, and live Omarchy language switching (`en`, `da`, RTL).

![Solunaria Skin](docs/screenshot-solunaria.png)

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Enter` | Watch selected channel |
| `Space` | Play or pause |
| `X` | Minimize UI to floating player / expand shell around player |
| `H` | Back to Home (keeps video playing in the floating stage) |
| `F` | Toggle fullscreen |
| `P` | Toggle mini / PiP player |
| `Z` | Toggle full-bleed Fill / Aspect Fit |
| `↑` / `↓` or `PgUp` / `PgDn` | Previous / next channel |
| `G` | Toggle AIMVC Guide & Weekly Schedule |
| `J` / `Ctrl+J` | Toggle **Bezz** AI curator |
| `Shift+J` | Bezz OS Agent permissions & harness/model picker |
| `C` | Cast to TV or LAN screen (QR / Chromecast / DLNA / AirPlay / Kodi) |
| `E` | Edit active smart playlist in Playlist Studio |
| `Ctrl+Z` | Undo last playlist edit |
| `Shift+N` | Next track in active Smart Channel |
| `[` / `]` | Decrease / increase VoD playback speed |
| `V` | Toggle closed captions |
| `Ctrl+K` | Open Command Palette (channels, commands, skins) |
| `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Scale / reset UI zoom |
| `/` | Focus guide search filter |
| `B` | Toggle ambient glow & living sky motion |
| `I` | Toggle stream telemetry HUD |
| `M` | Mute or unmute (mouse wheel over video adjusts volume) |
| `R` | Reload current stream |
| `A` / `S` | Add M3U or share link / Channel settings & Skin Picker |
| `?` / `Esc` / `Q` | Shortcuts / Close overlay / Quit |

## Build, Test & Install (Arch / Omarchy Linux)

```bash
sudo pacman -S --needed base-devel cmake openssl qt6-base qt6-declarative \
  qt6-multimedia qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp

# Build & run all 27 unit, QML, i18n, security, preroll, and skin tests
./bin/test -V

# Install locally to ~/.local/bin/aimvc (plus skins, bumpers, desktop entry & icon)
cmake --install build --prefix ~/.local
```

Or package natively with Arch `makepkg` using [packaging/PKGBUILD](packaging/PKGBUILD).

## CLI & Internal Omarchy Dev QA

```bash
aimvc --channel mvc-live      # Tune directly into the 24/7 broadcast
aimvc --mcp-bridge            # Run stdio <-> loopback HTTP MCP bridge for OS agents
aimvc --version               # Print version (headless-safe)

# Full 8-surface live E2E QA harness (process, 0600 secrets, loopback MCP security,
# stdio bridge, host agy registration, live playback + skin swap, cast relay, ACP, offscreen QML)
./bin/qa-oaei

# Validate AppStream metadata
appstreamcli validate --no-net share/aimvc.metainfo.xml
```

### Partner Broadcast Server & Testing Notes
- By default, `aimvc` connects to `https://www.musicvideochannel.ai` for the 24/7 partner HLS channel and Sentinel enrollment.
- For local or staging server testing, set an override in **Settings (`S`) -> Session origin override** or pass `AIMVC_MVC_ORIGIN=http://127.0.0.1:8787`.
- All personal VoD sources (YouTube, PeerTube, Internet Archive, NASA 4K, CCC, iptv-org, M3U, local media) and Bezz curation work 100% locally with zero external account required.

## Security & License

- See [SECURITY.md](SECURITY.md) for our `0600` secret handling, Ed25519 machine proof-of-possession, loopback MCP CSRF/DNS-rebinding defenses, and ACP tool-gating model.
- Source code and original UI vectors are licensed under the **MIT License** — see [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for bundled fonts and brand asset notices.
