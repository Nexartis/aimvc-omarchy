# OmarchyTV (Native Omarchy Desktop)

Native C++ and Qt 6 Quick live TV & channel player for Omarchy Linux — built with the Omarchy native app stack (`omarchy-make-app`), live theme/language tracking, Hyprland corner rounding, and hardware-accelerated FFmpeg/VA-API HLS playback.

## Features

- **Built-in live channel:** Includes **The AI Music Video Channel** (`musicvideochannel.ai`) using the stateless OmarchyTV partner door (`POST /api/omarchy/v1/session` with `platform: "omarchy-linux"`), with automatic one-shot session re-bootstrap on expiry.
- **Open demo streams & custom M3U playlists:** Includes CC-BY Blender demo channels out of the box and supports adding any HTTP(S) or local `.m3u` / `.m3u8` channel list (`A`).
- **Omarchy native look & feel:** Follows `~/.config/omarchy/current/theme/colors.toml`, active Omarchy language (with RTL mirroring), and Hyprland corner radius live.
- **Omarchy bar integration:** Paired with `omarchytv-plugin` (`com.omarchytv.link`), whose **Watch on PC** button launches `omarchytv` directly.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `↑` / `↓` | Move in channel guide or switch channel |
| `Enter` | Watch selected channel |
| `Space` | Play or pause |
| `PageUp` / `PageDown` | Previous / next channel |
| `G` | Toggle channel guide sidebar |
| `F` | Toggle fullscreen |
| `M` | Mute or unmute |
| `R` | Reload current stream |
| `A` | Add custom M3U playlist (URL or local file) |
| `S` | Channel settings (toggle Music Video Channel, session origin override) |
| `?` | Show or hide keyboard shortcuts |
| `Esc` | Exit fullscreen or close popup |
| `Q` | Quit |

## Build, Test & Install

```bash
./bin/test -V
cmake --install build --prefix ~/.local
```

Optional environment variable override for testing against a local broadcaster dev server:

```bash
OMARCHYTV_MVC_ORIGIN=http://127.0.0.1:8787 omarchytv
```
