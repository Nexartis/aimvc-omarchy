#!/usr/bin/env python3
"""
omarchy-vault-sync — Canonical Local Video Consolidator & OCME Upload Tracker.

Policy:
  1. Sweeps all approved Nexartis / Omarchy / DJ Squircle / personal video project roots
     while excluding upstream third-party reference footage (omarchytv/docs/media),
     testdata, node_modules, .git, and intermediate work/proof scratch clips.
  2. Deduplicates by SHA-256 so every unique finished master appears once, preserving
     all existing OCME upload status, Content DIDs, Showrunner channels, and notes
     in /home/tony/Media/omarchy-vault/vault-registry.json.
  3. Generates 16:9 JPEG poster thumbnails under /home/tony/Media/omarchy-vault/thumbs/
     and non-duplicating symlinks under /home/tony/Media/omarchy-vault/by-project/.
  4. Sorts newest-first so freshly rendered studio videos immediately surface at the top
     of the Omarchy Rocks player's Vault tab (which watches vault-registry.json live).
"""

from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

HOME = Path.home()
VAULT_ROOT = Path(os.environ.get("OMARCHY_VAULT_ROOT", str(HOME / "Media" / "omarchy-vault")))
REGISTRY_PATH = VAULT_ROOT / "vault-registry.json"
REGISTRY_LOCK_PATH = VAULT_ROOT / ".vault-registry.lock"
MANIFEST_PATH = VAULT_ROOT / "manifest.json"
THUMBS_DIR = VAULT_ROOT / "thumbs"
BY_PROJECT_DIR = VAULT_ROOT / "by-project"

VIDEO_EXTS = {".mp4", ".mkv", ".mov", ".webm"}

# Ordered by priority: when two files share the exact same SHA-256, the earlier root wins
# as the canonical primary path.
SCAN_ROOTS: list[tuple[str, Path]] = [
    ("day1-deep-archive-revolution", HOME / "Media" / "djsquircle" / "renders" / "day1-deep-archive-revolution"),
    ("dj-squircle-renders", HOME / "Media" / "djsquircle" / "renders"),
    ("dj-squircle-sets", HOME / "Media" / "djsquircle" / "sets"),
    ("personal-videos", HOME / "Videos"),
    ("omarchyrocks-show", HOME / "Work" / "mvc-omarchy-tv" / "omarchyrocks-com" / "static" / "omarchy" / "show"),
    ("broadcaster-v2", HOME / "Work" / "mvc-omarchy-tv" / "core-cubi-broadcaster-v2" / "static" / "media"),
    ("musicvideoshow-ai", HOME / "Work" / "mvc-omarchy-tv" / "musicvideoshow-ai" / "static"),
    ("cubicube-com", HOME / "Work" / "cubicube-com" / "static"),
    ("nexartis-com", HOME / "Work" / "mvc-omarchy-tv" / "nexartis-com" / "static"),
    ("ocmeco-org", HOME / "Work" / "mvc-omarchy-tv" / "ocmeco-org" / "static"),
    ("voyager-suite", HOME / "Work" / "auris-omarchy-voyager-suite" / "web" / "static" / "media"),
    ("bezz-prerolls", HOME / "Work" / "aimvc-omarchy" / "assets" / "preroll"),
    ("dj-squircle-skins", HOME / "Work" / "video-dj-studio" / "dj-squircle-studio" / "static" / "skins"),
]

EXCLUDED_DIR_FRAGMENTS = (
    ".git",
    "node_modules",
    "_hls-live",
    "scratch",
    "testdata",
    "testing",
    "omarchytv",  # Upstream third-party piermark/omarchytv reference footage
    "blender-skills",
    "h3-ncnn-vulkan",
)

EXCLUDED_NAME_PATTERNS = (
    re.compile(r"-work$", re.IGNORECASE),
    re.compile(r"^proof-ch-", re.IGNORECASE),
    re.compile(r"^shot-\d+-", re.IGNORECASE),
    re.compile(r"-base-motion$", re.IGNORECASE),
    re.compile(r"\.part$", re.IGNORECASE),
    re.compile(r"^hero-[1-6]$", re.IGNORECASE),
    re.compile(r"^tipjar-mov$", re.IGNORECASE),
)


def is_excluded_path(path: Path, root: Path) -> bool:
    rel_parts = path.relative_to(root).parts if path.is_relative_to(root) else path.parts
    for part in rel_parts[:-1]:
        low = part.lower()
        if low.startswith(".") or low.endswith("-work"):
            return True
        if any(frag in low for frag in EXCLUDED_DIR_FRAGMENTS):
            return True
    # Also check full path for upstream exclusions
    full_low = str(path).lower()
    if "/omarchytv/" in full_low or "/_hls-live/" in full_low:
        return True
    stem = path.stem
    if path.name.startswith("."):
        return True
    for pat in EXCLUDED_NAME_PATTERNS:
        if pat.search(stem):
            return True
    # Skip intermediate segments inside sets/.../assets/
    if "assets" in [p.lower() for p in rel_parts[:-1]] and "sets" in full_low:
        return True
    # Skip .webm duplicate when sibling .mp4 exists
    if path.suffix.lower() == ".webm" and path.with_suffix(".mp4").exists():
        return True
    return False


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def probe_video(path: Path) -> dict[str, Any]:
    cmd = [
        "ffprobe",
        "-v",
        "error",
        "-print_format",
        "json",
        "-show_format",
        "-show_streams",
        str(path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, timeout=15)
    if res.returncode != 0:
        return {}
    try:
        data = json.loads(res.stdout)
    except json.JSONDecodeError:
        return {}
    streams = data.get("streams", [])
    v = next((s for s in streams if s.get("codec_type") == "video"), None)
    a = next((s for s in streams if s.get("codec_type") == "audio"), None)
    fmt = data.get("format", {})
    dur = float(fmt.get("duration") or 0.0)
    return {
        "durationSec": round(dur, 2),
        "width": int(v.get("width") or 0) if v else 0,
        "height": int(v.get("height") or 0) if v else 0,
        "videoCodec": str(v.get("codec_name") or "") if v else "",
        "audioCodec": str(a.get("codec_name") or "") if a else "",
        "hasAudio": a is not None,
    }


def ensure_thumbnail(video_path: Path, sha12: str, duration_sec: float) -> str:
    THUMBS_DIR.mkdir(parents=True, exist_ok=True)
    thumb_path = THUMBS_DIR / f"{sha12}.jpg"
    if thumb_path.exists() and thumb_path.stat().st_size > 1024:
        return str(thumb_path)

    # Prefer existing sibling QA contact sheet or poster? No — extract clean single 16:9 frame at 22%
    seek = max(0.5, min(duration_sec * 0.22, max(0.5, duration_sec - 0.5))) if duration_sec > 1.5 else 0.0
    cmd = [
        "ffmpeg",
        "-y",
        "-ss",
        f"{seek:.2f}",
        "-i",
        str(video_path),
        "-frames:v",
        "1",
        "-vf",
        "scale=480:270:force_original_aspect_ratio=increase,crop=480:270",
        "-q:v",
        "4",
        str(thumb_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
    if res.returncode == 0 and thumb_path.exists():
        return str(thumb_path)
    return ""


def humanize_title(stem: str) -> str:
    cleaned = re.sub(r"[-_]+", " ", stem).strip()
    cleaned = re.sub(r"\s+\d{10,}$", "", cleaned)  # trim epoch suffix
    return cleaned.title() if cleaned.islower() else cleaned


def load_omarchy_media_sidecar(video_path: Path, actual_sha256: str) -> dict[str, Any] | None:
    """
    Loads `<render>.omarchy-media.json` (`omarchy.media-sidecar/v1`) and strictly
    verifies `asset.sha256 == actual_sha256` (failing closed on mismatch or malformed JSON).
    """
    candidates = [
        video_path.parent / f"{video_path.stem}.omarchy-media.json",
        video_path.parent / f"{video_path.name}.omarchy-media.json",
    ]
    expected_sha = actual_sha256.strip().lower()
    if not re.fullmatch(r"[a-f0-9]{64}", expected_sha):
        return None
    for cand in candidates:
        if not cand.exists() or not cand.is_file() or cand.is_symlink():
            continue
        try:
            data = json.loads(cand.read_text(encoding="utf-8"))
        except Exception:
            continue
        if not isinstance(data, dict):
            continue
        if data.get("schema") != "omarchy.media-sidecar/v1" or data.get("v") != 1:
            continue
        asset = data.get("asset")
        lineage = data.get("lineage")
        technical = data.get("technical")
        provenance = data.get("provenance")
        workflow = data.get("workflow")
        if not all(isinstance(x, dict) for x in (asset, lineage, technical, provenance, workflow)):
            continue
        sidecar_sha = str(asset.get("sha256") or "")
        if sidecar_sha != expected_sha:
            # Fail-closed: ignore stale or tampered sidecars on SHA-256 mismatch
            return None
        return data
    return None


@contextmanager
def registry_lock():
    VAULT_ROOT.mkdir(parents=True, exist_ok=True)
    fd = os.open(str(REGISTRY_LOCK_PATH), os.O_CREAT | os.O_RDWR | os.O_CLOEXEC, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        try:
            fcntl.flock(fd, fcntl.LOCK_UN)
        finally:
            os.close(fd)


def load_sidecar_meta(video_path: Path) -> dict[str, Any]:
    candidates = [
        video_path.parent / f"{video_path.stem}-work" / f"{video_path.stem}-render-receipt.json",
        video_path.parent / "render-receipt.json",
        video_path.parent / "manifest.json",
        video_path.parent / "receipt.json",
    ]
    for cand in candidates:
        if cand.exists() and cand.is_file():
            try:
                data = json.loads(cand.read_text(encoding="utf-8"))
                if isinstance(data, dict):
                    return data
            except Exception:
                continue
    return {}


def atomic_write_json(path: Path, payload: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=".vault-", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(payload, f, indent=2)
            f.write("\n")
        os.replace(tmp_name, path)
    except Exception:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise


def load_existing_registry() -> dict[str, dict[str, Any]]:
    if not REGISTRY_PATH.exists():
        return {}
    try:
        data = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
        by_sha: dict[str, dict[str, Any]] = {}
        for item in data.get("videos", []):
            sha = str(item.get("sha256") or "").strip().lower()
            if sha:
                by_sha[sha] = item
        return by_sha
    except Exception:
        return {}


def sync_vault(extra_roots: list[str] | None = None, no_default_roots: bool = False) -> dict[str, Any]:
    VAULT_ROOT.mkdir(parents=True, exist_ok=True)
    THUMBS_DIR.mkdir(parents=True, exist_ok=True)
    BY_PROJECT_DIR.mkdir(parents=True, exist_ok=True)

    existing_by_sha = load_existing_registry()

    roots: list[tuple[str, Path]] = [] if no_default_roots else list(SCAN_ROOTS)
    for raw in extra_roots or []:
        p = Path(raw).expanduser().resolve()
        if p.is_dir():
            roots.append((p.name, p))

    seen_realpaths: set[str] = set()
    by_sha: dict[str, dict[str, Any]] = {}

    for project, root in roots:
        if not root.exists() or not root.is_dir():
            continue
        for dirpath, dirnames, filenames in os.walk(root):
            # Prune excluded directories in place
            dirnames[:] = [
                d
                for d in sorted(dirnames)
                if not d.startswith(".")
                and not d.lower().endswith("-work")
                and not any(frag in d.lower() for frag in EXCLUDED_DIR_FRAGMENTS)
            ]
            for fn in sorted(filenames):
                p = Path(dirpath) / fn
                if p.suffix.lower() not in VIDEO_EXTS:
                    continue
                if is_excluded_path(p, root):
                    continue
                try:
                    real = p.resolve(strict=True)
                except OSError:
                    continue
                real_str = str(real)
                if real_str in seen_realpaths:
                    continue
                seen_realpaths.add(real_str)

                st = real.stat()
                if st.st_size < 16 * 1024:
                    continue

                sha = sha256_file(real)
                if sha in by_sha:
                    if real_str not in by_sha[sha]["duplicatePaths"]:
                        by_sha[sha]["duplicatePaths"].append(real_str)
                    continue

                prev = existing_by_sha.get(sha, {})
                sidecar_v1 = load_omarchy_media_sidecar(real, sha)
                sidecar = {} if sidecar_v1 is not None else load_sidecar_meta(real)

                # Reuse ffprobe metadata if file size & mtime unchanged
                mtime_iso = datetime.fromtimestamp(st.st_mtime, tz=timezone.utc).isoformat()
                if (
                    prev
                    and prev.get("sizeBytes") == st.st_size
                    and prev.get("durationSec", 0) > 0
                    and prev.get("width", 0) > 0
                ):
                    probe = {
                        "durationSec": prev["durationSec"],
                        "width": prev["width"],
                        "height": prev["height"],
                        "videoCodec": prev.get("videoCodec", ""),
                        "audioCodec": prev.get("audioCodec", ""),
                        "hasAudio": prev.get("hasAudio", True),
                    }
                else:
                    probe = probe_video(real)

                if probe.get("width", 0) == 0:
                    continue

                sha12 = sha[:12]
                thumb = ensure_thumbnail(real, sha12, float(probe.get("durationSec") or 0.0))

                # Build zero-byte hardlink (strictly inside ~/Media for omarchy-rocks confinement);
                # fall back to symlink only if cross-filesystem.
                proj_dir = BY_PROJECT_DIR / project
                proj_dir.mkdir(parents=True, exist_ok=True)
                link_path = proj_dir / real.name
                if link_path.is_symlink():
                    link_path.unlink(missing_ok=True)
                elif link_path.exists():
                    try:
                        if link_path.stat().st_ino != st.st_ino or link_path.stat().st_dev != st.st_dev:
                            link_path = proj_dir / f"{real.stem}-{sha12[:6]}{real.suffix}"
                    except OSError:
                        link_path.unlink(missing_ok=True)
                if not link_path.exists() and not link_path.is_symlink():
                    try:
                        os.link(real, link_path)
                    except OSError:
                        try:
                            link_path.symlink_to(real)
                        except OSError:
                            pass

                human_stem_title = humanize_title(real.stem)
                prev_title = str(prev.get("title") or "").strip()
                sc_asset = (sidecar_v1 or {}).get("asset", {})
                sc_lineage = (sidecar_v1 or {}).get("lineage", {})
                sc_tech = (sidecar_v1 or {}).get("technical", {})
                sc_prov = (sidecar_v1 or {}).get("provenance", {})
                sc_wf = (sidecar_v1 or {}).get("workflow", {})

                sc_title = str(sc_asset.get("title") or "").strip() if sidecar_v1 else ""
                custom_prev_title = prev_title if (prev_title and prev_title != human_stem_title) else ""
                title = (
                    sc_title
                    or custom_prev_title
                    or str(sidecar.get("title") or "").strip()
                    or human_stem_title
                )
                world_id = str(sidecar.get("worldId") or prev.get("worldId") or "").strip()
                ocme_status = str(prev.get("ocmeStatus") or (sc_prov.get("ocme_status") if sidecar_v1 else "") or "not_uploaded").strip()
                if ocme_status not in {"not_uploaded", "queued", "uploaded"}:
                    ocme_status = "not_uploaded"

                by_sha[sha] = {
                    "id": f"vault-{sha12}",
                    "sha256": sha,
                    "title": title,
                    "project": project,
                    "filePath": real_str,
                    "vaultPath": str(link_path) if link_path.exists() else real_str,
                    "symlinkPath": str(link_path),
                    "thumbnailPath": thumb,
                    "sizeBytes": st.st_size,
                    "mtimeEpoch": int(st.st_mtime),
                    "modifiedAt": mtime_iso,
                    "durationSec": probe.get("durationSec", 0.0),
                    "width": probe.get("width", 0),
                    "height": probe.get("height", 0),
                    "videoCodec": probe.get("videoCodec", ""),
                    "audioCodec": probe.get("audioCodec", ""),
                    "hasAudio": probe.get("hasAudio", False),
                    "worldId": world_id,
                    "ocmeStatus": ocme_status,
                    "ocmeContentDid": str(prev.get("ocmeContentDid") or (sc_prov.get("ocme_content_did") or "" if sidecar_v1 else "")),
                    "ocmeMediaDid": str(prev.get("ocmeMediaDid") or (sc_prov.get("ocme_media_did") or "" if sidecar_v1 else "")),
                    "ocmeSplitSheetDid": str(prev.get("ocmeSplitSheetDid") or (sc_prov.get("ocme_split_sheet_did") or "" if sidecar_v1 else "")),
                    "ocmeChannels": prev.get("ocmeChannels") or [],
                    "uploadedAt": str(prev.get("uploadedAt") or ""),
                    "notes": str(prev.get("notes") or ""),
                    "duplicatePaths": [],
                    "sidecarVerified": sidecar_v1 is not None,
                    "studioApp": str(sc_lineage.get("studio_app") or "") if sidecar_v1 else "",
                    "projectSlug": str(sc_lineage.get("project_slug") or project) if sidecar_v1 else project,
                    "takeGroupId": str(sc_lineage.get("take_group_id") or "") if sidecar_v1 else "",
                    "takeNumber": int(sc_lineage["take_number"]) if (sidecar_v1 and isinstance(sc_lineage.get("take_number"), int)) else 0,
                    "parentSha256": str(sc_lineage.get("parent_sha256") or "") if sidecar_v1 else "",
                    "cubicleThreadId": str(sc_lineage.get("cubicle_thread_id") or "") if sidecar_v1 else "",
                    "integratedLufs": sc_tech.get("integrated_lufs") if sidecar_v1 else None,
                    "truePeakDbtp": sc_tech.get("true_peak_dbtp") if sidecar_v1 else None,
                    "bpm": sc_tech.get("bpm") if sidecar_v1 else None,
                    "musicalKey": str(sc_tech.get("musical_key") or "") if sidecar_v1 else "",
                    "c2paPresent": bool(sc_prov.get("c2pa_present")) if sidecar_v1 else False,
                    "c2paManifestSha256": str(sc_prov.get("c2pa_manifest_sha256") or "") if sidecar_v1 else "",
                    "triageState": str(sc_wf.get("triage_state") or "") if sidecar_v1 else "",
                    "tags": sc_wf.get("tags") if (sidecar_v1 and isinstance(sc_wf.get("tags"), list)) else [],
                    "crateHints": sc_wf.get("crate_hints") if (sidecar_v1 and isinstance(sc_wf.get("crate_hints"), list)) else [],
                }

    # Acquire exclusive lock, re-read fresh existing registry to merge concurrent OCME status
    # updates from LocalVaultManager without clobbering, and atomically commit.
    with registry_lock():
        fresh_by_sha = load_existing_registry()
        for sha, entry in by_sha.items():
            fresh = fresh_by_sha.get(sha)
            if not fresh:
                continue
            fresh_status = str(fresh.get("ocmeStatus") or "").strip()
            if fresh_status in {"not_uploaded", "queued", "uploaded"}:
                entry["ocmeStatus"] = fresh_status
            for k in ("ocmeContentDid", "ocmeMediaDid", "ocmeSplitSheetDid", "uploadedAt", "notes", "worldId"):
                if str(fresh.get(k) or "").strip():
                    entry[k] = str(fresh.get(k))
            if fresh.get("ocmeChannels"):
                entry["ocmeChannels"] = fresh.get("ocmeChannels")

        # Sort newest first (mtimeEpoch desc, then project priority)
        videos = sorted(
            by_sha.values(),
            key=lambda v: (-int(v["mtimeEpoch"]), str(v["project"]), str(v["title"]).lower()),
        )

        uploaded_count = sum(1 for v in videos if v["ocmeStatus"] == "uploaded")
        queued_count = sum(1 for v in videos if v["ocmeStatus"] == "queued")
        pending_count = len(videos) - uploaded_count

        registry_payload = {
            "schema": "omarchy.local-video-vault/v1",
            "updatedAt": datetime.now(tz=timezone.utc).isoformat(),
            "vaultRoot": str(VAULT_ROOT),
            "totalVideos": len(videos),
            "uploadedCount": uploaded_count,
            "queuedCount": queued_count,
            "notUploadedCount": pending_count,
            "scanRoots": [{"project": proj, "path": str(p)} for proj, p in roots if p.exists()],
            "videos": videos,
        }
        atomic_write_json(REGISTRY_PATH, registry_payload)

        # Also emit an omarchy-rocks compatible manifest.json for legacy studio playlist sync
        manifest_payload = {
            "title": "Omarchy Consolidated Video Vault",
            "creator": "Tony Rose · Nexartis Local Studio",
            "series": "Omarchy Video Vault",
            "masters": [v["filePath"] for v in videos],
        }
        atomic_write_json(MANIFEST_PATH, manifest_payload)

    return registry_payload


def main() -> int:
    parser = argparse.ArgumentParser(description="Consolidate local project videos & track OCME upload status.")
    parser.add_argument("--extra-root", action="append", default=[], help="Additional directory to sweep")
    parser.add_argument("--no-default-roots", action="store_true", help="Scan only --extra-root paths")
    parser.add_argument("--json", action="store_true", help="Print full JSON summary")
    args = parser.parse_args()

    payload = sync_vault(args.extra_root, no_default_roots=bool(args.no_default_roots))
    if args.json:
        print(json.dumps(payload, indent=2))
    else:
        print(
            f"Omarchy Vault synced: {payload['totalVideos']} unique videos "
            f"({payload['notUploadedCount']} not uploaded to OCME, {payload['uploadedCount']} uploaded)"
        )
        print(f"Registry: {REGISTRY_PATH}")
        print("\nTop 10 newest videos:")
        for v in payload["videos"][:10]:
            print(
                f"  [{v['ocmeStatus']:<12}] {v['durationSec']:>5.1f}s {v['width']}x{v['height']} "
                f"| {v['project']:<28} | {v['title']}"
            )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
