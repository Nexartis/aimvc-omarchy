import assert from 'node:assert/strict';
import test from 'node:test';
import {
	base64Encode,
	canonicalizeJson,
	isOpaqueRecipientKid,
	MAX_RELAY_ENVELOPE_BYTES,
	MESH_LEASE_SCHEMA_V1,
	RELAY_ENVELOPE_SCHEMA_V1,
	sha256HexBytes,
	signMeshLeaseV1,
	validateRelayEnvelopeV1,
	verifyMeshLeaseAndPop
} from '../src/mesh.ts';

async function makeEd25519SeedAndPub() {
	const seed32 = crypto.getRandomValues(new Uint8Array(32));
	const pkcs8Prefix = new Uint8Array([
		0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20
	]);
	const pkcs8 = new Uint8Array(pkcs8Prefix.length + 32);
	pkcs8.set(pkcs8Prefix, 0);
	pkcs8.set(seed32, pkcs8Prefix.length);
	const privKey = await crypto.subtle.importKey('pkcs8', pkcs8, { name: 'Ed25519' }, true, ['sign']);
	const jwk = await crypto.subtle.exportKey('jwk', privKey);
	const pubRaw = Buffer.from(jwk.x, 'base64url');
	return {
		seedB64: base64Encode(seed32),
		pubB64: base64Encode(new Uint8Array(pubRaw)),
		privKey
	};
}

test('signMeshLeaseV1 + verifyMeshLeaseAndPop enforces Ed25519 signature, PoP, and replay window', async () => {
	const issuer = await makeEd25519SeedAndPub();
	const device = await makeEd25519SeedAndPub();
	const nowSec = 1_800_000_000;

	const payload = {
		schema: MESH_LEASE_SCHEMA_V1,
		jti: 'ml_test_01',
		sub: 'usr_tony',
		email: 'tony@nexartis.com',
		device_kid: 'dev_omarchy_01',
		device_ed25519_pk_b64: device.pubB64,
		xwing_pk_sha256: 'b'.repeat(64),
		entitlements: ['nexartis_mesh', 'vault_transfer'],
		iat: nowSec - 5,
		exp: nowSec + 3600
	};
	const { leaseToken } = await signMeshLeaseV1(payload, issuer.seedB64);

	const pathname = '/v1/mesh/envelopes';
	const bodyHash = await sha256HexBytes('');
	const popMsg = new TextEncoder().encode(`${nowSec}.GET.${pathname}.${bodyHash}`);
	const popSig = new Uint8Array(await crypto.subtle.sign({ name: 'Ed25519' }, device.privKey, popMsg));

	const ok = await verifyMeshLeaseAndPop({
		leaseHeader: leaseToken,
		timestampHeader: String(nowSec),
		deviceSigHeader: base64Encode(popSig),
		method: 'GET',
		pathname,
		bodySha256Hex: bodyHash,
		issuerPubkeyB64: issuer.pubB64,
		nowSec
	});
	assert.equal(ok.ok, true);

	// Wrong issuer key fails closed
	const wrongIssuer = await makeEd25519SeedAndPub();
	const badIssuer = await verifyMeshLeaseAndPop({
		leaseHeader: leaseToken,
		timestampHeader: String(nowSec),
		deviceSigHeader: base64Encode(popSig),
		method: 'GET',
		pathname,
		bodySha256Hex: bodyHash,
		issuerPubkeyB64: wrongIssuer.pubB64,
		nowSec
	});
	assert.equal(badIssuer.ok, false);
	assert.equal(badIssuer.code, 'mesh_lease_bad_sig');

	// Expired lease fails closed
	const expired = await verifyMeshLeaseAndPop({
		leaseHeader: leaseToken,
		timestampHeader: String(nowSec + 4000),
		deviceSigHeader: base64Encode(popSig),
		method: 'GET',
		pathname,
		bodySha256Hex: bodyHash,
		issuerPubkeyB64: issuer.pubB64,
		nowSec: nowSec + 4000
	});
	assert.equal(expired.ok, false);
	assert.equal(expired.code, 'mesh_lease_expired');
});

test('validateRelayEnvelopeV1 enforces strict 5-key envelope, 8-key sealed_box, wire_digest, and <=64 KiB cap', async () => {
	const box = {
		schema: 'omarchy.sealed-box/v1',
		v: 1,
		suite: 'xwing-hkdf-sha256-aes256gcm',
		recipient_kid: 'spk-1',
		kem_ct_b64: 'AA==',
		nonce_b64: 'BB==',
		ciphertext_b64: 'CC==',
		tag_b64: 'DD=='
	};
	const wireDigest = await sha256HexBytes(canonicalizeJson(box));
	const valid = {
		schema: RELAY_ENVELOPE_SCHEMA_V1,
		v: 1,
		recipient_kid: 'spk-1',
		sealed_box: box,
		wire_digest: wireDigest
	};
	const ok = await validateRelayEnvelopeV1(JSON.stringify(valid));
	assert.equal(ok.ok, true);

	// Forged wire_digest rejected
	const forgedDigest = await validateRelayEnvelopeV1(JSON.stringify({ ...valid, wire_digest: 'c'.repeat(64) }));
	assert.equal(forgedDigest.ok, false);
	assert.equal(forgedDigest.code, 'wire_digest_mismatch');

	// Smuggled metadata key inside sealed_box rejected
	const smuggledBox = { ...box, sender_did: 'did:key:smuggle' };
	const smuggled = await validateRelayEnvelopeV1(
		JSON.stringify({
			...valid,
			sealed_box: smuggledBox,
			wire_digest: await sha256HexBytes(canonicalizeJson(smuggledBox))
		})
	);
	assert.equal(smuggled.ok, false);
	assert.equal(smuggled.code, 'sealed_box_metadata_rejected');

	// Extra metadata key on outer envelope rejected fail-closed
	const leaky = await validateRelayEnvelopeV1(JSON.stringify({ ...valid, sender_did: 'did:key:leak' }));
	assert.equal(leaky.ok, false);
	assert.equal(leaky.code, 'metadata_leak_rejected');

	// DID inside recipient_kid rejected
	const didBox = { ...box, recipient_kid: 'did:key:zLeak' };
	const didKid = await validateRelayEnvelopeV1(
		JSON.stringify({
			...valid,
			recipient_kid: 'did:key:zLeak',
			sealed_box: didBox,
			wire_digest: await sha256HexBytes(canonicalizeJson(didBox))
		})
	);
	assert.equal(didKid.ok, false);
	assert.equal(didKid.code, 'invalid_recipient_kid');
	assert.equal(isOpaqueRecipientKid('did:key:z123'), false);
	assert.equal(isOpaqueRecipientKid('tony@nexartis.com'), false);
	assert.equal(isOpaqueRecipientKid('spk-01_mac'), true);

	// Oversized (>64 KiB) rejected
	const huge = await validateRelayEnvelopeV1('x'.repeat(MAX_RELAY_ENVELOPE_BYTES + 1));
	assert.equal(huge.ok, false);
	assert.equal(huge.code, 'envelope_too_large');
	assert.equal(canonicalizeJson({ b: 1, a: 2 }), '{"a":2,"b":1}');
});
