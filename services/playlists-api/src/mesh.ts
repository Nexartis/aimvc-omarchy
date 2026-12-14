/**
 * OmarchyRocks Ecosystem Mesh Entitlement, X-Wing Prekey Directory & Blind Relay.
 *
 * Security invariants:
 * - Only Sentinel-authenticated users (identity derived strictly from Sentinel `/api/auth/validate`,
 *   NEVER raw client headers) with PoP-verified Ed25519 device keys can enroll mesh nodes.
 * - Mints short-lived (24h) Ed25519-signed `omarchy.mesh-lease/v1` capability tokens bound
 *   to the device's Ed25519 public key (`device_ed25519_pk_b64`).
 * - Blind relay accepts ONLY strict 5-key metadata-stripped `omarchy.relay-envelope/v1`
 *   payloads (`<= 64 KiB`, opaque `recipient_kid` with no `did:`, 7d max TTL).
 */

export const MESH_LEASE_SCHEMA_V1 = 'omarchy.mesh-lease/v1';
export const RELAY_ENVELOPE_SCHEMA_V1 = 'omarchy.relay-envelope/v1';
export const MAX_RELAY_ENVELOPE_BYTES = 64 * 1024;
export const DEFAULT_LEASE_TTL_SEC = 24 * 60 * 60;
export const MAX_ENVELOPE_TTL_SEC = 7 * 24 * 60 * 60;
export const POP_REPLAY_WINDOW_SEC = 300;
export const XWING_PUBLIC_KEY_BYTES = 1216;

const SHA256_HEX_RE = /^[a-f0-9]{64}$/;
const KID_RE = /^[A-Za-z0-9._:-]{4,128}$/;

// PKCS#8 DER prefix for a 32-byte raw Ed25519 private seed (RFC 8410)
const ED25519_PKCS8_PREFIX = new Uint8Array([
	0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20
]);

export interface MeshLeasePayloadV1 {
	schema: 'omarchy.mesh-lease/v1';
	jti: string;
	sub: string;
	email: string;
	device_kid: string;
	device_ed25519_pk_b64: string;
	xwing_pk_sha256: string;
	entitlements: string[];
	iat: number;
	exp: number;
}

export interface SignedMeshLeaseV1 {
	payload: MeshLeasePayloadV1;
	sig_ed25519_b64: string;
}

export interface MeshEnv {
	DB: D1Database;
	MESH_LEASE_SIGNING_SEED_B64?: string;
	MESH_LEASE_PUBLIC_KEY_B64?: string;
}

export interface VerifiedSentinelAuth {
	ok: true;
	userId: string;
	email: string;
	isSeedAdmin: boolean;
}

export type SentinelAuthCheck = () => Promise<
	VerifiedSentinelAuth | { ok: false; status: number; error: string; message: string }
>;

function bytesToHex(bytes: Uint8Array): string {
	return Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
}

export function base64Encode(bytes: Uint8Array): string {
	let bin = '';
	for (let i = 0; i < bytes.length; i++) {
		bin += String.fromCharCode(bytes[i]);
	}
	return btoa(bin);
}

export function base64Decode(raw: string): Uint8Array | null {
	try {
		const cleaned = raw.trim();
		if (!cleaned || /[^A-Za-z0-9+/=]/.test(cleaned)) return null;
		const bin = atob(cleaned);
		const out = new Uint8Array(bin.length);
		for (let i = 0; i < bin.length; i++) {
			out[i] = bin.charCodeAt(i);
		}
		return out;
	} catch {
		return null;
	}
}

export function base64UrlEncode(bytes: Uint8Array): string {
	return base64Encode(bytes).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

export function base64UrlDecode(raw: string): Uint8Array | null {
	const normalized = raw.replace(/-/g, '+').replace(/_/g, '/');
	const pad = normalized.length % 4 === 0 ? '' : '='.repeat(4 - (normalized.length % 4));
	return base64Decode(normalized + pad);
}

export function canonicalizeJson(value: unknown): string {
	if (value === null || typeof value !== 'object') {
		return JSON.stringify(value);
	}
	if (Array.isArray(value)) {
		return '[' + value.map((item) => canonicalizeJson(item)).join(',') + ']';
	}
	const rec = value as Record<string, unknown>;
	const keys = Object.keys(rec)
		.filter((k) => rec[k] !== undefined)
		.sort();
	return '{' + keys.map((k) => JSON.stringify(k) + ':' + canonicalizeJson(rec[k])).join(',') + '}';
}

export async function sha256HexBytes(data: Uint8Array | string): Promise<string> {
	const bytes = typeof data === 'string' ? new TextEncoder().encode(data) : data;
	const digest = await crypto.subtle.digest('SHA-256', bytes as BufferSource);
	return bytesToHex(new Uint8Array(digest));
}

export async function importEd25519PrivateFromSeed32(seed32: Uint8Array): Promise<CryptoKey> {
	if (seed32.length !== 32) {
		throw new Error('Ed25519 seed must be exactly 32 bytes');
	}
	const pkcs8 = new Uint8Array(ED25519_PKCS8_PREFIX.length + 32);
	pkcs8.set(ED25519_PKCS8_PREFIX, 0);
	pkcs8.set(seed32, ED25519_PKCS8_PREFIX.length);
	return crypto.subtle.importKey('pkcs8', pkcs8 as BufferSource, { name: 'Ed25519' }, false, ['sign']);
}

export async function verifyEd25519Raw(
	pubKey32: Uint8Array,
	message: Uint8Array,
	sig64: Uint8Array
): Promise<boolean> {
	if (pubKey32.length !== 32 || sig64.length !== 64) return false;
	try {
		const key = await crypto.subtle.importKey(
			'raw',
			pubKey32 as BufferSource,
			{ name: 'Ed25519' },
			false,
			['verify']
		);
		return await crypto.subtle.verify(
			{ name: 'Ed25519' },
			key,
			sig64 as BufferSource,
			message as BufferSource
		);
	} catch {
		return false;
	}
}

export async function signMeshLeaseV1(
	payload: MeshLeasePayloadV1,
	signingSeedB64: string
): Promise<{ signed: SignedMeshLeaseV1; leaseToken: string }> {
	const seed = base64Decode(signingSeedB64);
	if (!seed || seed.length !== 32) {
		throw new Error('MESH_LEASE_SIGNING_SEED_B64 must be a 32-byte base64 Ed25519 seed');
	}
	const privKey = await importEd25519PrivateFromSeed32(seed);
	const canonical = new TextEncoder().encode(canonicalizeJson(payload));
	const sig = new Uint8Array(
		await crypto.subtle.sign({ name: 'Ed25519' }, privKey, canonical as BufferSource)
	);
	const signed: SignedMeshLeaseV1 = {
		payload,
		sig_ed25519_b64: base64Encode(sig)
	};
	const leaseToken = base64UrlEncode(new TextEncoder().encode(JSON.stringify(signed)));
	return { signed, leaseToken };
}

export async function verifyMeshLeaseAndPop(opts: {
	leaseHeader: string | null;
	timestampHeader: string | null;
	deviceSigHeader: string | null;
	method: string;
	pathname: string;
	bodySha256Hex: string;
	issuerPubkeyB64: string | null | undefined;
	nowSec?: number;
}): Promise<{ ok: true; lease: MeshLeasePayloadV1 } | { ok: false; code: string; error: string }> {
	if (!opts.issuerPubkeyB64?.trim()) {
		return { ok: false, code: 'mesh_lease_unconfigured', error: 'Mesh lease verifier key missing.' };
	}
	if (!opts.leaseHeader?.trim() || !opts.timestampHeader?.trim() || !opts.deviceSigHeader?.trim()) {
		return { ok: false, code: 'mesh_lease_missing', error: 'Missing mesh lease or PoP headers.' };
	}
	const issuerPub = base64Decode(opts.issuerPubkeyB64);
	if (!issuerPub || issuerPub.length !== 32) {
		return { ok: false, code: 'mesh_lease_unconfigured', error: 'Invalid mesh lease verifier pubkey.' };
	}
	const raw = base64UrlDecode(opts.leaseHeader.trim());
	if (!raw) return { ok: false, code: 'mesh_lease_malformed', error: 'Invalid lease encoding.' };

	let parsed: SignedMeshLeaseV1;
	try {
		parsed = JSON.parse(new TextDecoder().decode(raw)) as SignedMeshLeaseV1;
	} catch {
		return { ok: false, code: 'mesh_lease_malformed', error: 'Invalid lease JSON.' };
	}

	const p = parsed?.payload;
	if (
		!p ||
		p.schema !== MESH_LEASE_SCHEMA_V1 ||
		typeof p.jti !== 'string' ||
		typeof p.sub !== 'string' ||
		typeof p.email !== 'string' ||
		typeof p.device_kid !== 'string' ||
		typeof p.device_ed25519_pk_b64 !== 'string' ||
		!Array.isArray(p.entitlements) ||
		!p.entitlements.includes('nexartis_mesh') ||
		typeof p.iat !== 'number' ||
		typeof p.exp !== 'number'
	) {
		return { ok: false, code: 'mesh_lease_invalid', error: 'Invalid mesh lease claims.' };
	}

	const nowSec = opts.nowSec ?? Math.floor(Date.now() / 1000);
	if (p.exp <= nowSec || p.iat > nowSec + 60) {
		return { ok: false, code: 'mesh_lease_expired', error: 'Mesh lease expired.' };
	}

	const leaseSig = base64Decode(parsed.sig_ed25519_b64 ?? '');
	if (!leaseSig || !(await verifyEd25519Raw(issuerPub, new TextEncoder().encode(canonicalizeJson(p)), leaseSig))) {
		return { ok: false, code: 'mesh_lease_bad_sig', error: 'Mesh lease signature invalid.' };
	}

	const ts = Number(opts.timestampHeader.trim());
	if (!Number.isInteger(ts) || Math.abs(nowSec - ts) > POP_REPLAY_WINDOW_SEC) {
		return { ok: false, code: 'pop_replay_window', error: 'PoP timestamp outside 300s window.' };
	}

	const devPub = base64Decode(p.device_ed25519_pk_b64);
	const devSig = base64Decode(opts.deviceSigHeader.trim());
	if (!devPub || !devSig) {
		return { ok: false, code: 'pop_bad_sig', error: 'Malformed device PoP signature.' };
	}
	const popMsg = new TextEncoder().encode(
		`${ts}.${opts.method.toUpperCase()}.${opts.pathname}.${opts.bodySha256Hex}`
	);
	if (!(await verifyEd25519Raw(devPub, popMsg, devSig))) {
		return { ok: false, code: 'pop_bad_sig', error: 'Device PoP signature invalid.' };
	}

	return { ok: true, lease: p };
}

export function isOpaqueRecipientKid(kid: string): boolean {
	if (!KID_RE.test(kid)) return false;
	const lower = kid.toLowerCase();
	return !lower.includes('did:') && !lower.includes('@');
}

/**
 * Validates strict metadata-stripped 5-key `omarchy.relay-envelope/v1` matching
 * `OmarchyKit::Crypto::RelayEnvelopeV1` (zero DIDs, thread IDs, or plaintext allowed),
 * enforces the strict 8-key `omarchy.sealed-box/v1` schema, and verifies
 * `wire_digest === sha256(canonicalizeJson(sealed_box))`.
 */
export async function validateRelayEnvelopeV1(
	rawText: string
): Promise<
	| { ok: true; recipientKid: string; wireDigest: string; canonicalEnvelopeJson: string }
	| { ok: false; code: string; error: string }
> {
	if (rawText.length === 0 || rawText.length > MAX_RELAY_ENVELOPE_BYTES) {
		return {
			ok: false,
			code: 'envelope_too_large',
			error: `Relay envelope must be 1..${MAX_RELAY_ENVELOPE_BYTES} bytes.`
		};
	}
	let obj: Record<string, unknown>;
	try {
		const parsed = JSON.parse(rawText);
		if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) {
			return { ok: false, code: 'invalid_envelope', error: 'Envelope must be a JSON object.' };
		}
		obj = parsed as Record<string, unknown>;
	} catch {
		return { ok: false, code: 'invalid_json', error: 'Envelope is not valid JSON.' };
	}

	const allowedKeys = new Set(['schema', 'v', 'recipient_kid', 'sealed_box', 'wire_digest']);
	const keys = Object.keys(obj);
	if (keys.length !== 5 || keys.some((k) => !allowedKeys.has(k))) {
		return {
			ok: false,
			code: 'metadata_leak_rejected',
			error: 'RelayEnvelopeV1 must contain strictly 5 keys: schema, v, recipient_kid, sealed_box, wire_digest.'
		};
	}

	if (obj.schema !== RELAY_ENVELOPE_SCHEMA_V1 || obj.v !== 1) {
		return { ok: false, code: 'invalid_schema', error: 'Expected omarchy.relay-envelope/v1 (v=1).' };
	}
	const recipientKid = typeof obj.recipient_kid === 'string' ? obj.recipient_kid.trim() : '';
	if (!isOpaqueRecipientKid(recipientKid)) {
		return {
			ok: false,
			code: 'invalid_recipient_kid',
			error: 'recipient_kid must be opaque (4..128 chars, no did: or email).'
		};
	}
	const wireDigest = typeof obj.wire_digest === 'string' ? obj.wire_digest.trim() : '';
	if (!SHA256_HEX_RE.test(wireDigest)) {
		return { ok: false, code: 'invalid_wire_digest', error: 'wire_digest must be 64-char lowercase hex.' };
	}
	const box = obj.sealed_box;
	if (!box || typeof box !== 'object' || Array.isArray(box)) {
		return { ok: false, code: 'invalid_sealed_box', error: 'sealed_box must be an object.' };
	}
	const boxObj = box as Record<string, unknown>;
	const allowedBoxKeys = new Set([
		'schema',
		'v',
		'suite',
		'recipient_kid',
		'kem_ct_b64',
		'nonce_b64',
		'ciphertext_b64',
		'tag_b64'
	]);
	const boxKeys = Object.keys(boxObj);
	if (boxKeys.length !== 8 || boxKeys.some((k) => !allowedBoxKeys.has(k))) {
		return {
			ok: false,
			code: 'sealed_box_metadata_rejected',
			error: 'sealed_box must contain strictly the 8 omarchy.sealed-box/v1 keys.'
		};
	}
	if (
		boxObj.schema !== 'omarchy.sealed-box/v1' ||
		boxObj.v !== 1 ||
		typeof boxObj.suite !== 'string' ||
		boxObj.suite.trim().length === 0 ||
		boxObj.recipient_kid !== recipientKid ||
		typeof boxObj.kem_ct_b64 !== 'string' ||
		boxObj.kem_ct_b64.length === 0 ||
		typeof boxObj.nonce_b64 !== 'string' ||
		boxObj.nonce_b64.length === 0 ||
		typeof boxObj.ciphertext_b64 !== 'string' ||
		boxObj.ciphertext_b64.length === 0 ||
		typeof boxObj.tag_b64 !== 'string' ||
		boxObj.tag_b64.length === 0
	) {
		return {
			ok: false,
			code: 'sealed_box_mismatch',
			error: 'sealed_box schema, fields, or recipient_kid mismatch.'
		};
	}

	const expectedDigest = await sha256HexBytes(canonicalizeJson(boxObj));
	if (wireDigest !== expectedDigest) {
		return {
			ok: false,
			code: 'wire_digest_mismatch',
			error: 'wire_digest must equal SHA-256 of canonical sealed_box.'
		};
	}

	return {
		ok: true,
		recipientKid,
		wireDigest,
		canonicalEnvelopeJson: JSON.stringify(obj)
	};
}

export async function handleMeshRoute(
	request: Request,
	path: string,
	env: MeshEnv,
	requireSentinel: SentinelAuthCheck,
	jsonResp: (payload: unknown, status?: number) => Response
): Promise<Response> {
	const nowSec = Math.floor(Date.now() / 1000);

	// 1. Register / refresh an enrolled OmarchyRocks ecosystem mesh node (Sentinel + Device PoP)
	if (request.method === 'POST' && path === '/v1/mesh/register-node') {
		const auth = await requireSentinel();
		if (!auth.ok) return jsonResp({ ok: false, error: auth.error, message: auth.message }, auth.status);
		if (auth.isSeedAdmin) {
			return jsonResp({ ok: false, error: 'user_session_required' }, 403);
		}
		if (!env.MESH_LEASE_SIGNING_SEED_B64 || !env.MESH_LEASE_PUBLIC_KEY_B64) {
			return jsonResp({ ok: false, error: 'mesh_lease_signer_unconfigured' }, 503);
		}

		const rawText = await request.text();
		if (rawText.length > 32 * 1024) return jsonResp({ ok: false, error: 'payload_too_large' }, 413);
		let body: Record<string, unknown>;
		try {
			body = JSON.parse(rawText || '{}') as Record<string, unknown>;
		} catch {
			return jsonResp({ ok: false, error: 'invalid_json' }, 400);
		}

		const deviceKid = typeof body.deviceKid === 'string' ? body.deviceKid.trim() : '';
		const deviceLabel = typeof body.deviceLabel === 'string' ? body.deviceLabel.trim().slice(0, 80) : '';
		const platform = typeof body.platform === 'string' ? body.platform.trim().slice(0, 32) : 'linux';
		const deviceEd25519PkB64 =
			typeof body.deviceEd25519PkB64 === 'string' ? body.deviceEd25519PkB64.trim() : '';
		const xwingSpkKid = typeof body.xwingSpkKid === 'string' ? body.xwingSpkKid.trim() : '';
		const xwingSpkPub1216B64 =
			typeof body.xwingSpkPub1216B64 === 'string' ? body.xwingSpkPub1216B64.trim() : '';
		const popTimestamp = Number(body.popTimestamp);
		const popSigB64 = typeof body.popSigEd25519B64 === 'string' ? body.popSigEd25519B64.trim() : '';

		const devPub = base64Decode(deviceEd25519PkB64);
		const xwingPub = base64Decode(xwingSpkPub1216B64);
		const popSig = base64Decode(popSigB64);
		if (
			!isOpaqueRecipientKid(deviceKid) ||
			!isOpaqueRecipientKid(xwingSpkKid) ||
			!devPub ||
			devPub.length !== 32 ||
			!xwingPub ||
			xwingPub.length !== XWING_PUBLIC_KEY_BYTES ||
			!popSig ||
			popSig.length !== 64 ||
			!Number.isInteger(popTimestamp) ||
			Math.abs(nowSec - popTimestamp) > POP_REPLAY_WINDOW_SEC
		) {
			return jsonResp({ ok: false, error: 'invalid_node_registration' }, 400);
		}

		const xwingPkSha256 = await sha256HexBytes(xwingPub);
		const popMsg = new TextEncoder().encode(
			`${popTimestamp}.REGISTER.${auth.userId}.${deviceKid}.${xwingPkSha256}`
		);
		if (!(await verifyEd25519Raw(devPub, popMsg, popSig))) {
			return jsonResp({ ok: false, error: 'device_pop_invalid' }, 401);
		}

		// Prevent cross-user or cross-column hijacking of device_kid OR xwing_spk_kid,
		// and prevent silently diverging device_ed25519_pk_b64 on an existing device_kid.
		const conflicts = await env.DB.prepare(
			`SELECT device_kid, xwing_spk_kid, user_id, status, device_ed25519_pk_b64
			 FROM ecosystem_mesh_nodes
			 WHERE device_kid IN (?1, ?2) OR xwing_spk_kid IN (?1, ?2)`
		)
			.bind(deviceKid, xwingSpkKid)
			.all<{
				device_kid: string;
				xwing_spk_kid: string;
				user_id: string;
				status: string;
				device_ed25519_pk_b64: string;
			}>();

		for (const row of conflicts.results ?? []) {
			if (row.user_id !== auth.userId) {
				return jsonResp({ ok: false, error: 'kid_conflict' }, 409);
			}
			if (row.device_kid === deviceKid) {
				if (row.status === 'revoked') {
					return jsonResp({ ok: false, error: 'device_revoked' }, 403);
				}
				if (row.device_ed25519_pk_b64 !== deviceEd25519PkB64) {
					return jsonResp({ ok: false, error: 'device_key_mismatch' }, 409);
				}
			} else {
				// Another device belonging to the same user already owns this kid/spk_kid
				return jsonResp({ ok: false, error: 'kid_conflict' }, 409);
			}
		}

		await env.DB.prepare(
			`INSERT INTO ecosystem_mesh_nodes (
				device_kid, user_id, email, device_label, platform,
				device_ed25519_pk_b64, xwing_spk_kid, xwing_spk_pub1216_b64,
				status, revoked_at, last_seen_at, created_at
			) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, 'active', NULL, ?9, ?9)
			ON CONFLICT(device_kid) DO UPDATE SET
				device_label = excluded.device_label,
				platform = excluded.platform,
				xwing_spk_kid = excluded.xwing_spk_kid,
				xwing_spk_pub1216_b64 = excluded.xwing_spk_pub1216_b64,
				last_seen_at = excluded.last_seen_at`
		)
			.bind(
				deviceKid,
				auth.userId,
				auth.email,
				deviceLabel,
				platform,
				deviceEd25519PkB64,
				xwingSpkKid,
				xwingSpkPub1216B64,
				nowSec
			)
			.run();

		const leasePayload: MeshLeasePayloadV1 = {
			schema: MESH_LEASE_SCHEMA_V1,
			jti: `ml_${crypto.randomUUID()}`,
			sub: auth.userId,
			email: auth.email,
			device_kid: deviceKid,
			device_ed25519_pk_b64: deviceEd25519PkB64,
			xwing_pk_sha256: xwingPkSha256,
			entitlements: ['nexartis_mesh', 'vault_transfer'],
			iat: nowSec,
			exp: nowSec + DEFAULT_LEASE_TTL_SEC
		};
		const { signed, leaseToken } = await signMeshLeaseV1(
			leasePayload,
			env.MESH_LEASE_SIGNING_SEED_B64
		);

		return jsonResp({
			ok: true,
			deviceKid,
			lease: signed,
			leaseToken,
			leasePublicKeyB64: env.MESH_LEASE_PUBLIC_KEY_B64,
			expiresAt: new Date(leasePayload.exp * 1000).toISOString()
		});
	}

	// 2. List caller's own enrolled active devices (for multi-device DEK wrapping)
	if (request.method === 'GET' && path === '/v1/mesh/nodes') {
		const auth = await requireSentinel();
		if (!auth.ok) return jsonResp({ ok: false, error: auth.error, message: auth.message }, auth.status);

		const rows = await env.DB.prepare(
			`SELECT device_kid, device_label, platform, device_ed25519_pk_b64,
			        xwing_spk_kid, xwing_spk_pub1216_b64, last_seen_at, created_at
			 FROM ecosystem_mesh_nodes
			 WHERE user_id = ?1 AND status = 'active'
			 ORDER BY last_seen_at DESC`
		)
			.bind(auth.userId)
			.all();

		return jsonResp({ ok: true, nodes: rows.results ?? [] });
	}

	// 3. Revoke an enrolled device immediately
	if (request.method === 'POST' && path === '/v1/mesh/revoke-node') {
		const auth = await requireSentinel();
		if (!auth.ok) return jsonResp({ ok: false, error: auth.error, message: auth.message }, auth.status);
		const body = (await request.json().catch(() => ({}))) as { deviceKid?: string; jti?: string };
		const deviceKid = typeof body.deviceKid === 'string' ? body.deviceKid.trim() : '';
		if (!isOpaqueRecipientKid(deviceKid)) {
			return jsonResp({ ok: false, error: 'invalid_device_kid' }, 400);
		}
		const res = await env.DB.prepare(
			`UPDATE ecosystem_mesh_nodes
			 SET status = 'revoked', revoked_at = ?3
			 WHERE device_kid = ?1 AND user_id = ?2`
		)
			.bind(deviceKid, auth.userId, nowSec)
			.run();
		if ((res.meta?.changes ?? 0) === 0) {
			return jsonResp({ ok: false, error: 'node_not_found' }, 404);
		}
		const jti = typeof body.jti === 'string' && body.jti.trim() ? body.jti.trim() : `dev_${deviceKid}`;
		await env.DB.prepare(
			'INSERT OR REPLACE INTO mesh_lease_revocations (jti, device_kid, revoked_at) VALUES (?1, ?2, ?3)'
		)
			.bind(jti, deviceKid, nowSec)
			.run();
		return jsonResp({ ok: true, deviceKid, status: 'revoked' });
	}

	// 4. Compact revocation delta list
	if (request.method === 'GET' && path === '/v1/mesh/revocations') {
		const rows = await env.DB.prepare(
			'SELECT jti, device_kid, revoked_at FROM mesh_lease_revocations ORDER BY revoked_at DESC LIMIT 500'
		).all();
		return jsonResp({ ok: true, revocations: rows.results ?? [] });
	}

	// All remaining /v1/mesh/* relay & prekey endpoints require an active non-revoked mesh lease + PoP!
	const rawBody = request.method === 'GET' ? '' : await request.text();
	const bodyHash = await sha256HexBytes(rawBody);
	const leaseAuth = await verifyMeshLeaseAndPop({
		leaseHeader: request.headers.get('X-Omarchy-Mesh-Lease'),
		timestampHeader: request.headers.get('X-Omarchy-Timestamp'),
		deviceSigHeader: request.headers.get('X-Omarchy-Device-Sig'),
		method: request.method,
		pathname: path,
		bodySha256Hex: bodyHash,
		issuerPubkeyB64: env.MESH_LEASE_PUBLIC_KEY_B64,
		nowSec
	});
	if (!leaseAuth.ok) {
		return jsonResp({ ok: false, error: leaseAuth.code, message: leaseAuth.error }, 401);
	}

	// Verify caller's device is still active AND lease jti has not been revoked
	const callerNode = await env.DB.prepare(
		`SELECT device_kid, xwing_spk_kid, status FROM ecosystem_mesh_nodes WHERE device_kid = ?1`
	)
		.bind(leaseAuth.lease.device_kid)
		.first<{ device_kid: string; xwing_spk_kid: string; status: string }>();
	if (!callerNode || callerNode.status !== 'active') {
		return jsonResp({ ok: false, error: 'device_revoked' }, 403);
	}
	const revokedLease = await env.DB.prepare(
		`SELECT jti FROM mesh_lease_revocations WHERE jti = ?1 LIMIT 1`
	)
		.bind(leaseAuth.lease.jti)
		.first<{ jti: string }>();
	if (revokedLease) {
		return jsonResp({ ok: false, error: 'lease_revoked' }, 403);
	}

	// 5. Lookup peer X-Wing prekey by opaque kid
	if (request.method === 'GET' && path.startsWith('/v1/mesh/prekeys/')) {
		const targetKid = decodeURIComponent(path.slice('/v1/mesh/prekeys/'.length)).trim();
		if (!isOpaqueRecipientKid(targetKid)) {
			return jsonResp({ ok: false, error: 'invalid_kid' }, 400);
		}
		const peer = await env.DB.prepare(
			`SELECT device_kid, xwing_spk_kid, xwing_spk_pub1216_b64, device_ed25519_pk_b64, platform
			 FROM ecosystem_mesh_nodes
			 WHERE (device_kid = ?1 OR xwing_spk_kid = ?1) AND status = 'active'
			 LIMIT 1`
		)
			.bind(targetKid)
			.first();
		if (!peer) return jsonResp({ ok: false, error: 'prekey_not_found' }, 404);
		return jsonResp({ ok: true, prekey: peer });
	}

	// 6. Blind relay POST strict 5-key RelayEnvelopeV1 (<= 64 KiB, zero plaintext)
	if (request.method === 'POST' && path === '/v1/mesh/envelopes') {
		const check = await validateRelayEnvelopeV1(rawBody);
		if (!check.ok) {
			return jsonResp({ ok: false, error: check.code, message: check.error }, 400);
		}
		const expiresAt = nowSec + MAX_ENVELOPE_TTL_SEC;
		const existingEnv = await env.DB.prepare(
			`SELECT wire_digest FROM mesh_relay_envelopes WHERE recipient_kid = ?1 AND wire_digest = ?2 LIMIT 1`
		)
			.bind(check.recipientKid, check.wireDigest)
			.first<{ wire_digest: string }>();
		if (existingEnv) {
			return jsonResp({ ok: false, error: 'duplicate_wire_digest' }, 409);
		}
		await env.DB.prepare(
			`INSERT INTO mesh_relay_envelopes
			 (wire_digest, recipient_kid, envelope_json, expires_at, acked_at, created_at)
			 VALUES (?1, ?2, ?3, ?4, NULL, ?5)`
		)
			.bind(check.wireDigest, check.recipientKid, check.canonicalEnvelopeJson, expiresAt, nowSec)
			.run();
		return jsonResp(
			{
				ok: true,
				wireDigest: check.wireDigest,
				recipientKid: check.recipientKid,
				expiresAt: new Date(expiresAt * 1000).toISOString()
			},
			201
		);
	}

	// 7. Blind relay GET pending envelopes addressed to caller's active device/SPK kid
	if (request.method === 'GET' && path === '/v1/mesh/envelopes') {
		const rows = await env.DB.prepare(
			`SELECT wire_digest, recipient_kid, envelope_json, expires_at, created_at
			 FROM mesh_relay_envelopes
			 WHERE (recipient_kid = ?1 OR recipient_kid = ?2)
			   AND acked_at IS NULL
			   AND expires_at > ?3
			 ORDER BY created_at ASC
			 LIMIT 50`
		)
			.bind(callerNode.xwing_spk_kid, callerNode.device_kid, nowSec)
			.all<{
				wire_digest: string;
				recipient_kid: string;
				envelope_json: string;
				expires_at: number;
				created_at: number;
			}>();

		return jsonResp({
			ok: true,
			envelopes: (rows.results ?? []).map((r) => ({
				wireDigest: r.wire_digest,
				recipientKid: r.recipient_kid,
				envelope: JSON.parse(r.envelope_json),
				expiresAt: new Date(r.expires_at * 1000).toISOString(),
				createdAt: new Date(r.created_at * 1000).toISOString()
			}))
		});
	}

	// 8. Blind relay ACK envelope (deletes/marks acknowledged for caller's own recipient kid)
	if (request.method === 'POST' && path.startsWith('/v1/mesh/envelopes/') && path.endsWith('/ack')) {
		const wireDigest = path.slice('/v1/mesh/envelopes/'.length, -'/ack'.length).trim();
		if (!SHA256_HEX_RE.test(wireDigest)) {
			return jsonResp({ ok: false, error: 'invalid_wire_digest' }, 400);
		}
		await env.DB.prepare(
			`UPDATE mesh_relay_envelopes
			 SET acked_at = ?4
			 WHERE wire_digest = ?1 AND (recipient_kid = ?2 OR recipient_kid = ?3)`
		)
			.bind(wireDigest, callerNode.xwing_spk_kid, callerNode.device_kid, nowSec)
			.run();
		return jsonResp({ ok: true, wireDigest, acked: true });
	}

	return jsonResp({ ok: false, error: 'not_found' }, 404);
}
