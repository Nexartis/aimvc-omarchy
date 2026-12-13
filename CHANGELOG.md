# Changelog

All notable changes to **Omarchy Rocks (`omarchy-rocks`)** are documented in this file.

## [2.2.0] - 2026-12-13

### Fixed
- **Loopback HTTP Session Isolation & RuntimeGrant Decoupling:** Fixed `RocksDaemon::deriveCallerId` to return `"http-bearer"` for un-granted sessionless loopback HTTP peers (enabling per-session `"session:<sid>"` isolation in `OmarchyKit::AgentMesh::McpServer` and blocking stateless `tasks/list`), preserved session caller binding on subsequent `2025-11-25` `tools/call` requests carrying `omarchy.dev/runtimeGrant` (preventing `mcp_session_caller_mismatch`), and tightened AF_UNIX `sessionId` fallback and cross-caller session probing guards.
- **ActionGate Merge Redemption, Bridge Notification Framing & HTTP Lifecycle:** Forwarded `_meta["io.omarchy/exceptionGateChallengeId"]` and canonical JCS `proposalDigest` into `ActionGate::checkMcpToolCallSpoofGuard` for `bezz_merge_playlists` (`removeSource=true`), defaulted `executeDeferredGateTool` `removeSource` to `false`, fixed `--mcp-bridge` intermediate `notifications/*` line framing desync, enforced fail-closed `--mcp-bridge` exit when `REQUIRE_RUNTIME_GRANT=1` and `mcp.sock` is absent, returned HTTP `503 Service Unavailable` with `Retry-After: 1` when overloaded, and implemented `DELETE /mcp` session termination.
- **Packaging, `--from-source` Installer & Portable Tarball Relocation:** Required `OmarchyKit 0.2` in CMake (`omarchy-kit>=0.2.1` in `PKGBUILD`, `v0.2.1` pinned in `scripts/install.sh` and `.github/workflows/{test,release}.yml`), relocated portable tarball `lib{,64}/systemd/user/omarchy-rocks*` units into `${PREFIX}/share/systemd/user/` with rewritten `ExecStart=${PREFIX}/bin/omarchy-rocks`, and recorded extracted tarball files in `install_manifest.txt` for clean `uninstall.sh` removal.

## [2.1.0] - 2026-12-13

### Added
- **Omarchy Rocks Branding & Zero-Breakage Migration:** Canonical `omarchy-rocks` binary, XDG directories, desktop entry (`share/omarchy-rocks.desktop`), AppStream metadata (`share/omarchy-rocks.metainfo.xml`), and icon (`share/omarchy-rocks.svg`), with `aimvc` and `aimvc-omarchy` compatibility symlinks, automatic non-destructive per-file XDG migration, and full `omarchy-rocks://`, `omarchyrocks://`, `aimvc://`, and `omarchytv://` URI scheme support.
- **OmarchyKit Integration (6 Targets, C++20):** Wired `OmarchyKit::Core`, `OmarchyKit::Dbus`, `OmarchyKit::Crypto`, `OmarchyKit::AgentMesh`, `OmarchyKit::PlatformGui`, and `OmarchyKit::UI` alongside SQLCipher (`libsqlcipher.so.0`) encrypted persistence and `zlib` bounded streaming inflation.
- **Single-Owner Headless Daemon & Systemd Socket Activation:** Added `omarchy-rocks --daemon`, `omarchy-rocks acp`, and `omarchy-rocks --mcp-bridge`, plus `systemd/omarchy-rocks.service.in` and `systemd/omarchy-rocks-{acp,mcp,control}.socket` (`0700` dir, `0600` `AF_UNIX` sockets, `UMask=0077`, `FileDescriptorName=acp|mcp|control`).
- **Bidirectional ACP v2 (`acp.v2`) & Dual-Spec MCP (`2025-11-25` + `2026-07-28`):** Expanded Bezz to **27 `bezz_*` tools** with signed `rg_` attenuated RuntimeGrants, daemon-verified `herdr` pane scoping, `ActionGate` Trusted UI approvals, inline elicitations, static `agents.d/bezz.json`, and RFC 8785 Ed25519 + ML-DSA-65 signed A2A agent cards.
- **Agents & Trust UI + Privacy Shield Toggle:** Added Agents & Trust inspector inside `BezzConsentSheet.qml` with Liquid Glass Privacy Shield enable/disable toggle wired to `$OMARCHY_MESH_SOCK` (`MeshClient`), live MPRIS2 `Private Session` redaction, and 1-click RuntimeGrant mint/revoke (with full `en.json` + `da.json` i18n parity).
- **Playlists API Phase 1 Readiness:** Updated `services/playlists-api` to accept `omarchy-rocks://` and `omarchyrocks://` share URIs alongside `aimvc://`/`omarchytv://`, and `X-Omarchy-Rocks-Device-Id` / `X-Omarchy-Rocks-Creator-Did` headers with `X-AIMVC-*` fallback.

### Fixed
- **HLS Live-Edge Slot-Rotation Variant Refresh (PR #10):** Reconciled upstream `HlsLiveEdgeProxy` variant tracking so rotating a master-playlist slot automatically refreshes active variant endpoints on subsequent reloads without stalling playback.
- **Confinement & Trust Hardening:** Disabled loopback TCP MCP by default (`OMARCHY_ROCKS_ENABLE_LOOPBACK_TCP=1` opt-in), enforced `SO_PEERCRED` provenance on `acp.sock`/`mcp.sock`/`control.sock`, added defense-in-depth `extraTrustedUiBinaries << identity.appId`, and verified zero `libsqlite3.so` linkage.
- **CI & Packaging Hygiene:** Updated `.github/workflows/{test,release}.yml`, `packaging/PKGBUILD`, and `scripts/install.sh` for `omarchy-rocks`, `OmarchyKit`, `sqlcipher`/`zlib`, systemd user units, and `v2.1.0` artifacts.

## [2.0.0] - 2026-12-12

### Added
- Unified multi-channel OCME network discovery (`prod.ocmeregistry.com`) and live EPG schedule grid.
- Liquid Glass edge-to-edge cinema canvas with 5-tier flowing right dock, unified explorer, and living launch stage.
- Direct Show Wheel channel deck switching and real-time Show Wheel telemetry.
- Loopback RFC 8216 live-edge HLS proxy eliminating live buffering stalls and accelerating channel zap latency.

## [0.5.1] - 2026-12-05

### Added
- 26 Bezz MCP tools with full crate management, hardened Wayland/Qt 6.12 hover and Zen Mode controls, split-sheet and upload thread-safety fixes, and SSRF/socket security hardening.

## [0.5.0] - 2026-12-05

### Added
- Community Playlist Hub (Discover, ratings, comments), bulletproof Wayland hover controls, Hyprland tiled/floating restoration, and Bezz crate management.

## [0.4.0] - 2026-12-04

### Added
- Declarative skin engine (`AIMVC Lunar` and `Solunaria`), Teenage Engineering 47-icon broadcast vector system, Bezz local pre-roll bumpers, Hyprland desktop-anchored Minimize UI, Sentinel Ed25519 enrollment, multi-protocol LAN casting, and full MPRIS2/PipeWire integration.
