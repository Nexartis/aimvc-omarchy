# Changelog

All notable changes to **Omarchy Rocks (`omarchy-rocks`)** are documented in this file.

## [2.4.0] - 2026-12-14

### Added & Changed
- **Consolidated Local Video Vault & OCME Upload Tracker (`LocalVaultManager`, `scripts/omarchy-vault-sync.py`, PR #20 / PR #22):**
  - Added SHA-256 deduplicated local vault indexing (`omarchy.local-video-vault/v1`) and `<render>.omarchy-media.json` (`omarchy.media-sidecar/v1`) ingestion with fail-closed `asset.sha256` verification, automatic Local Studio Smart Channels (`smart-local-omarchy-vault`), and automatic `CreatorUploadManager` OCME DID synchronization (`not_uploaded` → `uploaded`).
  - Added owner-only **SQLCipher** (`0600`) encrypted vault catalog persistence (`LocalVaultManager::encryptedCatalogDbPath`) with DB-first `mcp.sock` (`bezz_vault_list` `offset` pagination) hydration in `omarchy-vault-sync` (`--write-legacy-manifest` opt-in), repeat-rescan status/DID preservation in `LocalVaultManager::reloadRegistry()`, and opaque `content_ref` handles for agents without leaking raw filesystem paths.
- **E2EE Share Vault, RAM-Only `VaultStreamProxy` & Signed `ContentVault v2` Sync (`VaultStreamProxy`, `LinkedPlaylistManager`, PR #20 / PR #22):**
  - Added multi-select Share Vault bundling (`X-Wing` KEM DEK wrap + per-chunk `AES-256-GCM` + SHA-256 Merkle proofs) and remote **ContentVault v2** (`BlobObjectV2` / `ContentVaultDO`, `Authorization: VaultGrant`) send/pull workflows gated by `PrivacyShieldLock` and `ActionGate` (`ExceptionGate`).
  - Added loopback-only, RAM-only **`VaultStreamProxy`** (`/vault/<token>/slot/<slotId>`, per-chunk `VaultBundleCrypto::verifyChunkMerkleProof` + AES-256-GCM verification before plaintext emit, bounded 8-chunk LRU cache with `OPENSSL_cleanse` on eviction/shutdown/Privacy Shield, resolved-IP anti-DNS-rebinding SSRF check via `isAllowedResolvedUpstreamUrl`, and 15s inactivity stall timeout returning `504`), fail-closed LAN `CastManager` refusal, and non-cached `MprisService` `private_session` redaction.
  - Added **`LinkedPlaylistManager`** for signed one-way linked playlists (`omarchy.signed-linked-playlist/v1`), monotonic epoch/revision validation, X-Wing epoch DEK re-wrapping with 0s collaborator revocation, `streamItemViaVaultProxy()` zero-disk RAM playback (`playlist.link.stream_item` ACP intent + `bezz_play_playlist_track` RAM fallback for `smart-linked-*` channels), timestamped studio review markers (`omarchy.screening-marker/v1`), and Bezz A2A Thread Mesh `mesh.receive_envelope` sync (`scripts/verify_e2e_a2a_oneway_vault_sync.mjs`, 7-Act E2E).
- **Uniform 5-DB SQLCipher Auto-Keying, `LISTEN_FDS` Socket Survival, 38-Tool MCP & CH 10 `eacctv.com` (PR #20 / PR #22):**
  - Expanded `BezzController` from **27** to **38 `bezz_*` MCP tools** (including `bezz_sync_local_studio_playlists`, `bezz_search_library`, `bezz_vault_{send,pull,list,transfers}` with `offset` pagination, `bezz_playlist_link_{status,create,accept,sync,revoke}`, and `bezz_screening_mark`) and wired caller-bound per-session **`TaintLatch`** into `RocksDaemon`.
  - Auto-provisioned SQLCipher keys (`LoadCredentialEncrypted=` / env vars / `0600` sibling `.key`) + in-place legacy migration across all 5 stores (`mesh.db`, `daemon.db`, `trust.db`, `vault-catalog.db`, `linked-playlists.db`), fixed systemd `LISTEN_FDS` socket survival (`m_adoptedAcpFd` + `adoptedListenFd_` `QSocketNotifier`), pinned **`OmarchyKit v0.3.2`** (`vault_wire_v1`, `media_companion_v1`, Merkle odd-tail parity), and added CH 10 Cybernetic Lab (`eacctv.com` / `Alt+0`) coverage.

## [2.3.1] - 2026-12-14

### Fixed
- **CH 01 Partner Door `403 invalid_client` User-Agent Regression:** Restored the `OmarchyTV/` User-Agent prefix (`OmarchyTV/2.3.1 (OmarchyRocks/2.3.1; Linux)`) on `Backend` partner-door session (`/api/omarchy/v1/session`), enrollment, and schedule requests so `musicvideochannel.ai` `isValidNativeClientUa` accepts native Omarchy Rocks clients cleanly.
- **Session User-Agent Regression Coverage:** Added an automated local `QTcpServer` test in `tests/aimvc_tests.cpp` verifying that CH 01 `/api/omarchy/v1/session` requests emit a `User-Agent` starting with `OmarchyTV/` or `AIMVC`.

## [2.3.0] - 2026-12-14

### Added
- **Zero-Overlap Full App Split-Pane Layout:** Replaced floating video-covering chrome in Full App Mode with a dedicated 48px `TopChromeBar`, a non-overlapping 66px (78px when VoD-seekable) `BottomControlDock`, and a docked `rightPanelSlot` (side-by-side on desktop/tablet viewports, bottom-stacked on narrow portrait viewports) so video frames and `ToastOverlay` banners never overlap UI chrome.
- **Smooth Minimal Player `X` Slide Toggle:** Pressing `X` (or clicking the Minimal Player header button) smoothly collapses `TopChromeBar`, `BottomControlDock`, and `rightPanelSlot` to `0px` over `Tokens.chromeTransitionMs` (`OutCubic`), reveals `MinimalStageOverlay` with 2400ms idle cursor blanking (`Qt::BlankCursor`) and `>= 2.0px` pointer wake, and restores remembered drawer/stats state when expanding back to Full App Mode.
- **Top-Right 10-Channel OCME Quick Switcher (`TopRightChannelMenu`):** Open via click or 950ms hover-dwell (with circular `dwellCanvas` progress and active-channel-tinted bottom dwell filament), docking inside `rightPanelSlot` in Full App Mode (`0.0px` video overlap) or popping below the top-right trigger with a 12px hover-bridge and keyboard navigation in Minimal/Fullscreen Mode.
- **CH 08–10 Shortcuts & Per-Channel Accent Tinting:** Added `8`, `9`, and `Alt+0` keyboard shortcuts for OCME channels 08–10 (shown in the shortcut overlay as `1–9 / Alt+0`) and propagated OCME channel `accentColor` across the top chrome pill, bottom transport dock, minimal stage whisper pill, drawer channel rows, and quick switcher.
- **Mathematical Zero-Overlap QtTest Coverage:** Added `fullAppZeroOverlapMinimalModeAndTopRightChannelSwitcher` exercising `mapRectToScene` non-overlap invariants across 6 window geometries, launch/cinema modes, docked panel states, zoomed `ToastOverlay`, 950ms hover-dwell retention, idle cursor blanking, and `X`/`F`/`P` state transitions.

### Fixed
- **Strict HTTPS External Ecosystem URL Validation:** Enforced `QUrl::StrictMode` HTTPS-only sanitization via `Backend::sanitizeExternalEcosystemUrl` / `openExternalEcosystemUrl` and `OcmeDirectoryClient::normalizeHttpsUrl` across all top-chrome, drawer, and upload external origin/creator links.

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
