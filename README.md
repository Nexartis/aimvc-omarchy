# The Omarchy Rocks Player (`aimvc-omarchy`)

> **v2.0.0 live now** · Unified 7-channel OCME network discovery, Liquid Glass UX, live HLS edge proxy, and Show Wheel switching (`Nexartis/aimvc-omarchy`, showcase at [nexartis.github.io/aimvc-omarchy](https://nexartis.github.io/aimvc-omarchy/)).

![AIMVC Lunar](docs/screenshot.png)

An open-source native **C++17 / Qt 6 Quick** Wayland broadcast & personal VoD archive player built for **Omarchy Linux** and Linux desktops — pairing live **OCME** 7-channel network broadcast playback (`musicvideochannel.ai` & `prod.ocmeregistry.com`) with **Bezz**, an Omarchy Agent OS AI curator for building, organizing, and sharing playlists from open internet video sources.

## Highlights

- **24/7 Flagship Broadcast & Unified Cinema Stage:** Live HLS playback from `musicvideochannel.ai` floating cleanly in front of the lunar watcher, with real-time On Air show/track progress, weekly schedule guide, and **one-time passwordless Sentinel email + Ed25519 machine enrollment**.
- **Declarative Skin Engine (`AIMVC Lunar` + `Solunaria` + User Drop-Ins):**
  - **AIMVC Lunar** *(default)*: Cyber-lunar astronaut watching a real-time waving **AI Music Video** flag over a living Mandelbrot micro-detail night sky, electric cyan/indigo obsidian palette, and bespoke Teenage Engineering broadcast iconography (47 original geometric SVGs).
  - **Solunaria · Anunnaki Archive**: Observatory terrace featuring the eight-pointed Star of Inanna (Dingir), Sharru ziggurats, Gaia-BH21 black hole, hammered-gold/lapis/Eridu-teal palette, 7 sacred-geometry icon overrides, and 3 matching Solunaria Bezz bumpers.
  - Switch live via the top-right **Skin** button, **Settings (`S`)**, **Command Palette (`Ctrl+K`)**, or **Bezz MCP** (`bezz_set_skin`). Drop custom skin folders into `~/.local/share/aimvc/skins/<id>/skin.json` and hit **Reload skins**.
- **Desktop-Anchored Minimize UI (`X`):** Collapses the outer desktop shell down to just the floating video player at its exact desktop coordinates on Hyprland — drag it anywhere on screen, then expand the shell contextually around wherever you placed it.
- **Instant Local Bezz Pre-Roll Bumpers:** Seamless 30fps H.264 looping Bezz broadcast bumpers play instantly while tuning or buffering (zero generic spinning loaders). Drop extra `.mp4`/`.webm` clips into `~/.local/share/aimvc/preroll/` to expand the rotation automatically.
- **Bezz — Native Omarchy Agent OS Curator (`J`):** Clean, distraction-free conversation & interactive crate rail connected to your Omarchy OS agent (`agy`, `opencode`, `claude`, `codex`, `pi`, or deterministic Local Curator) with zero API keys, live `0600` loopback MCP (`aimvc --mcp-bridge`, **26 strict Gemini/OpenAI JSON Schema tools** including complete crate inspection, metadata/tag editing, track reordering/sorting/creator-interleaving, in-place shuffling, crate reordering, track jumping, and undo), plus `Observe` / `Co-Drive` / `Autopilot` authority & harness/model settings tucked cleanly in **Settings (`S`)** / **`Shift+J`**.
- **Featured & Community Playlist Hub (Cloudflare D1 + Remote MCP):** Browse featured launch playlists and community drops right inside the Guide's **Discover** tab or at `https://omarchyrocks.com/#playlists` with full-text search, genre/mood metadata, 1–5★ ratings, and comments. Publishing, rating, and commenting are secured for authorized enrolled Omarchy machines & Sentinel members.
- **Personal VoD & Open Internet Archive (100% Local, Zero Account Required):**
  - Search and curate across **YouTube** (`yt-dlp` + Atom RSS), **PeerTube / SepiaSearch**, **Internet Archive**, **NASA 4K**, **media.ccc.de**, **iptv-org** (legal Free-to-Air live TV), custom **M3U/M3U8**, and local **`~/Videos`**.
  - **Playlist Studio (`E` or double-click):** Rich metadata editing (genre, mood, tags, description, curator note), inline URL quick-add, drag-and-drop & 1-click `↑↓` track reordering, drag-to-merge playlists in the guide, deduplicate, shuffle, link health checking, Bezz recursive expansion, and 20-step Undo (`Ctrl+Z`).
  - **Hover-Only Cinema Overlays & Default Launch Autoplay:** All player overlays stay hidden until you hover over the video; launches into the featured **DHH × Lex Fridman Podcast #501** episode by default (toggleable off anytime in Settings).
  - **4-Way Zero-Lock-In Sharing:** Serverless `aimvc://` compressed links (with legacy `omarchytv://` import support), `.m3u8`, `.aimvc.json`, and optional `gh gist` publishing with safe host-inspection preview on import.
- **Native Creator Upload & Collaborator Split Sheet Studio (`U`):** Click **Share Video** (`U`) to upload videos directly to your OCME Creator collection or submit to one or many Showrunners (including **AI Music Video Show** and **`omarchyrocks.com`**) with OpenSSL SHA-256 preflight, live Registry collaborator search, and authoritative 100% Split Sheets.
- **Bundled Curated Starter Playlists (7 Playlists · 119 Tracks):** Ships out of the box with curated playlists (*Sci-Fi Classics & Marathon*, *Late 80s Industrial & Goth Classics* with Bauhaus *Bela Lugosi's Dead* as Solunaria's theme default, *Best of DHH*, *The 80s Dance*, *Mavericks Big Wave Surfing*, *Technological Optimism*, and *Best of Lex Fridman*) — ready immediately with zero account required.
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
| `U` | **Have a video to share?** (OCME Upload & Split Sheet Studio) |
| `E` | Edit active smart playlist in Playlist Studio |
| `Ctrl+Z` | Undo last playlist edit |
| `Shift+P` / `Shift+N` | Previous / next track in active Smart Channel |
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

## Install on Linux (Auto-Detect OS & CPU Architecture)

The one-line installer automatically detects your Linux distribution (Omarchy / Arch / Ubuntu / Debian / Fedora) and CPU architecture (`x86_64` or `aarch64` / ARM64), verifies the release `SHA256SUMS` checksum, and installs `aimvc` (`aimvc-omarchy`) to `~/.local/bin`:

```bash
curl -fsSL https://omarchyrocks.com/install.sh | bash
```

Or directly from GitHub:

```bash
curl -fsSL https://raw.githubusercontent.com/Nexartis/aimvc-omarchy/master/scripts/install.sh | bash
```

Supported release targets (built automatically via [`.github/workflows/release.yml`](.github/workflows/release.yml)):
- **Arch / Omarchy Linux (`x86_64`)** — prebuilt `.tar.gz` + native [packaging/PKGBUILD](packaging/PKGBUILD)
- **Portable Linux (`x86_64`)** — prebuilt `.tar.gz` (Ubuntu / Debian / Fedora)
- **Linux ARM64 (`aarch64`)** — prebuilt `.tar.gz` (Omarchy ARM64, Raspberry Pi 5, ARM64 workstations)
- **Any other Linux target** — automatic `--from-source` CMake build fallback

## Build, Test & Install from Source (Arch / Omarchy Linux)

```bash
sudo pacman -S --needed base-devel cmake openssl qt6-base qt6-declarative \
  qt6-multimedia qt6-multimedia-ffmpeg qt6-svg qt6-wayland yt-dlp

# Build & run all 33 unit, QML, i18n, security, windowing, crate management, preroll, upload, and skin tests
./bin/test -V

# Install locally to ~/.local/bin/aimvc (plus skins, bumpers, desktop entry & icon)
cmake --install build --prefix ~/.local
```

Or package natively with Arch `makepkg` using [packaging/PKGBUILD](packaging/PKGBUILD).

## Contributing & Pull Requests

Contributions, new open-stream connectors, visual skins, and bug fixes are welcome!
- Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a PR.
- Fork the repository, create a feature branch, run `./bin/test -V` and `qmllint`, and open a Pull Request — every PR is reviewed and approved by the maintainer (`@tony-nexartis` via [`.github/CODEOWNERS`](.github/CODEOWNERS)) and validated by CI before merge.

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
