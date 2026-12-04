-- AIMVC Community Playlist Hub D1 Schema
-- Supports public sharing, FTS5 full-text search, Bezz content monitoring feeds,
-- SHA-256 deduplication, and lightweight abuse rate limiting.

CREATE TABLE IF NOT EXISTS playlists (
  id TEXT PRIMARY KEY,
  slug TEXT NOT NULL UNIQUE,
  title TEXT NOT NULL,
  description TEXT NOT NULL DEFAULT '',
  author_handle TEXT NOT NULL DEFAULT 'anonymous',
  author_verified INTEGER NOT NULL DEFAULT 0,
  tags_json TEXT NOT NULL DEFAULT '[]',
  source_domains_json TEXT NOT NULL DEFAULT '[]',
  items_json TEXT NOT NULL,
  track_count INTEGER NOT NULL DEFAULT 0,
  total_duration_sec INTEGER NOT NULL DEFAULT 0,
  cover_url TEXT NOT NULL DEFAULT '',
  content_hash TEXT NOT NULL UNIQUE,
  share_uri TEXT NOT NULL DEFAULT '',
  imports_count INTEGER NOT NULL DEFAULT 0,
  upvotes_count INTEGER NOT NULL DEFAULT 0,
  featured INTEGER NOT NULL DEFAULT 0,
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_playlists_created_at ON playlists (created_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_updated_at ON playlists (updated_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_popular ON playlists (upvotes_count DESC, imports_count DESC, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_imports ON playlists (imports_count DESC, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_featured ON playlists (featured DESC, created_at DESC);

-- Full-text search index across title, description, tags, author, and track titles
CREATE VIRTUAL TABLE IF NOT EXISTS playlists_fts USING fts5(
  playlist_id UNINDEXED,
  title,
  description,
  tags_text,
  author_handle,
  track_titles_text,
  tokenize = 'porter unicode61'
);

-- Deduplicated upvotes per playlist + salted IP hash
CREATE TABLE IF NOT EXISTS playlist_upvotes (
  playlist_id TEXT NOT NULL,
  voter_hash TEXT NOT NULL,
  created_at TEXT NOT NULL,
  PRIMARY KEY (playlist_id, voter_hash)
);

-- Sliding-window rate limit buckets (hour granularity)
CREATE TABLE IF NOT EXISTS rate_limits (
  bucket_key TEXT PRIMARY KEY,
  count INTEGER NOT NULL DEFAULT 0,
  expires_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_rate_limits_expires ON rate_limits (expires_at);
