# Security Policy

## Security Architecture

`aimvc-omarchy` is designed for local-first safety on Omarchy Linux with zero embedded secrets in the open-source binary:

- **Owner-Only Atomic Secrets (`0600`):** Machine Ed25519 keys (`device.key`, cleansed with `OPENSSL_cleanse` on destruct), Sentinel enrollment records (`enrollment.json`), loopback MCP bearer tokens (`agent-os-token`), consent grants (`agent-os-consent.json`), and runtime discovery files (`runtime.json`) are created via `omarchy::fs::writeAtomicFile(..., /*ownerOnly=*/true)` with `fsync` and `0600` permissions before rename. Single-instance IPC sockets bind inside per-user `$XDG_RUNTIME_DIR` guarded by a `QLockFile`.
- **Sentinel Proof-of-Possession:** Hosted partner HLS sessions sign per-request headers (`AIMVC_SESSION_V1`) with the machine's local Ed25519 private key rather than shipping static shared keys. Authenticated Sentinel, RIC Gateway, and Community Hub requests enforce `ManualRedirectPolicy` and HTTPS/loopback-only origins.
- **Loopback MCP Defense-in-Depth (`McpLoopbackServer`):** Binds strictly to `127.0.0.1:<ephemeral>`, caps concurrent connections, rejects non-loopback `Host:` headers (DNS rebinding protection), rejects browser `Origin:` headers (`403` CSRF protection) and `Transfer-Encoding` / duplicate `Content-Length` smuggling, compares bearer tokens in constant time via OpenSSL `CRYPTO_memcmp`, caps request bodies at 2 MiB, and stops automatically on revoke or local-only mode.
- **ACP & CLI Tool-Gating (`AcpClient` & `HeadlessCliClient`):** Denies shell, filesystem, and cross-server tools regardless of arguments; grants strictly `allow_once` on structured `aimvc` MCP tools under the `bezz_` prefix and canonical symlink-checked schema reads under `/mcp/aimvc/`.
- **Opt-In Cast Relay & LAN Discovery (`CastRelayServer` & `CastProtocols`):** Disabled by default, binds only when explicitly started by the operator, uses a per-session random token (kept in local UI and redacted from MCP responses), allowlists media file extensions, caps active connections/header timeouts, and validates SSDP/UPnP `LOCATION` and `<controlURL>` same-origin RFC1918 bounds.
- **Safe Subprocess & Import Handling:** All `yt-dlp` invocations validate strict YouTube/public-HTTPS URLs (blocking RFC1918/loopback SSRF), pass `--`, and enforce timeouts; `ffprobe`/`ffmpeg` upload probes enforce `-protocol_whitelist file`; local media URLs require explicit opt-in, media extensions, and canonical containment inside the configured media folder. Imported `aimvc://` share links use bounded streaming zlib inflation, reject `file://` / `javascript:` schemes, and preview stream hosts before saving.

## Reporting a Vulnerability

Please report security issues privately to the maintainers at **security@nexartis.com** (or via GitHub Private Vulnerability Reporting once the repository is live) rather than opening a public issue. Include reproduction steps and affected commit/version (`aimvc --version`).
