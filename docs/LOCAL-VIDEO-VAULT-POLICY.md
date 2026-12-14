# Omarchy Local Video Vault & OCME Upload-Tracking Policy

## Canonical Source of Truth
- **Consolidated Vault Root:** `/home/tony/Media/omarchy-vault/`
- **OCME Upload Registry:** `/home/tony/Media/omarchy-vault/vault-registry.json` (`schema: omarchy.local-video-vault/v1`)
- **Non-Duplicating Symlink Tree:** `/home/tony/Media/omarchy-vault/by-project/<project>/`
- **Poster Thumbnails:** `/home/tony/Media/omarchy-vault/thumbs/<sha12>.jpg`
- **Sync Command:** `omarchy-vault-sync` (`/home/tony/.local/bin/omarchy-vault-sync` → `/home/tony/Work/mvc-omarchy-tv/aimvc-omarchy/scripts/omarchy-vault-sync.py`)

## Mandatory Studio & Agent Policy
1. **Never scatter orphan renders:** Every finished studio/promo/set render (`dj-squircle-studio`, `open-creator-studio`, `showrunner-media-studio`, or manual renders) MUST land under an approved vault root (`/home/tony/Media/djsquircle/renders/`, `/home/tony/Media/djsquircle/sets/`, `/home/tony/Videos/`, or a registered project static folder) and trigger `omarchy-vault-sync` at the end of the pipeline.
2. **SHA-256 Identity & OCME Status Continuity:** Videos are tracked by content `sha256` in `vault-registry.json` (`ocmeStatus: "not_uploaded" | "queued" | "uploaded"`, plus `ocmeContentDid`, `ocmeMediaDid`, `ocmeSplitSheetDid`, `ocmeChannels`, `uploadedAt`). Re-running `omarchy-vault-sync` deduplicates identical copies across repos and NEVER overwrites existing OCME upload records.
3. **Automatic Live Sync into Omarchy Rocks:** `omarchy-rocks` watches `vault-registry.json` with `QFileSystemWatcher`. Whenever a new video finishes rendering, it appears automatically at the top of the **Vault** tab (newest first) with a `NOT ON OCME` badge, 1-click **Play**, 1-click **Upload to OCME**, and automatic transition to **`ON OCME ✓`** when `CreatorUploadManager` completes an upload or detects an existing OCME duplicate DID.
4. **Hard Exclusions:** Upstream third-party reference footage (`omarchytv/docs/media/`), test fixtures (`testdata/`), `*-work/` scratch intermediates, `proof-ch-*` burn-in takes, and template `hero-1..6.mp4` / `tipjar-mov.mp4` loops are excluded automatically so the Vault stays 100% clean, finished, author-owned media.
