# Security Policy

## Security Architecture

`aimvc-omarchy` is designed for local-first safety on Omarchy Linux with zero embedded secrets in the open-source binary:

- **Owner-Only Atomic Secrets (`0600`):** Machine Ed25519 keys (`device.key`), Sentinel enrollment records (`enrollment.json`), loopback MCP bearer tokens (`agent-os-token`), consent grants (`agent-os-consent.json`), and runtime discovery files (`runtime.json`) are created via `omarchy::fs::writeAtomicFile(..., /*ownerOnly=*/true)` with `0600` permissions before rename.
- **Sentinel Proof-of-Possession:** Hosted partner HLS sessions sign per-request headers (`AIMVC_SESSION_V1`) with the machine's local Ed25519 private key rather than shipping static shared keys.
- **Loopback MCP Defense-in-Depth (`McpLoopbackServer`):** Binds strictly to `127.0.0.1:<ephemeral>`, rejects non-loopback `Host:` headers (DNS rebinding protection), rejects browser `Origin:` headers (`403` CSRF protection), compares bearer tokens in constant time, and caps request bodies at 2 MiB.
- **ACP Tool-Gating (`AcpClient::isPermittedToolCall`):** Denies shell, filesystem, and cross-server tools regardless of arguments; permits only structured `aimvc` MCP tools under the `bezz_` prefix.
- **Opt-In Cast Relay (`CastRelayServer`):** Disabled by default, binds only when explicitly started by the operator, uses an ephemeral session token, and exposes strictly read-only playback endpoints for the active media stream.
- **Safe Subprocess & Import Handling:** All `yt-dlp` invocations validate `http(s)://` URLs, pass `--`, and enforce timeouts. Imported `aimvc://` share links enforce decompression caps, reject `file://` / `javascript:` schemes, and preview stream hosts before saving.

## Reporting a Vulnerability

Please report security issues privately to the maintainers at **security@nexartis.com** (or via GitHub Private Vulnerability Reporting once the repository is live) rather than opening a public issue. Include reproduction steps and affected commit/version (`aimvc --version`).
