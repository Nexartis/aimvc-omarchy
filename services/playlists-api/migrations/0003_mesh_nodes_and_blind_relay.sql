-- Enrolled OmarchyRocks ecosystem mesh nodes, capability lease revocations,
-- and blind RelayEnvelopeV1 mailbox (<= 64 KiB, zero plaintext, zero DIDs).

CREATE TABLE IF NOT EXISTS ecosystem_mesh_nodes (
	device_kid TEXT PRIMARY KEY NOT NULL,
	user_id TEXT NOT NULL,
	email TEXT NOT NULL,
	device_label TEXT NOT NULL DEFAULT '',
	platform TEXT NOT NULL DEFAULT 'linux',
	device_ed25519_pk_b64 TEXT NOT NULL,
	xwing_spk_kid TEXT NOT NULL,
	xwing_spk_pub1216_b64 TEXT NOT NULL,
	status TEXT NOT NULL DEFAULT 'active',
	revoked_at INTEGER,
	last_seen_at INTEGER NOT NULL,
	created_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_ecosystem_mesh_nodes_user ON ecosystem_mesh_nodes(user_id, status);
CREATE UNIQUE INDEX IF NOT EXISTS idx_ecosystem_mesh_nodes_spk_unique ON ecosystem_mesh_nodes(xwing_spk_kid);
CREATE INDEX IF NOT EXISTS idx_ecosystem_mesh_nodes_spk ON ecosystem_mesh_nodes(xwing_spk_kid, status);

CREATE TABLE IF NOT EXISTS mesh_lease_revocations (
	jti TEXT PRIMARY KEY NOT NULL,
	device_kid TEXT NOT NULL,
	revoked_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_mesh_lease_revocations_device ON mesh_lease_revocations(device_kid, revoked_at);

CREATE TABLE IF NOT EXISTS mesh_relay_envelopes (
	wire_digest TEXT NOT NULL,
	recipient_kid TEXT NOT NULL,
	envelope_json TEXT NOT NULL,
	expires_at INTEGER NOT NULL,
	acked_at INTEGER,
	created_at INTEGER NOT NULL,
	PRIMARY KEY (recipient_kid, wire_digest)
);

CREATE INDEX IF NOT EXISTS idx_mesh_relay_envelopes_recipient ON mesh_relay_envelopes(recipient_kid, acked_at, expires_at);
CREATE INDEX IF NOT EXISTS idx_mesh_relay_envelopes_expires ON mesh_relay_envelopes(expires_at);
