#!/usr/bin/env python3
"""
Generate the bundled starter set of seamlessly looping Bezz broadcast bumper MP4s
into assets/preroll/ using PyCairo + ffmpeg (H.264 yuv420p faststart, 960x540 @ 30fps).

All loops are mathematically periodic over `phase in [0, 1)` so frame 0 == frame N
for butter-smooth infinite looping inside AIMVC whenever connecting, resolving, or
buffering a stream. Operators can drop additional custom MP4/WebM Bezz clips into
~/.local/share/aimvc/preroll/ at any time!
"""

from __future__ import annotations

import argparse
import json
import math
import shutil
import subprocess
from pathlib import Path
import cairo

W, H = 960, 540
FPS = 30
SECONDS = 4
FRAMES = FPS * SECONDS
TAU = math.pi * 2.0

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "assets" / "preroll"

THEMES = {
    "aimvc-lunar": {
        "bg_dark": (0.043, 0.051, 0.082),
        "bg_deep": (0.024, 0.028, 0.047),
        "accent": (0.506, 0.549, 0.973),         # Lunar Indigo #818cf8
        "accent_bright": (0.690, 0.725, 1.0),
        "cyan": (0.220, 0.741, 0.973),           # Electric Cyan #38bdf8
        "magenta": (0.753, 0.518, 0.988),        # Orbit Violet #c084fc
        "white": (0.957, 0.965, 0.984),
        "muted": (0.560, 0.610, 0.720),
        "out_dir": ROOT / "assets" / "skins" / "aimvc-lunar" / "preroll",
        "sync_default_preroll": True,
        "labels": {
            "clock": ("bezz-clock-check", "Bezz Checking His Watch", "Bezz is checking the broadcast clock...", "BEZZ · CHECKING THE CLOCK"),
            "walk": ("bezz-walk-loop", "Bezz Walking the Lunar Beat", "Bezz is digging through the crates...", "BEZZ · DIGGING THE CRATES"),
            "decks": ("bezz-booth-decks", "Bezz Cueing the Booth Decks", "Bezz is cueing up the next track...", "BEZZ · CUEING THE DECKS"),
        },
    },
    "solunaria": {
        "bg_dark": (0.047, 0.055, 0.075),        # Basalt Obsidian
        "bg_deep": (0.027, 0.032, 0.045),
        "accent": (0.831, 0.659, 0.294),         # Hammered Old Gold #d4a84b
        "accent_bright": (0.969, 0.875, 0.616),  # Burnished Gold #f7df9d
        "cyan": (0.184, 0.659, 0.612),           # Eridu Teal #2fa89c
        "magenta": (0.784, 0.294, 0.541),        # Anbar Magenta #c84b8a
        "white": (0.949, 0.918, 0.851),          # Limestone Parchment #f2ead9
        "muted": (0.620, 0.588, 0.518),
        "out_dir": ROOT / "assets" / "skins" / "solunaria" / "preroll",
        "sync_default_preroll": False,
        "labels": {
            "clock": ("solunaria-astrolabe-clock", "Bezz Reading the Astrolabe", "Bezz is aligning the celestial astrolabe...", "BEZZ · ASTROLABE CLOCK"),
            "walk": ("solunaria-ziggurat-walk", "Bezz Walking the Ziggurat", "Bezz is carrying golden tablets along the terrace...", "BEZZ · ZIGGURAT TERRACE"),
            "decks": ("solunaria-lyre-console", "Bezz Cueing the Great Lyre", "Bezz is tuning the Great Lyre console...", "BEZZ · GREAT LYRE CONSOLE"),
        },
    },
}

# Active palette globals (switched per skin before rendering)
BG_DARK = THEMES["aimvc-lunar"]["bg_dark"]
BG_DEEP = THEMES["aimvc-lunar"]["bg_deep"]
ACCENT = THEMES["aimvc-lunar"]["accent"]
ACCENT_BRIGHT = THEMES["aimvc-lunar"]["accent_bright"]
CYAN = THEMES["aimvc-lunar"]["cyan"]
MAGENTA = THEMES["aimvc-lunar"]["magenta"]
WHITE = THEMES["aimvc-lunar"]["white"]
MUTED = THEMES["aimvc-lunar"]["muted"]
ACTIVE_HUD = {
    "clock": "BEZZ · CHECKING THE CLOCK",
    "walk": "BEZZ · DIGGING THE CRATES",
    "decks": "BEZZ · CUEING THE DECKS",
}


def rounded_rect(ctx: cairo.Context, x: float, y: float, w: float, h: float, r: float) -> None:
    r = min(r, w * 0.5, h * 0.5)
    ctx.new_sub_path()
    ctx.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    ctx.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    ctx.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    ctx.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    ctx.close_path()


def draw_backdrop(ctx: cairo.Context, phase: float, accent_shift: float = 0.0) -> None:
    # Deep obsidian gradient
    bg = cairo.LinearGradient(0, 0, 0, H)
    bg.add_color_stop_rgb(0.0, *BG_DEEP)
    bg.add_color_stop_rgb(0.65, *BG_DARK)
    bg.add_color_stop_rgb(1.0, 0.06, 0.04, 0.11)
    ctx.set_source(bg)
    ctx.rectangle(0, 0, W, H)
    ctx.fill()

    # Soft breathing nebula blooms
    gx1 = W * (0.28 + 0.04 * math.sin(phase * TAU + accent_shift))
    gy1 = H * (0.34 + 0.03 * math.cos(phase * TAU))
    rad1 = cairo.RadialGradient(gx1, gy1, 10, gx1, gy1, 340)
    rad1.add_color_stop_rgba(0.0, ACCENT[0], ACCENT[1], ACCENT[2], 0.24)
    rad1.add_color_stop_rgba(1.0, ACCENT[0], ACCENT[1], ACCENT[2], 0.0)
    ctx.set_source(rad1)
    ctx.rectangle(0, 0, W, H)
    ctx.fill()

    gx2 = W * (0.76 + 0.04 * math.cos(phase * TAU))
    gy2 = H * (0.28 + 0.03 * math.sin(phase * TAU + 1.0))
    rad2 = cairo.RadialGradient(gx2, gy2, 10, gx2, gy2, 300)
    rad2.add_color_stop_rgba(0.0, CYAN[0], CYAN[1], CYAN[2], 0.16)
    rad2.add_color_stop_rgba(1.0, CYAN[0], CYAN[1], CYAN[2], 0.0)
    ctx.set_source(rad2)
    ctx.rectangle(0, 0, W, H)
    ctx.fill()

    # Twinkling cosmic stars (deterministic positions)
    for i in range(42):
        sx = ((i * 197 + 43) % (W - 20)) + 10
        sy = ((i * 113 + 29) % int(H * 0.62)) + 12
        twinkle = 0.28 + 0.52 * (0.5 + 0.5 * math.sin(phase * TAU * (1 + (i % 2)) + i * 1.3))
        r = 1.1 + (i % 3) * 0.55
        ctx.set_source_rgba(0.92, 0.94, 1.0, twinkle)
        ctx.arc(sx, sy, r, 0, TAU)
        ctx.fill()


def draw_broadcast_frame_hud(ctx: cairo.Context, phase: float, tag: str) -> None:
    # Subtle broadcast corner ticks (clean, non-intrusive)
    ctx.set_source_rgba(1.0, 1.0, 1.0, 0.12)
    ctx.set_line_width(1.5)
    m, t = 24, 14
    for cx, cy, dx, dy in ((m, m, 1, 1), (W - m, m, -1, 1), (m, H - m, 1, -1), (W - m, H - m, -1, -1)):
        ctx.move_to(cx, cy + dy * t)
        ctx.line_to(cx, cy)
        ctx.line_to(cx + dx * t, cy)
        ctx.stroke()

    # Top-right subtle AIMVC standby pill
    ctx.select_font_face("Sans", cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    ctx.set_font_size(12)
    ext = ctx.text_extents(tag)
    pw = ext.width + 34
    px = W - 36 - pw
    py = 24
    rounded_rect(ctx, px, py, pw, 26, 13)
    ctx.set_source_rgba(0.06, 0.06, 0.10, 0.72)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.45)
    ctx.set_line_width(1.0)
    ctx.stroke()

    pulse = 0.45 + 0.55 * (0.5 + 0.5 * math.sin(phase * TAU * 2.0))
    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], pulse)
    ctx.arc(px + 13, py + 13, 3.6, 0, TAU)
    ctx.fill()

    ctx.set_source_rgba(0.92, 0.93, 0.98, 0.88)
    ctx.move_to(px + 23, py + 17)
    ctx.show_text(tag)


def draw_bezz_head(ctx: cairo.Context, x: float, y: float, scale: float, look_x: float, look_y: float,
                   blink: bool, phase: float, tilt: float = 0.0) -> None:
    ctx.save()
    ctx.translate(x, y)
    ctx.rotate(tilt)
    ctx.scale(scale, scale)

    # Headphone band
    ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.95)
    ctx.set_line_width(7.0)
    ctx.arc(0, -4, 43, math.pi * 1.06, math.pi * 1.94)
    ctx.stroke()

    # Ear cups with pulsing ring
    for side in (-1, 1):
        rounded_rect(ctx, side * 42 - 9, -18, 18, 34, 8)
        ctx.set_source_rgb(0.14, 0.13, 0.22)
        ctx.fill_preserve()
        ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.85)
        ctx.set_line_width(2.0)
        ctx.stroke()

    # Sleek rounded helmet/head shell
    rounded_rect(ctx, -38, -36, 76, 68, 28)
    head_grad = cairo.LinearGradient(0, -36, 0, 32)
    head_grad.add_color_stop_rgb(0.0, 0.94, 0.95, 0.99)
    head_grad.add_color_stop_rgb(1.0, 0.72, 0.75, 0.86)
    ctx.set_source(head_grad)
    ctx.fill()

    # Dark obsidian glossy visor
    rounded_rect(ctx, -29, -21, 58, 38, 16)
    ctx.set_source_rgb(0.05, 0.05, 0.10)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.65)
    ctx.set_line_width(1.6)
    ctx.stroke()

    # Expressive glowing LED visor eyes!
    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.98)
    for ex in (-12, 12):
        cx = ex + look_x * 6.0
        cy = -2 + look_y * 4.5
        if blink:
            ctx.set_line_width(3.0)
            ctx.set_line_cap(cairo.LINE_CAP_ROUND)
            ctx.move_to(cx - 5, cy)
            ctx.line_to(cx + 5, cy)
            ctx.stroke()
        else:
            rounded_rect(ctx, cx - 5, cy - 6.5, 10, 13, 5)
            ctx.fill()

    # Tiny visor equalizer smile
    for b in range(3):
        bh = 3.0 + 3.5 * abs(math.sin(phase * TAU * 3.0 + b * 1.1))
        bx = -6 + b * 6 + look_x * 4.0
        rounded_rect(ctx, bx - 1.5, 10 - bh * 0.5, 3.0, bh, 1.5)
        ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.9)
        ctx.fill()

    ctx.restore()


# ── Bumper 1: Bezz Checking His Watch & Studio Clock ────────────────────────
def render_clock_check(ctx: cairo.Context, phase: float) -> None:
    draw_backdrop(ctx, phase, 0.0)

    # Studio floor horizon
    floor_y = 438
    floor = cairo.LinearGradient(0, floor_y, 0, H)
    floor.add_color_stop_rgba(0.0, 0.12, 0.10, 0.22, 0.9)
    floor.add_color_stop_rgba(1.0, 0.04, 0.04, 0.08, 1.0)
    ctx.set_source(floor)
    ctx.rectangle(0, floor_y, W, H - floor_y)
    ctx.fill()
    ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.4)
    ctx.set_line_width(1.5)
    ctx.move_to(0, floor_y)
    ctx.line_to(W, floor_y)
    ctx.stroke()

    # Giant luminous studio wall clock on the right-back
    clk_x, clk_y, clk_r = 660, 232, 118
    glow = cairo.RadialGradient(clk_x, clk_y, clk_r * 0.6, clk_x, clk_y, clk_r * 1.55)
    glow.add_color_stop_rgba(0.0, ACCENT[0], ACCENT[1], ACCENT[2], 0.24)
    glow.add_color_stop_rgba(1.0, ACCENT[0], ACCENT[1], ACCENT[2], 0.0)
    ctx.set_source(glow)
    ctx.arc(clk_x, clk_y, clk_r * 1.55, 0, TAU)
    ctx.fill()

    ctx.arc(clk_x, clk_y, clk_r, 0, TAU)
    ctx.set_source_rgba(0.07, 0.06, 0.13, 0.88)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.55)
    ctx.set_line_width(3.0)
    ctx.stroke()

    # 12 hour ticks
    for h in range(12):
        ang = (h / 12.0) * TAU - math.pi / 2
        inner = clk_r - (16 if h % 3 == 0 else 10)
        outer = clk_r - 5
        ctx.set_source_rgba(1, 1, 1, 0.72 if h % 3 == 0 else 0.35)
        ctx.set_line_width(3.0 if h % 3 == 0 else 1.5)
        ctx.move_to(clk_x + math.cos(ang) * inner, clk_y + math.sin(ang) * inner)
        ctx.line_to(clk_x + math.cos(ang) * outer, clk_y + math.sin(ang) * outer)
        ctx.stroke()

    # Hour, minute, and smooth sweeping second hand (full 360° per 4s loop!)
    sec_ang = phase * TAU - math.pi / 2
    min_ang = (0.18 + phase * 0.08) * TAU - math.pi / 2
    hr_ang = 0.82 * TAU - math.pi / 2

    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_source_rgba(0.95, 0.95, 1.0, 0.9)
    ctx.set_line_width(5.0)
    ctx.move_to(clk_x, clk_y)
    ctx.line_to(clk_x + math.cos(hr_ang) * 58, clk_y + math.sin(hr_ang) * 58)
    ctx.stroke()

    ctx.set_line_width(3.5)
    ctx.move_to(clk_x, clk_y)
    ctx.line_to(clk_x + math.cos(min_ang) * 84, clk_y + math.sin(min_ang) * 84)
    ctx.stroke()

    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.98)
    ctx.set_line_width(2.2)
    ctx.move_to(clk_x - math.cos(sec_ang) * 18, clk_y - math.sin(sec_ang) * 18)
    ctx.line_to(clk_x + math.cos(sec_ang) * 96, clk_y + math.sin(sec_ang) * 96)
    ctx.stroke()

    ctx.arc(clk_x, clk_y, 5.5, 0, TAU)
    ctx.set_source_rgb(*CYAN)
    ctx.fill()

    # Bezz standing center-left, tapping foot & raising wrist to check watch!
    bx, by = 340, 326
    bob = math.sin(phase * TAU * 4.0) * 3.5
    # Check-watch curve: smoothly raises arm & looks down at wrist between phase 0.15..0.75
    watch_lift = 0.5 - 0.5 * math.cos(phase * TAU)
    foot_tap = max(0.0, math.sin(phase * TAU * 6.0)) * 12.0

    # Ground shadow
    ctx.save()
    ctx.translate(bx, floor_y + 8)
    ctx.scale(1.0, 0.24)
    ctx.arc(0, 0, 68, 0, TAU)
    ctx.set_source_rgba(0, 0, 0, 0.55)
    ctx.fill()
    ctx.restore()

    # Legs (right foot tapping impatiently!)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_width(18)
    ctx.set_source_rgb(0.20, 0.19, 0.30)
    # Left leg planted
    ctx.move_to(bx - 18, by + 35 + bob)
    ctx.line_to(bx - 22, floor_y - 4)
    ctx.stroke()
    # Right leg tapping toe
    ctx.move_to(bx + 18, by + 35 + bob)
    ctx.line_to(bx + 26, floor_y - 4)
    ctx.stroke()
    # Shoes
    rounded_rect(ctx, bx - 38, floor_y - 12, 34, 15, 7)
    ctx.set_source_rgb(*ACCENT)
    ctx.fill()
    ctx.save()
    ctx.translate(bx + 22, floor_y - 2)
    ctx.rotate(-foot_tap * 0.025)
    rounded_rect(ctx, -6, -10, 36, 15, 7)
    ctx.set_source_rgb(*ACCENT)
    ctx.fill()
    ctx.restore()

    # Torso jacket with AIMVC stripe
    rounded_rect(ctx, bx - 36, by - 46 + bob, 72, 92, 22)
    body_g = cairo.LinearGradient(bx - 36, by - 46, bx + 36, by + 46)
    body_g.add_color_stop_rgb(0.0, 0.24, 0.21, 0.38)
    body_g.add_color_stop_rgb(1.0, 0.13, 0.12, 0.24)
    ctx.set_source(body_g)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.45)
    ctx.set_line_width(1.8)
    ctx.stroke()

    # Chest mini EQ bars
    for i in range(3):
        eh = 8 + 14 * abs(math.sin(phase * TAU * 4.0 + i * 0.9))
        rounded_rect(ctx, bx - 12 + i * 10, by - 2 + bob - eh * 0.5, 5, eh, 2.5)
        ctx.set_source_rgb(*CYAN)
        ctx.fill()

    # Right arm on hip
    ctx.set_source_rgb(0.24, 0.22, 0.38)
    ctx.set_line_width(15)
    ctx.move_to(bx - 34, by - 26 + bob)
    ctx.line_to(bx - 56, by + 4 + bob)
    ctx.line_to(bx - 36, by + 28 + bob)
    ctx.stroke()

    # Left arm lifting wristwatch into view!
    wrist_x = bx + 44 + (1.0 - watch_lift) * 14
    wrist_y = by + 18 - watch_lift * 46 + bob
    ctx.set_source_rgb(0.28, 0.25, 0.44)
    ctx.set_line_width(15)
    ctx.move_to(bx + 34, by - 26 + bob)
    ctx.line_to(bx + 62, by + 4 - watch_lift * 12 + bob)
    ctx.line_to(wrist_x, wrist_y)
    ctx.stroke()

    # Glowing holographic wristwatch & mini watch face ping!
    ctx.arc(wrist_x, wrist_y, 11 + watch_lift * 5, 0, TAU)
    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.22 * watch_lift)
    ctx.fill()
    ctx.arc(wrist_x, wrist_y, 7.5, 0, TAU)
    ctx.set_source_rgb(0.06, 0.08, 0.14)
    ctx.fill_preserve()
    ctx.set_source_rgb(*CYAN)
    ctx.set_line_width(2.0)
    ctx.stroke()

    # Head glancing back and forth between wristwatch and big wall clock!
    look_x = 0.65
    look_y = 0.55 * watch_lift - 0.25 * (1.0 - watch_lift)
    blink = (0.48 < phase < 0.52) or (0.93 < phase < 0.96)
    draw_bezz_head(ctx, bx, by - 88 + bob, 1.05, look_x, look_y, blink, phase, tilt=0.09 * watch_lift)

    draw_broadcast_frame_hud(ctx, phase, ACTIVE_HUD["clock"])


# ── Bumper 2: Bezz Walking the Lunar Beat (Seamless Stride Loop) ────────────
def render_walk_loop(ctx: cairo.Context, phase: float) -> None:
    draw_backdrop(ctx, phase, 1.5)

    # Scrolling distant neon lunar hills (exact periodic wrap over W!)
    hill_y = 385
    ctx.new_path()
    ctx.move_to(0, H)
    for x in range(0, W + 16, 16):
        u = ((x / W) + phase) * TAU
        y = hill_y - 38 * math.sin(u) - 18 * math.cos(u * 2.0)
        ctx.line_to(x, y)
    ctx.line_to(W, H)
    ctx.close_path()
    ctx.set_source_rgba(0.11, 0.09, 0.20, 0.88)
    ctx.fill()

    # Passing neon EQ signal towers on the horizon (periodic wrap!)
    for i in range(4):
        tx = ((i * (W / 4.0) - phase * W) % W)
        th = 68 + (i % 2) * 28
        ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.30)
        ctx.set_line_width(3.0)
        ctx.move_to(tx, hill_y + 18)
        ctx.line_to(tx, hill_y + 18 - th)
        ctx.stroke()
        beacon = 0.4 + 0.6 * abs(math.sin(phase * TAU * 2.0 + i))
        ctx.arc(tx, hill_y + 18 - th, 4.5, 0, TAU)
        ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], beacon)
        ctx.fill()

    # Scrolling lunar surface foreground
    ground_y = 432
    g = cairo.LinearGradient(0, ground_y, 0, H)
    g.add_color_stop_rgb(0.0, 0.14, 0.12, 0.24)
    g.add_color_stop_rgb(1.0, 0.05, 0.04, 0.09)
    ctx.set_source(g)
    ctx.rectangle(0, ground_y, W, H - ground_y)
    ctx.fill()
    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.35)
    ctx.set_line_width(1.5)
    ctx.move_to(0, ground_y)
    ctx.line_to(W, ground_y)
    ctx.stroke()

    # Scrolling lunar craters & perspective floor dashes (2× speed for depth!)
    for i in range(8):
        cx = ((i * (W / 8.0) - phase * W * 2.0) % (W + 120)) - 60
        cy = ground_y + 26 + (i % 3) * 24
        cw = 28 + (i % 3) * 14
        ctx.save()
        ctx.translate(cx, cy)
        ctx.scale(1.0, 0.28)
        ctx.arc(0, 0, cw, 0, TAU)
        ctx.set_source_rgba(0.03, 0.03, 0.07, 0.65)
        ctx.fill_preserve()
        ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.25)
        ctx.set_line_width(2.0)
        ctx.stroke()
        ctx.restore()

    # Bezz walking smoothly in place (2 full walk cycles per 4s loop!)
    stride = phase * TAU * 2.0
    bx = W * 0.48
    by = 326
    bounce = -abs(math.sin(stride)) * 12.0

    # Dynamic shadow under Bezz
    ctx.save()
    ctx.translate(bx, ground_y + 10)
    ctx.scale(1.0 - abs(math.sin(stride)) * 0.14, 0.22)
    ctx.arc(0, 0, 72, 0, TAU)
    ctx.set_source_rgba(0, 0, 0, 0.52)
    ctx.fill()
    ctx.restore()

    # Back leg & front leg with knee bend
    def draw_leg(angle_offset: float, color: tuple[float, float, float]) -> None:
        hip_x, hip_y = bx, by + 34 + bounce
        swing = math.sin(stride + angle_offset) * 0.55
        knee_x = hip_x + math.sin(swing) * 44
        knee_y = hip_y + math.cos(swing) * 44
        foot_bend = max(0.0, -math.cos(stride + angle_offset)) * 0.55
        foot_x = knee_x + math.sin(swing - foot_bend) * 44
        foot_y = min(ground_y + 4, knee_y + math.cos(swing - foot_bend) * 44)
        ctx.set_line_cap(cairo.LINE_CAP_ROUND)
        ctx.set_line_join(cairo.LINE_JOIN_ROUND)
        ctx.set_line_width(17)
        ctx.set_source_rgb(*color)
        ctx.move_to(hip_x, hip_y)
        ctx.line_to(knee_x, knee_y)
        ctx.line_to(foot_x, foot_y)
        ctx.stroke()
        rounded_rect(ctx, foot_x - 10, foot_y - 7, 32, 14, 7)
        ctx.set_source_rgb(*ACCENT)
        ctx.fill()

    # Back arm swinging
    arm_back = math.sin(stride + math.pi) * 34
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_width(14)
    ctx.set_source_rgb(0.18, 0.17, 0.29)
    ctx.move_to(bx - 6, by - 24 + bounce)
    ctx.line_to(bx - 6 + arm_back, by + 26 + bounce)
    ctx.stroke()

    draw_leg(math.pi, (0.16, 0.15, 0.26))
    draw_leg(0.0, (0.24, 0.22, 0.36))

    # Torso leaned slightly forward in groove
    ctx.save()
    ctx.translate(bx, by + bounce)
    ctx.rotate(0.08)
    rounded_rect(ctx, -32, -46, 64, 88, 22)
    tg = cairo.LinearGradient(-32, -46, 32, 42)
    tg.add_color_stop_rgb(0.0, 0.26, 0.23, 0.42)
    tg.add_color_stop_rgb(1.0, 0.14, 0.13, 0.26)
    ctx.set_source(tg)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.5)
    ctx.set_line_width(1.8)
    ctx.stroke()
    ctx.restore()

    # Front arm carrying a glowing vinyl record crate!
    crate_x = bx + 30 + math.sin(stride) * 6
    crate_y = by + 12 + bounce * 0.7
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_width(14)
    ctx.set_source_rgb(0.30, 0.27, 0.48)
    ctx.move_to(bx + 10, by - 22 + bounce)
    ctx.line_to(crate_x - 4, crate_y + 6)
    ctx.stroke()

    rounded_rect(ctx, crate_x - 10, crate_y - 16, 54, 40, 8)
    ctx.set_source_rgba(0.10, 0.10, 0.18, 0.95)
    ctx.fill_preserve()
    ctx.set_source_rgb(*CYAN)
    ctx.set_line_width(2.0)
    ctx.stroke()
    # Peeking colorful vinyl sleeves inside the crate
    for j, col in enumerate((MAGENTA, ACCENT_BRIGHT, CYAN)):
        rounded_rect(ctx, crate_x - 2 + j * 13, crate_y - 24, 10, 14, 2)
        ctx.set_source_rgb(*col)
        ctx.fill()

    # Head bobbing to the beat, eyes looking forward
    blink = 0.72 < phase < 0.76
    draw_bezz_head(ctx, bx + 6, by - 84 + bounce, 1.02, 0.65, -0.05, blink, phase,
                   tilt=0.05 + 0.04 * math.sin(stride))

    # Floating musical notes trailing behind Bezz
    for n in range(4):
        np = (phase + n * 0.25) % 1.0
        nx = bx - 55 - np * 210
        ny = by - 95 - math.sin(np * TAU) * 26 - np * 45
        alpha = math.sin(np * math.pi) * 0.85
        ctx.set_source_rgba(CYAN[0] if n % 2 == 0 else MAGENTA[0],
                            CYAN[1] if n % 2 == 0 else MAGENTA[1],
                            CYAN[2] if n % 2 == 0 else MAGENTA[2], alpha)
        ctx.arc(nx, ny, 5.5, 0, TAU)
        ctx.fill()
        ctx.set_line_width(2.5)
        ctx.move_to(nx + 4.5, ny)
        ctx.line_to(nx + 4.5, ny - 18)
        ctx.line_to(nx + 13, ny - 15)
        ctx.stroke()

    draw_broadcast_frame_hud(ctx, phase, ACTIVE_HUD["walk"])


# ── Bumper 3: Bezz Spinning the Broadcast Booth Decks ───────────────────────
def render_booth_decks(ctx: cairo.Context, phase: float) -> None:
    draw_backdrop(ctx, phase, 3.0)

    # Live glowing background spectrum analyzer wall (16 bars)
    bar_count = 16
    bar_w = 24
    gap = 12
    total_w = bar_count * bar_w + (bar_count - 1) * gap
    start_x = (W - total_w) * 0.5
    base_y = 365
    for i in range(bar_count):
        v = 0.25 + 0.75 * abs(math.sin(phase * TAU * 2.0 + i * 0.55) * math.cos(phase * TAU + i * 0.3))
        bh = 28 + v * 155
        bx = start_x + i * (bar_w + gap)
        rounded_rect(ctx, bx, base_y - bh, bar_w, bh, 6)
        bg = cairo.LinearGradient(0, base_y - bh, 0, base_y)
        bg.add_color_stop_rgba(0.0, CYAN[0], CYAN[1], CYAN[2], 0.45)
        bg.add_color_stop_rgba(1.0, ACCENT[0], ACCENT[1], ACCENT[2], 0.14)
        ctx.set_source(bg)
        ctx.fill()

    # Bezz behind the DJ booth console, bobbing to the beat!
    bob = abs(math.sin(phase * TAU * 4.0)) * 9.0
    sway = math.sin(phase * TAU * 2.0) * 14.0
    bx = W * 0.5 + sway
    by = 282 + bob

    # Shoulders / hoodie behind console
    rounded_rect(ctx, bx - 64, by - 22, 128, 120, 36)
    ctx.set_source_rgb(0.20, 0.18, 0.34)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT_BRIGHT[0], ACCENT_BRIGHT[1], ACCENT_BRIGHT[2], 0.4)
    ctx.set_line_width(2.0)
    ctx.stroke()

    blink = 0.32 < phase < 0.36
    look_x = math.sin(phase * TAU) * 0.75
    draw_bezz_head(ctx, bx, by - 62, 1.15, look_x, 0.25, blink, phase, tilt=math.sin(phase * TAU * 2.0) * 0.08)

    # Sleek obsidian DJ Console desk
    desk_y = 342
    rounded_rect(ctx, 118, desk_y, W - 236, 152, 20)
    dg = cairo.LinearGradient(0, desk_y, 0, desk_y + 152)
    dg.add_color_stop_rgb(0.0, 0.13, 0.12, 0.22)
    dg.add_color_stop_rgb(1.0, 0.06, 0.06, 0.11)
    ctx.set_source(dg)
    ctx.fill_preserve()
    ctx.set_source_rgba(ACCENT[0], ACCENT[1], ACCENT[2], 0.55)
    ctx.set_line_width(2.0)
    ctx.stroke()

    # Dual spinning vinyl platters (left & right decks)
    for side, dx in ((-1, 275), (1, W - 275)):
        dy = desk_y + 76
        # Platter glow
        ctx.arc(dx, dy, 60, 0, TAU)
        ctx.set_source_rgba(0.04, 0.04, 0.07, 1.0)
        ctx.fill_preserve()
        ctx.set_source_rgba(CYAN[0] if side < 0 else MAGENTA[0],
                            CYAN[1] if side < 0 else MAGENTA[1],
                            CYAN[2] if side < 0 else MAGENTA[2], 0.75)
        ctx.set_line_width(2.5)
        ctx.stroke()
        # Vinyl grooves
        for r in (46, 36, 26):
            ctx.arc(dx, dy, r, 0, TAU)
            ctx.set_source_rgba(1, 1, 1, 0.09)
            ctx.set_line_width(1.2)
            ctx.stroke()
        # Rotating strobe marker (2 full spins per loop!)
        ang = phase * TAU * 2.0 * (1 if side < 0 else -1)
        ctx.set_line_cap(cairo.LINE_CAP_ROUND)
        ctx.set_source_rgb(*WHITE)
        ctx.set_line_width(3.0)
        ctx.move_to(dx + math.cos(ang) * 18, dy + math.sin(ang) * 18)
        ctx.line_to(dx + math.cos(ang) * 52, dy + math.sin(ang) * 52)
        ctx.stroke()
        # Center label
        ctx.arc(dx, dy, 16, 0, TAU)
        ctx.set_source_rgb(*(ACCENT if side < 0 else MAGENTA))
        ctx.fill()
        ctx.arc(dx, dy, 4, 0, TAU)
        ctx.set_source_rgb(*BG_DEEP)
        ctx.fill()

    # Center mixer oscilloscope screen
    mx, my, mw, mh = W * 0.5 - 102, desk_y + 24, 204, 104
    rounded_rect(ctx, mx, my, mw, mh, 10)
    ctx.set_source_rgb(0.04, 0.05, 0.09)
    ctx.fill_preserve()
    ctx.set_source_rgba(CYAN[0], CYAN[1], CYAN[2], 0.45)
    ctx.set_line_width(1.5)
    ctx.stroke()

    # Flowing dual sine oscilloscope waveform
    ctx.new_path()
    for px_i in range(0, int(mw) - 16, 4):
        u = px_i / (mw - 16)
        wv = math.sin(u * TAU * 2.0 - phase * TAU * 3.0) * math.sin(u * math.pi) * 26.0
        wy = my + mh * 0.5 + wv
        if px_i == 0:
            ctx.move_to(mx + 8 + px_i, wy)
        else:
            ctx.line_to(mx + 8 + px_i, wy)
    ctx.set_source_rgb(*CYAN)
    ctx.set_line_width(2.6)
    ctx.stroke()

    draw_broadcast_frame_hud(ctx, phase, ACTIVE_HUD["decks"])


BUMPERS = [
    {
        "id": "bezz-clock-check",
        "title": "Bezz Checking His Watch",
        "caption": "Bezz is checking the broadcast clock...",
        "file": "bezz-clock-check.mp4",
        "moods": ["loading", "buffering", "retry", "connecting"],
        "renderer": render_clock_check,
    },
    {
        "id": "bezz-walk-loop",
        "title": "Bezz Walking the Lunar Beat",
        "caption": "Bezz is digging through the crates...",
        "file": "bezz-walk-loop.mp4",
        "moods": ["connecting", "loading", "switching", "idle"],
        "renderer": render_walk_loop,
    },
    {
        "id": "bezz-booth-decks",
        "title": "Bezz Cueing the Booth Decks",
        "caption": "Bezz is cueing up the next track...",
        "file": "bezz-booth-decks.mp4",
        "moods": ["switching", "buffering", "connecting", "loading"],
        "renderer": render_booth_decks,
    },
]


def encode_bumper(out_path: Path, renderer) -> None:
    cmd = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-f", "rawvideo", "-pixel_format", "bgra",
        "-video_size", f"{W}x{H}", "-framerate", str(FPS),
        "-i", "pipe:0",
        "-c:v", "libx264", "-preset", "medium", "-crf", "22",
        "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        "-an",
        str(out_path),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    assert proc.stdin is not None
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    ctx = cairo.Context(surface)
    for f in range(FRAMES):
        phase = f / float(FRAMES)
        renderer(ctx, phase)
        surface.flush()
        proc.stdin.write(surface.get_data())
    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg exited with {rc} encoding {out_path}")


def render_skin_bumpers(skin_id: str) -> None:
    global BG_DARK, BG_DEEP, ACCENT, ACCENT_BRIGHT, CYAN, MAGENTA, WHITE, MUTED, ACTIVE_HUD
    cfg = THEMES[skin_id]
    BG_DARK = cfg["bg_dark"]
    BG_DEEP = cfg["bg_deep"]
    ACCENT = cfg["accent"]
    ACCENT_BRIGHT = cfg["accent_bright"]
    CYAN = cfg["cyan"]
    MAGENTA = cfg["magenta"]
    WHITE = cfg["white"]
    MUTED = cfg["muted"]
    labels = cfg["labels"]
    ACTIVE_HUD = {
        "clock": labels["clock"][3],
        "walk": labels["walk"][3],
        "decks": labels["decks"][3],
    }

    out_dir: Path = cfg["out_dir"]
    out_dir.mkdir(parents=True, exist_ok=True)
    specs = [
        ("clock", ["loading", "buffering", "retry", "connecting"], render_clock_check),
        ("walk", ["connecting", "loading", "switching", "idle"], render_walk_loop),
        ("decks", ["switching", "buffering", "connecting", "loading"], render_booth_decks),
    ]
    manifest_clips = []
    for key, moods, renderer in specs:
        clip_id, title, caption, _ = labels[key]
        filename = f"{clip_id}.mp4"
        out_path = out_dir / filename
        print(f"[{skin_id}] Rendering {filename} ({FRAMES} frames @ {FPS}fps)...", flush=True)
        encode_bumper(out_path, renderer)
        size_kb = out_path.stat().st_size / 1024.0
        print(f"  -> {out_path} ({size_kb:.1f} KB)", flush=True)
        manifest_clips.append({
            "id": clip_id,
            "title": title,
            "caption": caption,
            "file": filename,
            "moods": moods,
        })

    catalog = {
        "version": 1,
        "skin": skin_id,
        "description": f"AIMVC ({skin_id}) local Bezz broadcast bumpers & pre-roll loops.",
        "clips": manifest_clips,
    }
    catalog_path = out_dir / "preroll-catalog.json"
    catalog_path.write_text(json.dumps(catalog, indent=2) + "\n", encoding="utf-8")
    print(f"[{skin_id}] Wrote catalog: {catalog_path}")

    if cfg.get("sync_default_preroll"):
        OUT_DIR.mkdir(parents=True, exist_ok=True)
        for p in out_dir.iterdir():
            shutil.copy2(p, OUT_DIR / p.name)
        print(f"[{skin_id}] Synced default fallback bumpers into {OUT_DIR}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate AIMVC skin Bezz pre-roll bumpers.")
    parser.add_argument("--skin", choices=["all", *THEMES.keys()], default="all")
    args = parser.parse_args()
    targets = list(THEMES.keys()) if args.skin == "all" else [args.skin]
    for skin_id in targets:
        render_skin_bumpers(skin_id)


if __name__ == "__main__":
    main()
