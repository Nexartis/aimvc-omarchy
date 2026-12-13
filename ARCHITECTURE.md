# Omarchy Rocks (`omarchy-rocks`) — Architecture & Reusable Omarchy App Baseline

`omarchy-rocks` is a **reference C++20 / Qt 6 Quick desktop application and single-owner Agent OS daemon** for Omarchy Linux. It builds cleanly on top of the 6 [**OmarchyKit**](https://github.com/Nexartis/omarchy-kit) ([showcase](https://nexartis.github.io/omarchy-kit/)) library targets (`OmarchyKit::Core`, `OmarchyKit::Dbus`, `OmarchyKit::Crypto`, `OmarchyKit::AgentMesh`, `OmarchyKit::PlatformGui`, `OmarchyKit::UI`), with app-agnostic layers (`omarchy_platform`, `omarchy_agent_os`, and `OmarchyUI`) carrying zero TV-specific dependencies.

---

## 1. Layered Target Architecture (`CMakeLists.txt`)

```mermaid
flowchart TD
    App["omarchy-rocks executable (src/main.cpp + src/views/)"] --> Core["omarchy_rocks_core (Channels, HLS Proxy, Connectors, Cast, BezzController, RocksDaemon, RocksCLI)"]
    App --> UI["OmarchyUI + OmarchyKit::UI (src/OmarchyUI/ + Omarchy.UI 1.0)"]
    Core --> Agent["omarchy_agent_os (ACP Client, Headless CLI, Dual-Spec MCP, Consent, Host Probe)"]
    Core --> Platform["omarchy_platform (Theme, SkinManager, FractalBackdrop, WavingFlag, DesktopWindowController, Translator, DeviceIdentity, MPRIS2, IdleInhibit, SingleInstance, fs_util)"]
    Agent --> Platform
    Agent --> KitMesh["OmarchyKit::AgentMesh (SqliteStore/SQLCipher, AcpServer, McpServer, ActionGate, RuntimeGrantStore, MeshClient, PrivacyShieldLock, AgentsDirProjection)"]
    Platform --> KitBase["OmarchyKit::Core + Dbus + Crypto + PlatformGui + UI"]
```

| Layer | Directory / Target | App-Agnostic? | Responsibility |
| --- | --- | --- | --- |
| **Layer 0: OmarchyKit** | `OmarchyKit::{Core,Dbus,Crypto,AgentMesh,PlatformGui,UI}` | **Yes** | Shared C++20 foundation: `AppIdentity`, `FsUtil`, `PosixListenFds`, `PeerProvenance` (`SO_PEERCRED` + trusted UI binary allowlist), `UnixJsonRpcServer`/`Client`, `HealthV2`, `PrivacyRedactor`, `DeviceIdentity` (Ed25519 + ML-DSA-65), `ReceiptSigner`, `SqliteStore` (**SQLCipher** encrypted persistence, zero `libsqlite3`), `AcpServer` (`acp.v2`), `McpServer` (dual-spec `2025-11-25` + `2026-07-28`), `ActionGate`, `RuntimeGrantStore`, `PeerAdmissionPolicyStore`, `MeshClient`, `PrivacyShieldLock`, `AgentsDirProjection`, and `Omarchy.UI 1.0` QML components. |
| **Layer 1: Platform** | `src/platform/` (`omarchy_platform`) | **Yes** | Live `colors.toml` + Hyprland `decoration:rounding` tonal ladder + optional brand palette (`Theme`), declarative skin package discovery & hot-swap (`SkinManager`), GPU-textured living Mandelbrot sky (`FractalBackdrop`) & waving cloth flag (`WavingFlag`), Hyprland desktop-anchored shell collapse/expand (`DesktopWindowController`), live Omarchy language + CLDR plurals (`Translator`), `0600` Ed25519 machine identity (`DeviceIdentity`), MPRIS2 D-Bus with Privacy Shield redaction (`MprisService`), ScreenSaver idle inhibit (`IdleInhibitor`), single-instance IPC (`SingleInstance`), `0600` atomic file IO & constant-time compare (`fs_util`), `AppIdentity` (with zero-breakage legacy `aimvc` migration). |
| **Layer 2: Agent OS** | `src/agent/` (`omarchy_agent_os`) | **Yes** | Omarchy host discovery + live `~/.config/omarchy/defaults/agent` watcher (`OmarchyHostProbe` / `OmarchyAgentWatcher`), `0600` scoped permission grants (`ConsentStore`), multi-harness zero-key transports (`AcpClient` for `agy`/`opencode` with live model switching + `HeadlessCliClient` for `claude`/`codex`/`pi`), and opt-in loopback MCP bridge (`McpLoopbackServer`). |
| **Layer 3: Design System** | `src/OmarchyUI/` (`import OmarchyUI`) + `Omarchy.UI 1.0` | **Yes** | Pure `QtQuick.Controls.Basic` + `QtQuick.Effects.MultiEffect` primitives (`Tokens`, `GlassPanel`, `EdgeScrim`, `Icon`, `AnimatedEq`, `ActionButton`, `IconButton`, `PillBadge`, `SearchField`, `ToggleRow`, `VolumeControl`, `ModalSheet`, `ToastOverlay`) + 47 original Teenage Engineering broadcast SVGs (`scripts/generate-te-icons-and-brands.py`). Zero KDE/KF6 or Material chrome. |
| **Layer 4: Domain, Daemon & Views** | `src/`, `src/daemon/`, `src/connectors/`, `src/cast/`, `src/upload/`, `src/views/` (`omarchy_rocks_core`) | App-specific | `ChannelModel` / `ChannelFilterModel`, `PlaylistItemsModel`, `PlaylistCodec` (bounded `zlib` inflate), `HlsLiveEdgeProxy` (RFC 8216 live-edge proxy with slot-rotation variant refresh), `OcmeDirectoryClient` / `OcmeGuidePoller`, `PrerollCatalog`, `Backend`, `ConnectorManager`, `CastManager` / `CastRelayServer` / `QrMatrix`, `CreatorUploadManager`, `BezzController` (27 `bezz_*` tools, Privacy Shield toggle, ActionGate & inline elicitations), `RocksDaemon` (`--daemon`, `acp.sock`, `mcp.sock`, `control.sock`), `RocksCLI` (`--daemon`, `acp`, `--mcp-bridge`), and Liquid Glass Cinema UI views. |

---

## 2. Security & Reliability Invariants

1. **Single-Owner Daemon & `0600` `AF_UNIX` Sockets (`RocksDaemon`):** `omarchy-rocks --daemon` enforces an exclusive `flock()` on `daemon.lock` inside a `0700` runtime directory, supports systemd socket activation (`LISTEN_FDNAMES=acp:mcp:control` via `systemd/omarchy-rocks.service.in` and `systemd/omarchy-rocks-{acp,mcp,control}.socket`), binds `0600` `AF_UNIX` sockets (`acp.sock`, `mcp.sock`, `control.sock`), verifies peers via `SO_PEERCRED` (`PeerProvenance`), denies sandboxed and browser-origin peers on `acp.sock` and `mcp.sock`, and keeps `127.0.0.1` loopback TCP **disabled by default** unless `OMARCHY_ROCKS_ENABLE_LOOPBACK_TCP=1`.
2. **Encrypted Persistence (`SQLCipher` Only):** Daemon threads, `mcp_tasks`, `runtime_grants`, `peer_admission_policies`, and signed oplogs persist in `SqliteStore` linked exclusively against `libsqlcipher.so.0` (verified in CI to never link plain `libsqlite3.so`).
3. **Pre-Commit `0600` Secrets & Hybrid PQC Identities:** Ed25519 + ML-DSA-65 private keys (`device.key`, cleansed with `OPENSSL_cleanse`), enrollment records (`enrollment.json`), bearer tokens (`agent-os-token`), consent grants (`agent-os-consent.json`), and `runtime.json` are written atomically via `omarchy::fs::writeAtomicFile(..., /*ownerOnly=*/true)`.
4. **Dual-Spec MCP (`2025-11-25` + `2026-07-28`), `rg_` Grants, `herdr` Panes & ActionGate:** All 27 `bezz_*` tools enforce signed `RuntimeGrant` attenuation (`rg_...`) and daemon-verified `herdr` pane provenance when scoped. Destructive actions require `ActionGate` Trusted UI approval (including defense-in-depth `extraTrustedUiBinaries << identity.appId`).
5. **Privacy Shield & MPRIS2 Redaction:** `BezzController` watches `PrivacyShieldLock` and `$OMARCHY_MESH_SOCK` (and exposes UI-driven `enablePrivacyShield()` / `disablePrivacyShield()` via `MeshClient`), immediately redacting D-Bus MPRIS2 track metadata to `Omarchy Rocks — Private Session`.
6. **Subprocess, HLS Proxy, Relay, & Share URI Safety:** `HlsLiveEdgeProxy` enforces constant-time 256-bit path tokens, loopback `Host:` / anti-`Origin:` checks, global-IP DNS rebinding guards, and automatic variant refresh on slot rotation; `PlaylistCodec` uses bounded streaming `zlib` inflation and accepts `omarchy-rocks://`, `omarchyrocks://`, `aimvc://`, and `omarchytv://` while rejecting `file://` / `javascript:`; `yt-dlp` / `ffprobe` / `ffmpeg` validate URLs, pass `--`, and enforce timeouts.
