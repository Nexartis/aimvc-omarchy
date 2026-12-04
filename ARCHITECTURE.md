# OmarchyTV Desktop — Architecture & Reusable Omarchy App Baseline

`omarchytv-desktop` is structured as a **reference C++17 / Qt 6 Quick desktop application** for Omarchy Linux. Its reusable layers (`omarchy_platform`, `omarchy_agent_os`, and `OmarchyUI`) have **zero TV-specific dependencies** and can be copied directly into any new native Omarchy desktop app.

---

## 1. Layered Target Architecture (`CMakeLists.txt`)

```mermaid
flowchart TD
    App["omarchytv executable (src/main.cpp + views/)"] --> Core["omarchytv_core (Channels, Connectors, BezzController)"]
    App --> UI["OmarchyUI QML Design Kit (src/OmarchyUI/)"]
    Core --> Agent["omarchy_agent_os (ACP, Async Loopback MCP, Consent, Host Probe)"]
    Core --> Platform["omarchy_platform (Theme, Translator, MPRIS2, IdleInhibit, SingleInstance, fs_util)"]
    Agent --> Platform
```

| Layer | Directory / Target | App-Agnostic? | Responsibility |
| --- | --- | --- | --- |
| **Layer 1: Platform** | `src/platform/` (`omarchy_platform`) | **Yes** | Live `colors.toml` + Hyprland `decoration:rounding` tonal ladder (`Theme`), live Omarchy language + CLDR plurals (`Translator`), MPRIS2 D-Bus (`MprisService`), ScreenSaver idle inhibit (`IdleInhibitor`), single-instance IPC (`SingleInstance`), `0600` atomic file IO & constant-time compare (`fs_util`), `AppIdentity`. |
| **Layer 2: Agent OS** | `src/agent/` (`omarchy_agent_os`) | **Yes** | Omarchy host discovery + live `~/.config/omarchy/defaults/agent` watcher (`OmarchyHostProbe` / `OmarchyAgentWatcher`), `0600` scoped permission grants (`ConsentStore`), multi-harness zero-key transports (`AcpClient` for `agy`/`opencode` with live model switching + `HeadlessCliClient` for `claude`/`codex`/`pi`), and async loopback HTTP MCP server with anti-DNS-rebinding + single-binary `--mcp-bridge` (`McpLoopbackServer`). |
| **Layer 3: Design System** | `src/OmarchyUI/` (`import OmarchyUI`) | **Yes** | Pure `QtQuick.Controls.Basic` + `QtQuick.Effects.MultiEffect` primitives (`Tokens`, `GlassPanel`, `EdgeScrim`, `Icon`, `ActionButton`, `IconButton`, `PillBadge`, `SearchField`, `ToggleRow`, `ModalSheet`, `ToastOverlay`) + 32 MIT Lucide-style SVGs. Zero KDE/KF6 or Material chrome. |
| **Layer 4: Domain & Views** | `src/`, `src/connectors/`, `src/views/` (`omarchytv_core`) | App-specific | `ChannelModel` / `ChannelFilterModel` (MVVM), `Backend` (partner door + smart channels + watch history), `ConnectorManager` (YouTube `yt-dlp`, Internet Archive, Local Media), `BezzController` (local curator + MCP tools), and Cinema UI views. |

---

## 2. Security & Reliability Invariants

1. **Pre-Commit `0600` Secrets:** Bearer tokens (`agent-os-token`), consent grants (`agent-os-consent.json`), device IDs (`device.json`), and `runtime.json` are written atomically via `omarchy::fs::writeAtomicFile(..., /*ownerOnly=*/true)`.
2. **Loopback MCP Defense-in-Depth (`McpLoopbackServer`):**
   - Binds strictly to `127.0.0.1:<ephemeral>`.
   - Validates `Host:` is loopback (blocks DNS rebinding), rejects browser `Origin:` headers (`403`), compares Bearer tokens in constant time (`constantTimeEquals`), enforces a 2 MiB body cap and 5s idle socket timeout, and dispatches tools asynchronously with `QPointer<QTcpSocket>` (zero nested `QEventLoop`s).
3. **Structured ACP Permission Gate (`AcpClient::isPermittedToolCall`):**
   - Explicitly denies shell/filesystem tools (`run_command`, `bash`, `shell`, `exec`, `write_file`, `edit_file`, `delete_file`) regardless of arguments.
   - Permits only tools matching `AppIdentity::toolPrefix`, `mcp__<mcpServerName>__*`, `call_mcp_tool` targeting `mcpServerName`, or traversal-free schema reads under `/mcp/<mcpServerName>/`.
4. **Subprocess & Stream Safety (`ConnectorManager` & `Backend`):**
   - Every `yt-dlp` invocation validates `http(s)://` schemes, passes `--` to prevent option injection, and attaches a 15s kill timer.
   - Partner-door session URLs reject non-HTTPS (except loopback dev) and disallow automatic redirects.

---

## 3. Reusing This Baseline for a New Omarchy Desktop App

To bootstrap a brand-new native Omarchy Qt 6 app using this showcase as a starter:

1. Copy `src/platform/`, `src/agent/{omarchy_host_probe,consent_store,acp_client,mcp_loopback}.*`, `src/OmarchyUI/`, and `assets/icons/`.
2. Define your `AppIdentity` in `main.cpp` (`appId`, `displayName`, `configFolder`, `mcpServerName`, `toolPrefix`, `ipcServerName`).
3. Register your domain MCP tools on `McpLoopbackServer::setAsyncToolHandler(...)` and keep `main.cpp`'s `--mcp-bridge` early check so `agy mcp add <your-app> <your-app> --mcp-bridge` works with zero external runtimes.
4. Build your views with `QQuickStyle::setStyle("Basic")` + `import OmarchyUI`, bind colors strictly to `theme.*`, and run `bin/test`, `qmllint`, and `omarchy agent look app` across dark, light, Danish, and RTL Arabic themes.
