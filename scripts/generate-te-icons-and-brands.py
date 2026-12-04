#!/usr/bin/env python3
"""
Generate all bespoke Teenage Engineering broadcast vector icons (47 base icons),
Solunaria sacred-geometry icon overrides, skin brand wordmarks/emblems, and
the 512x512 desktop application icon (share/aimvc.svg).

All paths are freshly authored on a strict 24x24 optical grid (stroke 1.75px,
round caps/joins, tactile hardware LED dots). Base UI icons are pure #ffffff
so Icon.qml's GPU MultiEffect tints them cleanly to any active skin or Omarchy
desktop theme.
"""

from __future__ import annotations

import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICONS_DIR = ROOT / "assets" / "icons"
BRAND_DIR = ROOT / "assets" / "brand"
SHARE_DIR = ROOT / "share"
LUNAR_DIR = ROOT / "assets" / "skins" / "aimvc-lunar"
SOLUNARIA_DIR = ROOT / "assets" / "skins" / "solunaria"
SOLUNARIA_ICONS_DIR = SOLUNARIA_DIR / "icons"


def wrap_icon(body: str) -> str:
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" '
        'width="24" height="24" fill="none" stroke="#ffffff" '
        'stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">\n'
        f"{body.strip()}\n"
        "</svg>\n"
    )


def star8_points(cx: float, cy: float, r_outer: float, r_inner: float) -> str:
    pts = []
    for i in range(16):
        ang = -math.pi / 2 + i * (math.pi / 8)
        r = r_outer if i % 2 == 0 else r_inner
        pts.append(f"{cx + r * math.cos(ang):.2f},{cy + r * math.sin(ang):.2f}")
    return " ".join(pts)


# 47 Teenage Engineering-inspired precision broadcast icons (24x24 optical grid).
TE_ICONS: dict[str, str] = {
    "activity": """
  <rect x="2.5" y="4" width="19" height="16" rx="2.5"/>
  <path d="M5.5 12h2.8l1.9-4.5 3.1 9 2-4.5h3.2"/>
  <circle cx="18.2" cy="7.2" r="0.9" fill="#ffffff" stroke="none"/>
""",
    "alert": """
  <path d="M12 3.2 21 19a1.5 1.5 0 0 1-1.3 2.25H4.3A1.5 1.5 0 0 1 3 19L12 3.2Z"/>
  <line x1="12" y1="9.2" x2="12" y2="14"/>
  <circle cx="12" cy="17.2" r="1.05" fill="#ffffff" stroke="none"/>
""",
    "bot": """
  <line x1="12" y1="3" x2="12" y2="6.2"/>
  <circle cx="12" cy="2.6" r="1.1" fill="#ffffff" stroke="none"/>
  <rect x="4" y="6.5" width="16" height="12.5" rx="3"/>
  <line x1="2" y1="11.5" x2="4" y2="11.5"/>
  <line x1="20" y1="11.5" x2="22" y2="11.5"/>
  <circle cx="9.2" cy="12" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="14.8" cy="12" r="1.25" fill="#ffffff" stroke="none"/>
  <line x1="9" y1="15.8" x2="15" y2="15.8"/>
  <line x1="8.5" y1="19" x2="8.5" y2="21"/>
  <line x1="15.5" y1="19" x2="15.5" y2="21"/>
""",
    "cast": """
  <path d="M3 8.2V6.5A2.5 2.5 0 0 1 5.5 4h13A2.5 2.5 0 0 1 21 6.5v11a2.5 2.5 0 0 1-2.5 2.5h-4.3"/>
  <circle cx="4.5" cy="19.5" r="1.2" fill="#ffffff" stroke="none"/>
  <path d="M3.5 15.2a5.3 5.3 0 0 1 5.3 5.3"/>
  <path d="M3.5 11.4a9.1 9.1 0 0 1 9.1 9.1"/>
  <circle cx="17.8" cy="7.2" r="0.85" fill="#ffffff" stroke="none"/>
""",
    "check": """
  <path d="M4.5 12.6 9.6 17.7 19.8 6.8"/>
""",
    "close": """
  <line x1="6" y1="6" x2="18" y2="18"/>
  <line x1="18" y1="6" x2="6" y2="18"/>
""",
    "command": """
  <path d="M15 6v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3V6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3Z"/>
""",
    "copy": """
  <rect x="8.5" y="8.5" width="11.5" height="11.5" rx="2.2"/>
  <path d="M15.5 8.5V6.2A2.2 2.2 0 0 0 13.3 4H6.2A2.2 2.2 0 0 0 4 6.2v7.1a2.2 2.2 0 0 0 2.2 2.2h2.3"/>
  <circle cx="16.8" cy="11.6" r="0.9" fill="#ffffff" stroke="none"/>
""",
    "download": """
  <path d="M12 4v11.2"/>
  <path d="m7.8 11.4 4.2 4.2 4.2-4.2"/>
  <path d="M4 16.5v1.8A2.2 2.2 0 0 0 6.2 20.5h11.6a2.2 2.2 0 0 0 2.2-2.2v-1.8"/>
""",
    "edit-3": """
  <path d="M14.2 4.8 19.2 9.8 9.2 19.8H4.2v-5L14.2 4.8Z"/>
  <line x1="12.2" y1="6.8" x2="17.2" y2="11.8"/>
  <line x1="13" y1="19.8" x2="20" y2="19.8"/>
""",
    "external-link": """
  <path d="M14.5 4h5.5v5.5"/>
  <line x1="11" y1="13" x2="19.8" y2="4.2"/>
  <path d="M18.5 13.5v4.3A2.2 2.2 0 0 1 16.3 20H6.2A2.2 2.2 0 0 1 4 17.8V7.7A2.2 2.2 0 0 1 6.2 5.5h4.3"/>
""",
    "eye-off": """
  <path d="M3 12c2.2-4 5.5-6 9-6 1.5 0 2.9.4 4.2 1.1"/>
  <path d="M21 12c-1.8 3.3-4.6 5.5-8.2 5.9-1.6.2-3.2-.1-4.8-.8"/>
  <path d="M9.9 9.9a3 3 0 0 0 4.2 4.2"/>
  <line x1="3.5" y1="3.5" x2="20.5" y2="20.5"/>
""",
    "eye": """
  <path d="M2.5 12c2.3-4.2 5.7-6.2 9.5-6.2s7.2 2 9.5 6.2c-2.3 4.2-5.7 6.2-9.5 6.2S4.8 16.2 2.5 12Z"/>
  <circle cx="12" cy="12" r="3"/>
  <circle cx="12" cy="12" r="1" fill="#ffffff" stroke="none"/>
""",
    "film": """
  <rect x="3" y="4" width="18" height="16" rx="2.5"/>
  <line x1="7.2" y1="4" x2="7.2" y2="20"/>
  <line x1="16.8" y1="4" x2="16.8" y2="20"/>
  <line x1="3" y1="8.5" x2="7.2" y2="8.5"/>
  <line x1="3" y1="15.5" x2="7.2" y2="15.5"/>
  <line x1="16.8" y1="8.5" x2="21" y2="8.5"/>
  <line x1="16.8" y1="15.5" x2="21" y2="15.5"/>
  <line x1="7.2" y1="12" x2="16.8" y2="12"/>
""",
    "folder": """
  <path d="M3 7a2.2 2.2 0 0 1 2.2-2.2h4.2l2.1 2.4h7.3A2.2 2.2 0 0 1 21 9.4v8.4a2.2 2.2 0 0 1-2.2 2.2H5.2A2.2 2.2 0 0 1 3 17.8V7Z"/>
  <circle cx="17.4" cy="10.8" r="0.85" fill="#ffffff" stroke="none"/>
""",
    "fullscreen": """
  <path d="M4 9V5.5A1.5 1.5 0 0 1 5.5 4H9"/>
  <path d="M15 4h3.5A1.5 1.5 0 0 1 20 5.5V9"/>
  <path d="M20 15v3.5a1.5 1.5 0 0 1-1.5 1.5H15"/>
  <path d="M9 20H5.5A1.5 1.5 0 0 1 4 18.5V15"/>
  <circle cx="12" cy="12" r="1.1" fill="#ffffff" stroke="none"/>
""",
    "grip-vertical": """
  <circle cx="9.2" cy="6.2" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="14.8" cy="6.2" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="9.2" cy="12" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="14.8" cy="12" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="9.2" cy="17.8" r="1.25" fill="#ffffff" stroke="none"/>
  <circle cx="14.8" cy="17.8" r="1.25" fill="#ffffff" stroke="none"/>
""",
    "guide": """
  <rect x="3" y="4.5" width="18" height="15" rx="2.5"/>
  <line x1="8.5" y1="4.5" x2="8.5" y2="19.5"/>
  <line x1="3" y1="9.5" x2="21" y2="9.5"/>
  <line x1="3" y1="14.5" x2="21" y2="14.5"/>
  <line x1="11.2" y1="12" x2="17.8" y2="12"/>
  <circle cx="5.8" cy="12" r="0.95" fill="#ffffff" stroke="none"/>
""",
    "heart-pulse": """
  <path d="M19.3 13.8 12 20.5l-7.3-6.7A4.9 4.9 0 0 1 12 7.2a4.9 4.9 0 0 1 7.3 6.6Z"/>
  <path d="M7.5 12.2h2.2l1.4-2.8 1.9 5 1.3-2.2h2.2"/>
""",
    "home": """
  <path d="M3.5 10.6 12 3.8l8.5 6.8"/>
  <path d="M5.5 9.2v9.6A1.5 1.5 0 0 0 7 20.3h10a1.5 1.5 0 0 0 1.5-1.5V9.2"/>
  <rect x="9.6" y="13.5" width="4.8" height="6.8" rx="0.8"/>
  <circle cx="12" cy="9.2" r="0.95" fill="#ffffff" stroke="none"/>
""",
    "keyboard": """
  <rect x="2.5" y="5.5" width="19" height="13" rx="2.5"/>
  <circle cx="6.2" cy="9.5" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="9.8" cy="9.5" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="13.8" cy="9.5" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="17.8" cy="9.5" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="7.4" cy="12.6" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="12" cy="12.6" r="0.95" fill="#ffffff" stroke="none"/>
  <circle cx="16.6" cy="12.6" r="0.95" fill="#ffffff" stroke="none"/>
  <line x1="7.5" y1="15.8" x2="16.5" y2="15.8"/>
""",
    "layers": """
  <path d="M12 3.5 21 8.2 12 12.9 3 8.2 12 3.5Z"/>
  <path d="m3 12.6 9 4.7 9-4.7"/>
  <path d="m3 16.4 9 4.7 9-4.7"/>
""",
    "mic": """
  <rect x="8.5" y="3" width="7" height="10.8" rx="3.5"/>
  <path d="M5.5 11.2a6.5 6.5 0 0 0 13 0"/>
  <line x1="12" y1="17.7" x2="12" y2="21"/>
  <line x1="8.8" y1="21" x2="15.2" y2="21"/>
  <line x1="10.8" y1="7" x2="13.2" y2="7"/>
""",
    "minimize": """
  <path d="M9 4v3.5A1.5 1.5 0 0 1 7.5 9H4"/>
  <path d="M20 9h-3.5A1.5 1.5 0 0 1 15 7.5V4"/>
  <path d="M15 20v-3.5a1.5 1.5 0 0 1 1.5-1.5H20"/>
  <path d="M4 15h3.5A1.5 1.5 0 0 1 9 16.5V20"/>
""",
    "pause": """
  <rect x="5.8" y="4.5" width="4.4" height="15" rx="1.4" fill="#ffffff"/>
  <rect x="13.8" y="4.5" width="4.4" height="15" rx="1.4" fill="#ffffff"/>
""",
    "pip": """
  <rect x="2.8" y="4.2" width="18.4" height="15.6" rx="2.5"/>
  <rect x="11.2" y="11" width="7.4" height="6.2" rx="1.3" fill="#ffffff"/>
  <circle cx="6.2" cy="7.6" r="0.95" fill="#ffffff" stroke="none"/>
""",
    "play": """
  <path d="M6.8 4.8 19.2 12 6.8 19.2V4.8Z" fill="#ffffff"/>
""",
    "plus": """
  <line x1="12" y1="5" x2="12" y2="19"/>
  <line x1="5" y1="12" x2="19" y2="12"/>
""",
    "radio": """
  <circle cx="12" cy="12" r="2.1" fill="#ffffff" stroke="none"/>
  <path d="M8.1 8.1a5.5 5.5 0 0 0 0 7.8"/>
  <path d="M15.9 8.1a5.5 5.5 0 0 1 0 7.8"/>
  <path d="M5.1 5.1a9.8 9.8 0 0 0 0 13.8"/>
  <path d="M18.9 5.1a9.8 9.8 0 0 1 0 13.8"/>
""",
    "refresh": """
  <path d="M19.5 11.5A7.5 7.5 0 1 0 17.6 17"/>
  <path d="M19.8 5.2v5.8h-5.8"/>
  <circle cx="12" cy="12" r="1.15" fill="#ffffff" stroke="none"/>
""",
    "search": """
  <circle cx="10.8" cy="10.8" r="6.8"/>
  <line x1="15.9" y1="15.9" x2="20.5" y2="20.5"/>
  <circle cx="10.8" cy="10.8" r="1.05" fill="#ffffff" stroke="none"/>
""",
    "send": """
  <path d="M20.5 3.8 10.6 13.7"/>
  <path d="M20.5 3.8 14 20.5l-3.4-6.8L3.8 10.3 20.5 3.8Z"/>
""",
    "settings": """
  <circle cx="12" cy="12" r="3.2"/>
  <circle cx="12" cy="12" r="7.5"/>
  <line x1="12" y1="2.2" x2="12" y2="4.5"/>
  <line x1="12" y1="19.5" x2="12" y2="21.8"/>
  <line x1="2.2" y1="12" x2="4.5" y2="12"/>
  <line x1="19.5" y1="12" x2="21.8" y2="12"/>
  <line x1="5.1" y1="5.1" x2="6.7" y2="6.7"/>
  <line x1="17.3" y1="17.3" x2="18.9" y2="18.9"/>
  <line x1="18.9" y1="5.1" x2="17.3" y2="6.7"/>
  <line x1="6.7" y1="17.3" x2="5.1" y2="18.9"/>
""",
    "share-2": """
  <circle cx="17.5" cy="5.5" r="2.6"/>
  <circle cx="6.5" cy="12" r="2.6"/>
  <circle cx="17.5" cy="18.5" r="2.6"/>
  <line x1="8.8" y1="10.7" x2="15.2" y2="6.8"/>
  <line x1="8.8" y1="13.3" x2="15.2" y2="17.2"/>
""",
    "shield": """
  <path d="M12 3 4.8 6v5.6c0 4.6 3.1 8.4 7.2 9.7 4.1-1.3 7.2-5.1 7.2-9.7V6L12 3Z"/>
  <path d="m9.2 12.1 2 2 3.8-4"/>
""",
    "shuffle": """
  <path d="M16.2 4.5H20v3.8"/>
  <path d="M4 18.5 20 4.5"/>
  <path d="M20 15.7v3.8h-3.8"/>
  <path d="m14.2 14.2 5.8 5.3"/>
  <path d="m4 5.5 5.4 4.8"/>
""",
    "skip-back": """
  <path d="M18.2 5.6 9.4 12l8.8 6.4V5.6Z" fill="#ffffff"/>
  <line x1="5.8" y1="5.6" x2="5.8" y2="18.4" stroke-width="2.1"/>
""",
    "skip-forward": """
  <path d="M5.8 5.6 14.6 12l-8.8 6.4V5.6Z" fill="#ffffff"/>
  <line x1="18.2" y1="5.6" x2="18.2" y2="18.4" stroke-width="2.1"/>
""",
    "sparkles": """
  <path d="M11 3.2 12.8 8.4 18 10.2 12.8 12 11 17.2 9.2 12 4 10.2 9.2 8.4 11 3.2Z"/>
  <circle cx="18.5" cy="17.5" r="1.4" fill="#ffffff" stroke="none"/>
  <circle cx="18.8" cy="5.4" r="1" fill="#ffffff" stroke="none"/>
  <circle cx="5.2" cy="18.2" r="0.9" fill="#ffffff" stroke="none"/>
""",
    "star-filled": """
  <polygon points="12,3.1 14.7,8.6 20.8,9.5 16.4,13.7 17.4,19.8 12,16.9 6.6,19.8 7.6,13.7 3.2,9.5 9.3,8.6" fill="#ffffff"/>
""",
    "star": """
  <polygon points="12,3.1 14.7,8.6 20.8,9.5 16.4,13.7 17.4,19.8 12,16.9 6.6,19.8 7.6,13.7 3.2,9.5 9.3,8.6"/>
""",
    "trash": """
  <line x1="4" y1="6.5" x2="20" y2="6.5"/>
  <path d="M9.2 6.5V4.6A1.4 1.4 0 0 1 10.6 3.2h2.8a1.4 1.4 0 0 1 1.4 1.4v1.9"/>
  <path d="M6.2 6.5 7.2 19a2 2 0 0 0 2 1.8h5.6a2 2 0 0 0 2-1.8l1-12.5"/>
  <line x1="10.2" y1="10.5" x2="10.2" y2="16.2"/>
  <line x1="13.8" y1="10.5" x2="13.8" y2="16.2"/>
""",
    "tv": """
  <rect x="2.8" y="6.2" width="18.4" height="13.6" rx="2.5"/>
  <path d="M8.2 3 12 6.2 15.8 3"/>
  <circle cx="17.8" cy="9.5" r="0.95" fill="#ffffff" stroke="none"/>
  <line x1="6.5" y1="16.6" x2="10.5" y2="16.6"/>
""",
    "undo-2": """
  <path d="M8.5 5.5 4 10l4.5 4.5"/>
  <path d="M4.5 10h9.7a5.3 5.3 0 1 1 0 10.6h-3.7"/>
""",
    "upload": """
  <path d="M12 15.5V4.2"/>
  <path d="m7.8 8.2 4.2-4.2 4.2 4.2"/>
  <path d="M4 16.5v1.8A2.2 2.2 0 0 0 6.2 20.5h11.6a2.2 2.2 0 0 0 2.2-2.2v-1.8"/>
""",
    "volume-muted": """
  <path d="M4 9.5h3.6L12.5 5.5v13l-4.9-4H4a1.2 1.2 0 0 1-1.2-1.2v-2.6A1.2 1.2 0 0 1 4 9.5Z"/>
  <line x1="16.2" y1="9.2" x2="21" y2="14"/>
  <line x1="21" y1="9.2" x2="16.2" y2="14"/>
""",
    "volume": """
  <path d="M4 9.5h3.6L12.5 5.5v13l-4.9-4H4a1.2 1.2 0 0 1-1.2-1.2v-2.6A1.2 1.2 0 0 1 4 9.5Z"/>
  <path d="M15.8 9.2a4.1 4.1 0 0 1 0 5.6"/>
  <path d="M18.6 6.6a7.8 7.8 0 0 1 0 10.8"/>
""",
}

# Solunaria sacred-geometry / Anunnaki astrolabe icon overrides (7 icons).
SOLUNARIA_ICONS: dict[str, str] = {
    "sparkles": f"""
  <polygon points="{star8_points(12, 12, 8.8, 3.6)}"/>
  <circle cx="12" cy="12" r="1.2" fill="#ffffff" stroke="none"/>
""",
    "star": f"""
  <polygon points="{star8_points(12, 12, 8.8, 3.5)}"/>
""",
    "star-filled": f"""
  <polygon points="{star8_points(12, 12, 8.8, 3.5)}" fill="#ffffff"/>
""",
    "home": """
  <path d="M3 19.5h18"/>
  <path d="M4.8 19.5v-3.8h14.4v3.8"/>
  <path d="M7.2 15.7v-3.8h9.6v3.8"/>
  <path d="M9.6 11.9V8.5h4.8v3.4"/>
  <circle cx="12" cy="5.2" r="1.25" fill="#ffffff" stroke="none"/>
""",
    "radio": """
  <circle cx="12" cy="12" r="8.8"/>
  <circle cx="12" cy="12" r="4.6"/>
  <circle cx="12" cy="12" r="1.45" fill="#ffffff" stroke="none"/>
  <line x1="12" y1="2.2" x2="12" y2="5.2"/>
  <line x1="12" y1="18.8" x2="12" y2="21.8"/>
  <line x1="2.2" y1="12" x2="5.2" y2="12"/>
  <line x1="18.8" y1="12" x2="21.8" y2="12"/>
""",
    "bot": """
  <path d="M7.5 6.2 12 3l4.5 3.2"/>
  <circle cx="12" cy="3" r="1.15" fill="#ffffff" stroke="none"/>
  <path d="M4.5 9.2A3 3 0 0 1 7.5 6.2h9a3 3 0 0 1 3 3v7.3a3 3 0 0 1-3 3h-9a3 3 0 0 1-3-3V9.2Z"/>
  <polygon points="9.2,11.2 10.6,12.2 9.2,13.2 7.8,12.2" fill="#ffffff" stroke="none"/>
  <polygon points="14.8,11.2 16.2,12.2 14.8,13.2 13.4,12.2" fill="#ffffff" stroke="none"/>
  <line x1="9" y1="16" x2="15" y2="16"/>
""",
    "cast": """
  <path d="M3.2 8.5V6.5A2.3 2.3 0 0 1 5.5 4.2h13a2.3 2.3 0 0 1 2.3 2.3v11a2.3 2.3 0 0 1-2.3 2.3H14"/>
  <circle cx="4.8" cy="19.2" r="1.3" fill="#ffffff" stroke="none"/>
  <path d="M3.8 14.8a5.4 5.4 0 0 1 5.4 5.4"/>
  <path d="M3.8 11.2a9 9 0 0 1 9 9"/>
  <polygon points="17.2,6.4 17.9,7.8 19.3,8.5 17.9,9.2 17.2,10.6 16.5,9.2 15.1,8.5 16.5,7.8" fill="#ffffff" stroke="none"/>
""",
}


def make_aimvc_desktop_icon() -> str:
    """512x512 bespoke Teenage Engineering + Orbital Play Prism desktop icon."""
    return """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">
  <defs>
    <radialGradient id="bgGrad" cx="35%" cy="28%" r="78%">
      <stop offset="0%" stop-color="#191d30"/>
      <stop offset="55%" stop-color="#0d101b"/>
      <stop offset="100%" stop-color="#07080e"/>
    </radialGradient>
    <linearGradient id="rimGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#38bdf8" stop-opacity="0.55"/>
      <stop offset="50%" stop-color="#818cf8" stop-opacity="0.28"/>
      <stop offset="100%" stop-color="#c084fc" stop-opacity="0.45"/>
    </linearGradient>
    <linearGradient id="orbitGrad" x1="0%" y1="100%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#818cf8"/>
      <stop offset="55%" stop-color="#38bdf8"/>
      <stop offset="100%" stop-color="#e0f2fe"/>
    </linearGradient>
    <linearGradient id="prismGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#ffffff"/>
      <stop offset="70%" stop-color="#dbeafe"/>
      <stop offset="100%" stop-color="#a5b4fc"/>
    </linearGradient>
    <radialGradient id="prismGlow" cx="50%" cy="50%" r="50%">
      <stop offset="0%" stop-color="#818cf8" stop-opacity="0.34"/>
      <stop offset="60%" stop-color="#38bdf8" stop-opacity="0.10"/>
      <stop offset="100%" stop-color="#000000" stop-opacity="0"/>
    </radialGradient>
  </defs>

  <!-- Precision squircle hardware enclosure -->
  <rect x="24" y="24" width="464" height="464" rx="108" fill="url(#bgGrad)"/>
  <rect x="27" y="27" width="458" height="458" rx="105" fill="none" stroke="url(#rimGrad)" stroke-width="4"/>

  <!-- Subtle technical inner grid circle -->
  <circle cx="256" cy="256" r="172" fill="url(#prismGlow)"/>
  <circle cx="256" cy="256" r="154" fill="none" stroke="#818cf8" stroke-opacity="0.20" stroke-width="2.5"/>
  <circle cx="256" cy="256" r="118" fill="none" stroke="#38bdf8" stroke-opacity="0.14" stroke-width="1.5" stroke-dasharray="6 10"/>

  <!-- Tilted orbital wave ring (matches the lunar flag!) -->
  <g transform="translate(256 256) rotate(-32)">
    <ellipse cx="0" cy="0" rx="176" ry="56" fill="none" stroke="url(#orbitGrad)" stroke-width="10" stroke-linecap="round"/>
    <circle cx="176" cy="0" r="11" fill="#38bdf8"/>
    <circle cx="-176" cy="0" r="6" fill="#818cf8"/>
  </g>

  <!-- Signature Orbital Play Prism -->
  <path d="M 204 156 L 352 256 L 204 356 Z" fill="none" stroke="url(#prismGrad)" stroke-width="20" stroke-linejoin="round" stroke-linecap="round"/>
  <path d="M 232 200 L 314 256 L 232 312 Z" fill="#818cf8" fill-opacity="0.24"/>

  <!-- Teenage Engineering corner register tally LED -->
  <circle cx="412" cy="100" r="10" fill="#38bdf8"/>
  <circle cx="412" cy="100" r="18" fill="#38bdf8" fill-opacity="0.18"/>
  <!-- Corner calibration ticks -->
  <line x1="92" y1="416" x2="124" y2="416" stroke="#94a3b8" stroke-opacity="0.45" stroke-width="4" stroke-linecap="round"/>
  <circle cx="140" cy="416" r="3.5" fill="#818cf8" fill-opacity="0.75"/>
</svg>
"""


def make_lunar_emblem() -> str:
    """Compact 48x48 Orbital Play Prism emblem for AIMVC Lunar."""
    return """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48" width="48" height="48">
  <defs>
    <linearGradient id="orbG" x1="0%" y1="100%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#818cf8"/>
      <stop offset="60%" stop-color="#38bdf8"/>
      <stop offset="100%" stop-color="#f4f6fb"/>
    </linearGradient>
  </defs>
  <circle cx="24" cy="24" r="19" fill="none" stroke="#818cf8" stroke-opacity="0.32" stroke-width="1.25"/>
  <g transform="translate(24 24) rotate(-32)">
    <ellipse cx="0" cy="0" rx="20.5" ry="6.8" fill="none" stroke="url(#orbG)" stroke-width="2.1"/>
    <circle cx="20.5" cy="0" r="2.2" fill="#38bdf8"/>
  </g>
  <path d="M 18 13.5 L 34.2 24 L 18 34.5 Z" fill="none" stroke="#f4f6fb" stroke-width="3" stroke-linejoin="round"/>
</svg>
"""


def make_lunar_brand_mark() -> str:
    """Crisp 256x44 horizontal AIMVC vector lockup (pure geometric paths, zero font fallback drift)."""
    return """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 44" width="256" height="44">
  <defs>
    <linearGradient id="lunarOrb" x1="0%" y1="100%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#818cf8"/>
      <stop offset="60%" stop-color="#38bdf8"/>
      <stop offset="100%" stop-color="#f4f6fb"/>
    </linearGradient>
  </defs>

  <!-- Orbital Play Prism emblem -->
  <g transform="translate(22 22)">
    <circle cx="0" cy="0" r="16.5" fill="none" stroke="#818cf8" stroke-opacity="0.34" stroke-width="1.2"/>
    <g transform="rotate(-32)">
      <ellipse cx="0" cy="0" rx="18.2" ry="6.1" fill="none" stroke="url(#lunarOrb)" stroke-width="1.9"/>
      <circle cx="18.2" cy="0" r="2.1" fill="#38bdf8"/>
    </g>
    <path d="M -5.4 -9.2 L 9.5 0 L -5.4 9.2 Z" fill="none" stroke="#f4f6fb" stroke-width="2.6" stroke-linejoin="round"/>
  </g>

  <!-- Precision geometric wordmark: AIMVC (drawn as crisp technical vector paths) -->
  <g fill="none" stroke="#f4f6fb" stroke-width="2.55" stroke-linecap="round" stroke-linejoin="round">
    <!-- A -->
    <path d="M 55 31 L 62.5 13 L 70 31"/>
    <line x1="57.7" y1="25.2" x2="67.3" y2="25.2"/>
    <!-- I -->
    <line x1="78.5" y1="13" x2="78.5" y2="31"/>
    <!-- M -->
    <path d="M 88 31 L 88 13 L 96.5 24.5 L 105 13 L 105 31"/>
    <!-- V -->
    <path d="M 114.5 13 L 122 31 L 129.5 13"/>
    <!-- C -->
    <path d="M 150.5 16.3 A 9 9 0 1 0 150.5 27.7"/>
  </g>

  <!-- Teenage Engineering separator + TV broadcast badge -->
  <circle cx="163.5" cy="22" r="2.2" fill="#38bdf8"/>
  <rect x="173" y="13" width="66" height="18" rx="9" fill="#818cf8" fill-opacity="0.16" stroke="#818cf8" stroke-opacity="0.52" stroke-width="1.15"/>
  <circle cx="184" cy="22" r="2.6" fill="#38bdf8"/>
  <!-- Crisp micro vector "LUNAR" -->
  <g fill="none" stroke="#dbeafe" stroke-width="1.45" stroke-linecap="round" stroke-linejoin="round">
    <!-- L -->
    <path d="M 192.5 18.4 V 25.6 H 196.4"/>
    <!-- U -->
    <path d="M 199.6 18.4 V 23.4 A 2.1 2.1 0 0 0 203.8 23.4 V 18.4"/>
    <!-- N -->
    <path d="M 207.4 25.6 V 18.4 L 212 25.6 V 18.4"/>
    <!-- A -->
    <path d="M 215.2 25.6 L 217.6 18.4 L 220 25.6"/>
    <line x1="216.1" y1="23.4" x2="219.1" y2="23.4"/>
    <!-- R -->
    <path d="M 223.2 25.6 V 18.4 H 226.1 A 1.7 1.7 0 0 1 226.1 21.8 H 223.2 M 225.4 21.8 L 227.6 25.6"/>
  </g>
</svg>
"""


def make_lunar_flag_art() -> str:
    """560x340 matte-obsidian lunar flag featuring the Orbital Play Prism + AI MUSIC VIDEO logo."""
    return """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 560 340" width="560" height="340">
  <defs>
    <linearGradient id="clothBg" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#0f1422"/>
      <stop offset="50%" stop-color="#0a0d17"/>
      <stop offset="100%" stop-color="#06080f"/>
    </linearGradient>
    <linearGradient id="flagOrb" x1="0%" y1="100%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#818cf8"/>
      <stop offset="55%" stop-color="#38bdf8"/>
      <stop offset="100%" stop-color="#f4f6fb"/>
    </linearGradient>
    <radialGradient id="emblemHalo" cx="50%" cy="42%" r="44%">
      <stop offset="0%" stop-color="#818cf8" stop-opacity="0.28"/>
      <stop offset="55%" stop-color="#38bdf8" stop-opacity="0.09"/>
      <stop offset="100%" stop-color="#000000" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="ruleGrad" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#818cf8" stop-opacity="0.15"/>
      <stop offset="50%" stop-color="#38bdf8" stop-opacity="0.85"/>
      <stop offset="100%" stop-color="#c084fc" stop-opacity="0.15"/>
    </linearGradient>
  </defs>

  <!-- Deep matte obsidian woven lunar banner cloth -->
  <rect x="0" y="0" width="560" height="340" rx="4" fill="url(#clothBg)"/>
  <rect x="2" y="2" width="556" height="336" rx="3" fill="none" stroke="#94a3b8" stroke-opacity="0.16" stroke-width="2"/>
  <rect x="14" y="14" width="532" height="312" rx="2" fill="none" stroke="#818cf8" stroke-opacity="0.10" stroke-width="1"/>

  <!-- Left hoist sleeve reinforcement + metallic grommets -->
  <rect x="0" y="0" width="18" height="340" fill="#171d2e" fill-opacity="0.88"/>
  <line x1="18" y1="0" x2="18" y2="340" stroke="#94a3b8" stroke-opacity="0.22" stroke-width="1.5"/>
  <circle cx="9" cy="30" r="4.5" fill="#070910" stroke="#cbd5e1" stroke-opacity="0.72" stroke-width="1.6"/>
  <circle cx="9" cy="170" r="4.5" fill="#070910" stroke="#cbd5e1" stroke-opacity="0.65" stroke-width="1.6"/>
  <circle cx="9" cy="310" r="4.5" fill="#070910" stroke="#cbd5e1" stroke-opacity="0.72" stroke-width="1.6"/>

  <!-- Subtle radiant bloom behind the Orbital Play Prism -->
  <ellipse cx="290" cy="128" rx="185" ry="120" fill="url(#emblemHalo)"/>

  <!-- Signature Orbital Play Prism centered above typography -->
  <g transform="translate(290 124)">
    <circle cx="0" cy="0" r="70" fill="none" stroke="#818cf8" stroke-opacity="0.26" stroke-width="1.6"/>
    <circle cx="0" cy="0" r="54" fill="none" stroke="#38bdf8" stroke-opacity="0.16" stroke-width="1.2" stroke-dasharray="4 7"/>
    <g transform="rotate(-29)">
      <ellipse cx="0" cy="0" rx="84" ry="26" fill="none" stroke="url(#flagOrb)" stroke-width="4.2"/>
      <circle cx="84" cy="0" r="5" fill="#38bdf8"/>
      <circle cx="-84" cy="0" r="3" fill="#818cf8"/>
    </g>
    <path d="M -24 -42 L 42 0 L -24 42 Z" fill="#818cf8" fill-opacity="0.18" stroke="#f8fafc" stroke-width="8.5" stroke-linejoin="round" stroke-linecap="round"/>
  </g>

  <!-- Hairline broadcast telemetry divider -->
  <rect x="86" y="220" width="408" height="2" rx="1" fill="url(#ruleGrad)"/>

  <!-- Bold pure-vector geometric "AI MUSIC VIDEO" logo lettering (crisp at every scale!) -->
  <g fill="none" stroke="#f8fafc" stroke-width="4.4" stroke-linecap="round" stroke-linejoin="round" transform="translate(88 242)">
    <!-- A -->
    <path d="M 0 32 L 12 0 L 24 32"/>
    <line x1="4.4" y1="21.5" x2="19.6" y2="21.5"/>
    <!-- I -->
    <line x1="36" y1="0" x2="36" y2="32"/>

    <!-- Cyan separator dot -->
    <circle cx="53" cy="16" r="3.4" fill="#38bdf8" stroke="none"/>

    <!-- M -->
    <path d="M 70 32 V 0 L 84 20 L 98 0 V 32"/>
    <!-- U -->
    <path d="M 112 0 V 21 A 10.5 10.5 0 0 0 133 21 V 0"/>
    <!-- S -->
    <path d="M 167 5.5 C 165 1.8 161 0 156 0 C 150.5 0 146.5 3.2 146.5 7.6 C 146.5 12.2 150.5 14 157 15.6 C 163.5 17.2 168 19.2 168 24.4 C 168 29.2 163.6 32 156.8 32 C 151.2 32 147.2 29.8 145.5 26"/>
    <!-- I -->
    <line x1="181" y1="0" x2="181" y2="32"/>
    <!-- C -->
    <path d="M 215 6 A 15.5 15.5 0 1 0 215 26"/>

    <!-- Indigo separator dot -->
    <circle cx="231" cy="16" r="3.4" fill="#818cf8" stroke="none"/>

    <!-- V -->
    <path d="M 248 0 L 260 32 L 272 0"/>
    <!-- I -->
    <line x1="284" y1="0" x2="284" y2="32"/>
    <!-- D -->
    <path d="M 298 0 H 309 A 16 16 0 0 1 309 32 H 298 Z"/>
    <!-- E -->
    <path d="M 354 0 H 337 V 32 H 354"/>
    <line x1="337" y1="16" x2="351" y2="16"/>
    <!-- O -->
    <circle cx="382" cy="16" r="15.5"/>
  </g>

  <!-- Subtle Teenage Engineering corner tally dot & broadcast footer ticks -->
  <circle cx="526" cy="32" r="4.5" fill="#38bdf8"/>
  <circle cx="526" cy="32" r="9" fill="#38bdf8" fill-opacity="0.18"/>
  <line x1="240" y1="302" x2="340" y2="302" stroke="#94a3b8" stroke-opacity="0.30" stroke-width="2" stroke-linecap="round"/>
  <circle cx="228" cy="302" r="2.2" fill="#818cf8" fill-opacity="0.7"/>
  <circle cx="352" cy="302" r="2.2" fill="#38bdf8" fill-opacity="0.7"/>
</svg>
"""


def make_solunaria_emblem() -> str:
    """48x48 hammered-gold eight-pointed Star of Inanna (Dingir) astrolabe crest."""
    pts = star8_points(24, 24, 14.5, 4.6)
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48" width="48" height="48">
  <defs>
    <linearGradient id="solGold" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#f7df9d"/>
      <stop offset="50%" stop-color="#d4a84b"/>
      <stop offset="100%" stop-color="#9e7425"/>
    </linearGradient>
  </defs>
  <circle cx="24" cy="24" r="20" fill="none" stroke="url(#solGold)" stroke-width="1.8"/>
  <circle cx="24" cy="24" r="16.2" fill="none" stroke="#d4a84b" stroke-opacity="0.45" stroke-width="1"/>
  <polygon points="{pts}" fill="url(#solGold)" stroke="#f7df9d" stroke-width="0.6" stroke-linejoin="round"/>
  <circle cx="24" cy="24" r="2.6" fill="#080a0e" stroke="#f7df9d" stroke-width="1"/>
  <circle cx="24" cy="4" r="1.6" fill="#2fa89c"/>
  <circle cx="44" cy="24" r="1.4" fill="#c84b8a"/>
</svg>
"""


def make_solunaria_brand_mark() -> str:
    """272x44 horizontal Solunaria vector crest + geometric SOLUNARIA lettering."""
    pts = star8_points(22, 22, 12.6, 4.0)
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 272 44" width="272" height="44">
  <defs>
    <linearGradient id="solG" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#f7df9d"/>
      <stop offset="55%" stop-color="#d4a84b"/>
      <stop offset="100%" stop-color="#a67c2e"/>
    </linearGradient>
  </defs>

  <!-- Eight-pointed Star of Inanna (Dingir) inside double astrolabe ring -->
  <circle cx="22" cy="22" r="17.5" fill="none" stroke="url(#solG)" stroke-width="1.6"/>
  <circle cx="22" cy="22" r="14" fill="none" stroke="#d4a84b" stroke-opacity="0.42" stroke-width="0.9"/>
  <polygon points="{pts}" fill="url(#solG)"/>
  <circle cx="22" cy="22" r="2.2" fill="#080a0e"/>
  <circle cx="22" cy="4.5" r="1.6" fill="#2fa89c"/>

  <!-- Precision geometric wordmark: SOLUNARIA (vector paths, zero font drift) -->
  <g fill="none" stroke="#f2ead9" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round">
    <!-- S -->
    <path d="M 63 16.5 C 62 14.3 59.8 13.5 57.2 13.5 C 54.4 13.5 52.5 15 52.5 17.2 C 52.5 19.6 54.5 20.5 58 21.4 C 61.5 22.3 63.5 23.3 63.5 26 C 63.5 28.8 61.1 30.5 57.6 30.5 C 54.6 30.5 52.6 29.4 51.8 27.3"/>
    <!-- O -->
    <circle cx="77" cy="22" r="8.3"/>
    <!-- L -->
    <path d="M 93 13.7 V 30.3 H 103.5"/>
    <!-- U -->
    <path d="M 111 13.7 V 24.4 A 5.8 5.8 0 0 0 122.6 24.4 V 13.7"/>
    <!-- N -->
    <path d="M 131.5 30.3 V 13.7 L 143 30.3 V 13.7"/>
    <!-- A -->
    <path d="M 151 30.3 L 157.5 13.7 L 164 30.3"/>
    <line x1="153.5" y1="25" x2="161.5" y2="25"/>
    <!-- R -->
    <path d="M 172 30.3 V 13.7 H 179.2 A 4.4 4.4 0 0 1 179.2 22.5 H 172 M 177.8 22.5 L 183.5 30.3"/>
    <!-- I -->
    <line x1="191.5" y1="13.7" x2="191.5" y2="30.3"/>
    <!-- A -->
    <path d="M 199.5 30.3 L 206 13.7 L 212.5 30.3"/>
    <line x1="202" y1="25" x2="210" y2="25"/>
  </g>

  <!-- Celestial telemetry accent dots -->
  <circle cx="226" cy="22" r="2.2" fill="#d4a84b"/>
  <circle cx="235" cy="22" r="1.8" fill="#2fa89c"/>
  <circle cx="243" cy="22" r="1.6" fill="#c84b8a"/>
</svg>
"""


def main() -> None:
    ICONS_DIR.mkdir(parents=True, exist_ok=True)
    BRAND_DIR.mkdir(parents=True, exist_ok=True)
    SHARE_DIR.mkdir(parents=True, exist_ok=True)
    LUNAR_DIR.mkdir(parents=True, exist_ok=True)
    SOLUNARIA_ICONS_DIR.mkdir(parents=True, exist_ok=True)

    # 1. Regenerate all 47 Teenage Engineering base broadcast icons.
    for name, body in sorted(TE_ICONS.items()):
        (ICONS_DIR / f"{name}.svg").write_text(wrap_icon(body), encoding="utf-8")

    # 2. Generate Solunaria sacred-geometry icon overrides.
    for name, body in sorted(SOLUNARIA_ICONS.items()):
        (SOLUNARIA_ICONS_DIR / f"{name}.svg").write_text(wrap_icon(body), encoding="utf-8")

    # 3. Desktop app icon + AIMVC Lunar brand assets + QRC fallback brand mark.
    (SHARE_DIR / "aimvc.svg").write_text(make_aimvc_desktop_icon(), encoding="utf-8")
    (LUNAR_DIR / "emblem.svg").write_text(make_lunar_emblem(), encoding="utf-8")
    lunar_mark = make_lunar_brand_mark()
    (LUNAR_DIR / "brand-mark.svg").write_text(lunar_mark, encoding="utf-8")
    (LUNAR_DIR / "flag-art.svg").write_text(make_lunar_flag_art(), encoding="utf-8")
    (BRAND_DIR / "aimvc-horizontal.svg").write_text(lunar_mark, encoding="utf-8")

    # 4. Solunaria brand assets.
    (SOLUNARIA_DIR / "emblem.svg").write_text(make_solunaria_emblem(), encoding="utf-8")
    (SOLUNARIA_DIR / "brand-mark.svg").write_text(make_solunaria_brand_mark(), encoding="utf-8")

    print(
        f"Generated {len(TE_ICONS)} Teenage Engineering icons, "
        f"{len(SOLUNARIA_ICONS)} Solunaria overrides, share/aimvc.svg, "
        "and both skin vector wordmarks/emblems."
    )


if __name__ == "__main__":
    main()
