# AI Music Video Channel (`aimvc`) — Architecture & Reusable Omarchy App Baseline

`aimvc` is structured as a **reference C++17 / Qt 6 Quick desktop application** for Omarchy Linux. Its reusable layers (`omarchy_platform`, `omarchy_agent_os`, and `OmarchyUI`) have **zero TV-specific dependencies** and can be copied directly into any new native Omarchy desktop app.

---

## 1. Layered Target Architecture (`CMakeLists.txt`)

```mermaid
flowchart TD
    App["aimvc executable (src/main.cpp + src/views/)"] --> Core["aimvc_core (Channels, Connectors, Cast, Playlist Studio, BezzController)"]
    App --> UI["OmarchyUI QML Design Kit (src/OmarchyUI/)"]
    Core --> Agent["omarchy_agent_os (ACP, Headless CLI, Async Loopback MCP, Consent, Host Probe)"]
    Core --> Platform["omarchy_platform (Theme, SkinManager, FractalBackdrop, WavingFlag, DesktopWindowController, Translator, DeviceIdentity, MPRIS2, IdleInhibit, SingleInstance, fs_util)"]
    Agent --> Platform
```

| Layer | Directory / Target | App-Agnostic? | Responsibility |
| --- | --- | --- | --- |
| **Layer 1: Platform** | `src/platform/` (`omarchy_platform`) | **Yes** | Live `colors.toml` + Hyprland `decoration:rounding` tonal ladder + optional brand palette (`Theme`), declarative skin package discovery & hot-swap (`SkinManager`), GPU-textured living Mandelbrot sky (`FractalBackdrop`) & waving cloth flag (`WavingFlag`), Hyprland desktop-anchored shell collapse/expand (`DesktopWindowController`), live Omarchy language + CLDR plurals (`Translator`), `0600` Ed25519 machine identity (`DeviceIdentity`), MPRIS2 D-Bus (`MprisService`), ScreenSaver idle inhibit (`IdleInhibitor`), single-instance IPC (`SingleInstance`), `0600` atomic file IO & constant-time compare (`fs_util`), `AppIdentity`. |
| **Layer 2: Agent OS** | `src/agent/` (`omarchy_agent_os`) | **Yes** | Omarchy host discovery + live `~/.config/omarchy/defaults/agent` watcher (`OmarchyHostProbe` / `OmarchyAgentWatcher`), `0600` scoped permission grants (`ConsentStore`), multi-harness zero-key transports (`AcpClient` for `agy`/`opencode` with live model switching + `HeadlessCliClient` for `claude`/`codex`/`pi`), and async loopback HTTP MCP server with anti-DNS-rebinding + single-binary `--mcp-bridge` (`McpLoopbackServer`). |
| **Layer 3: Design System** | `src/OmarchyUI/` (`import OmarchyUI`) | **Yes** | Pure `QtQuick.Controls.Basic` + `QtQuick.Effects.MultiEffect` primitives (`Tokens`, `GlassPanel`, `EdgeScrim`, `Icon`, `AnimatedEq`, `ActionButton`, `IconButton`, `PillBadge`, `SearchField`, `ToggleRow`, `VolumeControl`, `ModalSheet`, `ToastOverlay`) + 47 original Teenage Engineering broadcast SVGs (`scripts/generate-te-icons-and-brands.py`). Zero KDE/KF6 or Material chrome. |
| **Layer 4: Domain & Views** | `src/`, `src/connectors/`, `src/cast/`, `src/views/` (`aimvc_core`) | App-specific | `ChannelModel` / `ChannelFilterModel`, `PlaylistItemsModel`, `PlaylistCodec`, `PrerollCatalog`, `Backend` (Sentinel Ed25519 enrollment, partner door + proactive refresh, live MVC schedule, smart channels, Undo stack), `ConnectorManager` (YouTube, PeerTube, Internet Archive, NASA 4K, CCC, iptv-org, Local), `CastManager` / `CastRelayServer` / `QrMatrix`, `BezzController`, and unified TV-first floating Cinema UI views. |

---

## 2. Security & Reliability Invariants

1. **Pre-Commit `0600` Secrets:** Ed25519 private keys (`device.key`), enrollment records (`enrollment.json`), MCP bearer tokens (`agent-os-token`), consent grants (`agent-os-consent.json`), device IDs (`device.json`), and `runtime.json` are written atomically via `omarchy::fs::writeAtomicFile(..., /*ownerOnly=*/true)`.
2. **Sentinel One-Time Email + Ed25519 Machine Proof-of-Possession:** Open-source binaries ship zero embedded secrets. Hosted `musicvideochannel.ai` HLS sessions require a verified Sentinel account bound to the machine's local Ed25519 key (`AIMVC_SESSION_V1` signed headers + 1–2h IP-bound `sid` + 120s live-window-only edge-cached segments).
3. **Loopback MCP Defense-in-Depth (`McpLoopbackServer`):** Binds strictly to `127.0.0.1:<ephemeral>`, caps concurrent connections, validates loopback `Host:`, rejects browser `Origin:` headers (`403`) and duplicate `Content-Length`/`Transfer-Encoding`, compares Bearer tokens in constant time via OpenSSL `CRYPTO_memcmp`, enforces a 2 MiB body cap, stops immediately on revocation/local-only, and dispatches all 26 Bezz tools asynchronously with `QPointer`.
4. **Structured ACP & CLI Permission Gate (`AcpClient` & `HeadlessCliClient`):** Explicitly denies shell/filesystem tools regardless of arguments, permits only `allow_once` on structured `bezz_` / `mcp__aimvc__*` tools or canonical symlink-checked schema reads under `/mcp/aimvc/`, validates CLI harness/model IDs, and confines headless CLI harnesses to read-only / strict-MCP scopes.
5. **Subprocess, Relay, & Stream Safety (`ConnectorManager`, `CastRelayServer`, `PlaylistCodec`, `Backend`):** Every `yt-dlp` / `ffprobe` / `ffmpeg` invocation validates target URLs (strict YouTube/public-HTTPS/local-media checks + `-protocol_whitelist file`), passes `--`, and enforces kill timers; share URI decoding uses bounded streaming zlib inflation and rejects `file://` / `javascript:` schemes; `CastRelayServer` allowlists media extensions and never exposes its secret `?t=` token in MCP responses; `SingleInstance` binds inside `$XDG_RUNTIME_DIR` with a `QLockFile`; authenticated network calls enforce `ManualRedirectPolicy` and HTTPS/loopback origins.
