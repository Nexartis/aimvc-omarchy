-- AIMVC Community Playlist Hub D1 Migration 0002
-- Adds rich playlist metadata, curated featured ranking, 1-5 star ratings,
-- community comments, and Sentinel/enrolled-machine authorship provenance.

ALTER TABLE playlists ADD COLUMN subtitle TEXT NOT NULL DEFAULT '';
ALTER TABLE playlists ADD COLUMN genre TEXT NOT NULL DEFAULT '';
ALTER TABLE playlists ADD COLUMN mood TEXT NOT NULL DEFAULT '';
ALTER TABLE playlists ADD COLUMN language TEXT NOT NULL DEFAULT 'en';
ALTER TABLE playlists ADD COLUMN curator_note TEXT NOT NULL DEFAULT '';
ALTER TABLE playlists ADD COLUMN featured_rank INTEGER NOT NULL DEFAULT 0;
ALTER TABLE playlists ADD COLUMN rating_avg REAL NOT NULL DEFAULT 0;
ALTER TABLE playlists ADD COLUMN rating_count INTEGER NOT NULL DEFAULT 0;
ALTER TABLE playlists ADD COLUMN comment_count INTEGER NOT NULL DEFAULT 0;
ALTER TABLE playlists ADD COLUMN author_did TEXT NOT NULL DEFAULT '';
ALTER TABLE playlists ADD COLUMN author_device_id TEXT NOT NULL DEFAULT '';

CREATE INDEX IF NOT EXISTS idx_playlists_featured_rank
  ON playlists (featured DESC, featured_rank ASC, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_rating
  ON playlists (rating_avg DESC, rating_count DESC, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_playlists_genre
  ON playlists (genre, created_at DESC);

-- Rebuild FTS5 index to cover rich metadata (subtitle, genre, mood, curator_note)
DROP TABLE IF EXISTS playlists_fts;
CREATE VIRTUAL TABLE playlists_fts USING fts5(
  playlist_id UNINDEXED,
  title,
  subtitle,
  description,
  genre,
  mood,
  curator_note,
  tags_text,
  author_handle,
  track_titles_text,
  tokenize = 'porter unicode61'
);

-- 1-5 star ratings keyed by authorized identity hash (idempotent upsert per user)
CREATE TABLE IF NOT EXISTS playlist_ratings (
  playlist_id TEXT NOT NULL,
  rater_key TEXT NOT NULL,
  rater_handle TEXT NOT NULL DEFAULT '',
  rater_did TEXT NOT NULL DEFAULT '',
  score INTEGER NOT NULL CHECK (score >= 1 AND score <= 5),
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL,
  PRIMARY KEY (playlist_id, rater_key)
);
CREATE INDEX IF NOT EXISTS idx_playlist_ratings_playlist ON playlist_ratings (playlist_id);

-- Community comments authored by enrolled machines / Sentinel-verified members
CREATE TABLE IF NOT EXISTS playlist_comments (
  id TEXT PRIMARY KEY,
  playlist_id TEXT NOT NULL,
  author_handle TEXT NOT NULL,
  author_did TEXT NOT NULL DEFAULT '',
  author_device_id TEXT NOT NULL DEFAULT '',
  author_verified INTEGER NOT NULL DEFAULT 1,
  body TEXT NOT NULL,
  created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_playlist_comments_playlist
  ON playlist_comments (playlist_id, created_at DESC);
