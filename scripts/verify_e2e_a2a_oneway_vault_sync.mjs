#!/usr/bin/env node
// SPDX-License-Identifier: MIT
// 7-Act End-to-End Verification: A2A Thread Mesh + ContentVaultDO (512 KiB / Merkle / PoP v2) + Signed Single-Owner LinkedPlaylist Sync

import assert from 'node:assert/strict';
import { execFile, execFileSync, spawn } from 'node:child_process';
import * as crypto from 'node:crypto';
import * as fs from 'node:fs';
import * as http from 'node:http';
import * as net from 'node:net';
import * as os from 'node:os';
import * as path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';

const execFileAsync = promisify(execFile);

// Polyfill WebCrypto timingSafeEqual required by voyager-edge/content-vault/worker.js on Node 26
if (typeof globalThis.crypto.subtle.timingSafeEqual !== 'function') {
	Object.defineProperty(globalThis.crypto.subtle, 'timingSafeEqual', {
		configurable: true,
		value(a, b) {
			const viewA = ArrayBuffer.isView(a) ? new Uint8Array(a.buffer, a.byteOffset, a.byteLength) : new Uint8Array(a);
			const viewB = ArrayBuffer.isView(b) ? new Uint8Array(b.buffer, b.byteOffset, b.byteLength) : new Uint8Array(b);
			if (viewA.byteLength !== viewB.byteLength) {
				throw new TypeError('Input buffers must have the same byte length');
			}
			return crypto.timingSafeEqual(viewA, viewB);
		}
	});
}

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, '..');

function resolveFirstExisting(envVar, candidates) {
	if (process.env[envVar] && fs.existsSync(process.env[envVar])) {
		return path.resolve(process.env[envVar]);
	}
	for (const candidate of candidates) {
		if (candidate && fs.existsSync(candidate)) {
			return path.resolve(candidate);
		}
	}
	return null;
}

const VOYAGER_WORKER_PATH = resolveFirstExisting('VOYAGER_EDGE_WORKER_PATH', [
	path.resolve(REPO_ROOT, '..', 'voyager-edge', 'content-vault', 'worker.js'),
	path.resolve(REPO_ROOT, '..', '..', 'voyager-edge', 'content-vault', 'worker.js'),
	path.resolve(os.homedir(), 'Projects', 'voyager-edge', 'content-vault', 'worker.js'),
	path.resolve(os.homedir(), 'Work', 'voyager-edge', 'content-vault', 'worker.js')
]);
const VAULT_WIRE_PATH = resolveFirstExisting('NEXARTIS_VAULT_WIRE_PATH', [
	path.resolve(REPO_ROOT, '..', 'nexartis-media-core', 'packages', 'vault-wire', 'src', 'index.ts'),
	path.resolve(REPO_ROOT, '..', '..', 'nexartis-media-core', 'packages', 'vault-wire', 'src', 'index.ts'),
	path.resolve(os.homedir(), 'Projects', 'nexartis-media-core', 'packages', 'vault-wire', 'src', 'index.ts'),
	path.resolve(os.homedir(), 'Work', 'nexartis-media-core', 'packages', 'vault-wire', 'src', 'index.ts')
]);
if (!VOYAGER_WORKER_PATH || !VAULT_WIRE_PATH) {
	throw new Error(
		'Missing sibling checkouts: set VOYAGER_EDGE_WORKER_PATH and NEXARTIS_VAULT_WIRE_PATH to run this E2E script.'
	);
}

const { default: contentVaultWorker, ContentVaultDO } = await import(VOYAGER_WORKER_PATH);
const {
	decryptChunkedCiphertextToStream,
	exportEd25519RawPubB64,
	unwrapDekForRecipientXWing
} = await import(VAULT_WIRE_PATH);

const ROCKS_BIN = path.join(REPO_ROOT, 'build', 'omarchy-rocks');
const MESHD_BIN = path.join(os.homedir(), '.local', 'bin', 'omarchy-meshd');
const VAULT_CLI = path.join(os.homedir(), '.local', 'bin', 'omarchy-vault');
const VAULT_SYNC_PY = path.join(REPO_ROOT, 'scripts', 'omarchy-vault-sync.py');

const SAMPLE_CLIP_1 =
	resolveFirstExisting('OMARCHY_E2E_CLIP_1', [
		path.resolve(
			os.homedir(),
			'Media',
			'ocme-open-media-kit',
			'open-media-preroll-cosmos',
			'open-media-preroll-cosmos-broadcast-1080p-23lufs.mp4'
		)
	]) ?? '';
const SAMPLE_CLIP_2 =
	resolveFirstExisting('OMARCHY_E2E_CLIP_2', [
		path.resolve(
			os.homedir(),
			'Media',
			'ocme-open-media-kit',
			'open-media-preroll-archive-lab',
			'open-media-preroll-archive-lab-broadcast-1080p-23lufs.mp4'
		)
	]) ?? '';

class MockR2Bucket {
	constructor() {
		this.objects = new Map();
	}
	async put(key, value, options = {}) {
		const bytes =
			typeof value === 'string'
				? new TextEncoder().encode(value)
				: value instanceof Uint8Array
					? new Uint8Array(value)
					: new Uint8Array(value);
		this.objects.set(String(key), {
			bytes,
			customMetadata: options.customMetadata ? { ...options.customMetadata } : {}
		});
	}
	async get(key, options = {}) {
		const entry = this.objects.get(String(key));
		if (!entry) return null;
		let slice = entry.bytes;
		if (options?.range && typeof options.range.offset === 'number') {
			const start = Math.max(0, options.range.offset);
			const end =
				typeof options.range.length === 'number'
					? Math.min(entry.bytes.byteLength, start + options.range.length)
					: entry.bytes.byteLength;
			slice = entry.bytes.subarray(start, end);
		}
		return {
			key: String(key),
			size: entry.bytes.byteLength,
			customMetadata: { ...entry.customMetadata },
			async arrayBuffer() {
				return slice.buffer.slice(slice.byteOffset, slice.byteOffset + slice.byteLength);
			},
			async text() {
				return new TextDecoder().decode(slice);
			},
			async json() {
				return JSON.parse(new TextDecoder().decode(slice));
			}
		};
	}
	async delete(key) {
		this.objects.delete(String(key));
	}
}

function createSqliteStorageWrapper(db) {
	return {
		exec(query, ...bindings) {
			const stmt = db.prepare(query);
			const trimmed = query.trim().toUpperCase();
			if (trimmed.startsWith('SELECT') || trimmed.startsWith('PRAGMA') || trimmed.includes('RETURNING')) {
				const rows = bindings.length > 0 ? stmt.all(...bindings) : stmt.all();
				return {
					toArray: () => rows,
					one() {
						if (rows.length === 0) throw new Error('Expected one row');
						return rows[0];
					},
					[Symbol.iterator]: () => rows[Symbol.iterator]()
				};
			}
			if (bindings.length > 0) stmt.run(...bindings);
			else stmt.run();
			return { toArray: () => [] };
		}
	};
}

function startLocalContentVaultServer(mkaPubB64) {
	const r2 = new MockR2Bucket();
	const instances = new Map();
	const env = {
		AURIS_OPERATOR_SLUG: 'tony-e2e',
		AURIS_WORKER_NAME: 'op-tony-e2e-content-vault',
		AURIS_VAULT_R2_PREFIX: 'op_tony_e2e/',
		AURIS_MKA_ROOT_PK: mkaPubB64,
		AURIS_VAULT_GRANT_SECRET: 'e2e-vault-grant-secret-2026',
		AURIS_VAULT_QUOTA_BYTES: String(128 * 1024 * 1024),
		CONTENT_VAULT_R2: r2,
		CONTENT_VAULT_DO: null
	};
	env.CONTENT_VAULT_DO = {
		idFromName: (name) => `id:${name}`,
		get(id) {
			if (!instances.has(id)) {
				const db = new DatabaseSync(':memory:');
				const state = {
					storage: {
						sql: createSqliteStorageWrapper(db),
						setAlarm: async () => {},
						getAlarm: async () => null,
						deleteAlarm: async () => {}
					},
					blockConcurrencyWhile: (fn) => fn()
				};
				instances.set(id, new ContentVaultDO(state, env));
			}
			const inst = instances.get(id);
			return { fetch: (req) => inst.fetch(req) };
		}
	};

	const server = http.createServer(async (req, res) => {
		try {
			const chunks = [];
			for await (const c of req) chunks.push(c);
			const body = Buffer.concat(chunks);
			const url = `http://127.0.0.1:${server.address().port}${req.url}`;
			const headers = new Headers();
			for (const [k, v] of Object.entries(req.headers)) {
				if (v !== undefined) headers.set(k, Array.isArray(v) ? v.join(',') : String(v));
			}
			const workerReq = new Request(url, {
				method: req.method,
				headers,
				body: req.method === 'GET' || req.method === 'HEAD' || body.length === 0 ? undefined : body
			});
			const workerRes = await contentVaultWorker.fetch(workerReq, env);
			const outHeaders = {};
			workerRes.headers.forEach((v, k) => {
				outHeaders[k] = v;
			});
			res.writeHead(workerRes.status, outHeaders);
			res.end(Buffer.from(await workerRes.arrayBuffer()));
		} catch (err) {
			res.writeHead(500, { 'Content-Type': 'application/json' });
			res.end(JSON.stringify({ ok: false, error: err instanceof Error ? err.message : String(err) }));
		}
	});

	return new Promise((resolve) => {
		server.listen(0, '127.0.0.1', () => {
			resolve({
				url: `http://127.0.0.1:${server.address().port}`,
				r2,
				close: () =>
					new Promise((r) => {
						server.closeAllConnections?.();
						server.close(r);
					})
			});
		});
	});
}

function unixRpc(socketPath, method, params = {}, timeoutMs = 5000) {
	return new Promise((resolve, reject) => {
		const sock = net.createConnection(socketPath);
		let buf = '';
		let settled = false;
		const timer = setTimeout(() => {
			if (!settled) {
				settled = true;
				sock.destroy();
				reject(new Error(`RPC timeout (${method}) on ${socketPath}`));
			}
		}, timeoutMs);

		sock.on('connect', () => {
			sock.write(JSON.stringify({ jsonrpc: '2.0', id: 1, method, params }) + '\n');
		});
		sock.on('data', (chunk) => {
			buf += chunk.toString('utf8');
			const nl = buf.indexOf('\n');
			if (nl !== -1 && !settled) {
				settled = true;
				clearTimeout(timer);
				sock.end();
				try {
					resolve(JSON.parse(buf.slice(0, nl)));
				} catch (e) {
					reject(e);
				}
			}
		});
		sock.on('error', (err) => {
			if (!settled) {
				settled = true;
				clearTimeout(timer);
				reject(err);
			}
		});
	});
}

async function waitForRpcReady(socketPath, method = 'health', timeoutMs = 15000) {
	const deadline = Date.now() + timeoutMs;
	while (Date.now() < deadline) {
		if (fs.existsSync(socketPath)) {
			try {
				const res = await unixRpc(socketPath, method, {}, 500);
				if (res && !res.error) return res;
			} catch {
				// retry
			}
		}
		await new Promise((r) => setTimeout(r, 100));
	}
	throw new Error(`Timed out waiting for socket ${socketPath} (${method})`);
}

async function sleep(ms) {
	await new Promise((r) => setTimeout(r, ms));
}

function listFilesRecursive(dirPath) {
	if (!fs.existsSync(dirPath)) return [];
	const out = [];
	for (const ent of fs.readdirSync(dirPath, { withFileTypes: true })) {
		const p = path.join(dirPath, ent.name);
		if (ent.isDirectory()) out.push(...listFilesRecursive(p));
		else if (ent.isFile()) out.push(p);
	}
	return out;
}

function sha256File(filePath) {
	return crypto.createHash('sha256').update(fs.readFileSync(filePath)).digest('hex');
}

async function seedMeshAdmissionPolicies(meshSock, peerDids) {
	const allowedKinds = ['message', 'vault_pointer', 'notification', 'ack', 'summary', 'status'];
	for (const peerDid of peerDids) {
		const res = await unixRpc(meshSock, 'mesh.admission.upsert', {
			peer_did: peerDid,
			context_id: 'personal',
			allowed_kinds: allowedKinds,
			max_inbound_tier: 'standard',
			min_assurance_rung: 0,
			memory_admission_mode: 'quarantine_untrusted',
			enabled: true
		});
		assert.equal(Boolean(res.error), false, `mesh.admission.upsert failed for ${peerDid}: ${JSON.stringify(res)}`);
		assert.equal(res.result?.ok, true, `Expected ok=true for ${peerDid}`);
	}
}

function httpGetBuffer(urlString, headers = {}, timeoutMs = 15000) {
	return new Promise((resolve, reject) => {
		const u = new URL(urlString);
		const req = http.request(
			{
				hostname: u.hostname,
				port: u.port,
				path: u.pathname,
				method: 'GET',
				headers: {
					Host: u.host,
					...headers
				}
			},
			(res) => {
				const chunks = [];
				res.on('data', (c) => chunks.push(c));
				res.on('end', () => {
					resolve({
						status: res.statusCode,
						headers: res.headers,
						body: Buffer.concat(chunks)
					});
				});
			}
		);
		req.setTimeout(timeoutMs, () => {
			req.destroy(new Error(`HTTP timeout fetching ${urlString}`));
		});
		req.on('error', reject);
		req.end();
	});
}

async function sendMeshIntentAndAwaitReply(meshSock, { senderDid, recipientDid, threadId, intent, timeoutMs = 25000 }) {
	const reqId = `req_${crypto.randomBytes(8).toString('hex')}`;
	const payloadIntent = { ...intent, request_id: reqId };
	const sendResp = await unixRpc(meshSock, 'mesh.send', {
		sender_did: senderDid,
		recipient_did: recipientDid,
		context_id: 'personal',
		thread_id: threadId,
		kind: 'message',
		payload: {
			topic: 'a2a.vault.intent',
			subject: `intent:${intent.action}`,
			body: JSON.stringify(payloadIntent)
		}
	});
	assert.equal(Boolean(sendResp.error), false, `mesh.send failed: ${JSON.stringify(sendResp)}`);
	const sentMsgId = sendResp.result.message_id;

	const deadline = Date.now() + timeoutMs;
	while (Date.now() < deadline) {
		const pollResp = await unixRpc(meshSock, 'mesh.poll', {
			thread_id: threadId,
			only_pending: true,
			limit: 50
		});
		const msgs = pollResp.result?.messages ?? [];
		for (const m of msgs) {
			if (m.recipient_did !== senderDid) continue;
			const bodyStr = m.payload?.body;
			if (!bodyStr || !bodyStr.startsWith('{')) continue;
			let parsed;
			try {
				parsed = JSON.parse(bodyStr);
			} catch {
				continue;
			}
			if (parsed.schema === 'omarchy.a2a-vault-intent/v1' && parsed.role === 'reply' && parsed.request_id === reqId) {
				await unixRpc(meshSock, 'mesh.ack', { message_id: m.message_id });
				assert.ok(Buffer.byteLength(bodyStr, 'utf8') < 4096, `Reply exceeded kMaxStringChars: ${bodyStr.length}`);
				return parsed;
			}
		}
		await sleep(150);
	}
	throw new Error(`Timed out waiting for A2A reply to ${intent.action} (${reqId}, sent=${sentMsgId})`);
}

async function sendAcpIntent(acpSockPath, intent, { modeId = 'codrive', timeoutMs = 60000 } = {}) {
	return new Promise((resolve, reject) => {
		const sock = net.createConnection(acpSockPath);
		let buf = '';
		let settled = false;
		let sessionId = '';
		let chunkText = '';

		const timer = setTimeout(() => {
			if (!settled) {
				settled = true;
				sock.destroy();
				reject(new Error(`ACP timeout (${intent.action}) on ${acpSockPath}; chunks=${chunkText}`));
			}
		}, timeoutMs);

		const fail = (err) => {
			if (!settled) {
				settled = true;
				clearTimeout(timer);
				sock.destroy();
				reject(err instanceof Error ? err : new Error(String(err)));
			}
		};

		const send = (obj) => {
			sock.write(JSON.stringify(obj) + '\n');
		};

		sock.on('connect', () => {
			send({ jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: 2 } });
		});

		sock.on('data', (chunk) => {
			buf += chunk.toString('utf8');
			let nl;
			while ((nl = buf.indexOf('\n')) !== -1) {
				const line = buf.slice(0, nl).trim();
				buf = buf.slice(nl + 1);
				if (!line) continue;
				let msg;
				try {
					msg = JSON.parse(line);
				} catch (e) {
					return fail(e);
				}
				if (msg.error) {
					return fail(new Error(`ACP JSON-RPC error (${msg.id}): ${JSON.stringify(msg.error)}`));
				}
				if (msg.method === 'session/update') {
					const upd = msg.params?.update ?? msg.params;
					if (typeof upd?.content?.text === 'string') {
						chunkText += upd.content.text;
					} else if (typeof upd?.text === 'string') {
						chunkText += upd.text;
					}
					continue;
				}
				if (msg.id === 1 && msg.result) {
					send({ jsonrpc: '2.0', id: 2, method: 'session/new', params: { cwd: '/' } });
				} else if (msg.id === 2 && msg.result) {
					sessionId = msg.result.sessionId;
					send({
						jsonrpc: '2.0',
						id: 3,
						method: 'session/set_mode',
						params: { sessionId, modeId }
					});
				} else if (msg.id === 3 && msg.result) {
					send({
						jsonrpc: '2.0',
						id: 4,
						method: 'session/prompt',
						params: {
							sessionId,
							prompt: [{ type: 'text', text: JSON.stringify(intent) }]
						}
					});
				} else if (msg.id === 4 && msg.result) {
					settled = true;
					clearTimeout(timer);
					sock.end();
					try {
						resolve(JSON.parse(chunkText.trim()));
					} catch (e) {
						reject(new Error(`Failed to parse ACP chunk JSON: ${chunkText} (${e})`));
					}
					return;
				}
			}
		});

		sock.on('error', fail);
	});
}

async function main() {
	assert.ok(fs.existsSync(ROCKS_BIN), `Missing built binary: ${ROCKS_BIN}`);
	assert.ok(fs.existsSync(MESHD_BIN), `Missing meshd binary: ${MESHD_BIN}`);
	assert.ok(fs.existsSync(VAULT_CLI), `Missing omarchy-vault CLI: ${VAULT_CLI}`);
	assert.ok(fs.existsSync(SAMPLE_CLIP_1), `Missing sample clip 1: ${SAMPLE_CLIP_1}`);
	assert.ok(fs.existsSync(SAMPLE_CLIP_2), `Missing sample clip 2: ${SAMPLE_CLIP_2}`);

	const tmpRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'omarchy-e2e-two-machine-'));
	const procs = [];
	let vaultServer = null;

	const spawnDaemon = (name, bin, args, extraEnv = {}) => {
		const logPath = path.join(tmpRoot, `${name}.log`);
		const logFd = fs.openSync(logPath, 'w');
		const proc = spawn(bin, args, {
			env: { ...process.env, ...extraEnv },
			stdio: ['ignore', logFd, logFd]
		});
		procs.push({ name, proc, logPath, logFd });
		return proc;
	};

	try {
		// MKA root keypair for ContentVaultDO operator + MKA device registration
		const mkaPair = crypto.generateKeyPairSync('ed25519');
		const mkaPubB64 = exportEd25519RawPubB64(mkaPair.publicKey);
		const mkaKeyPath = path.join(tmpRoot, 'mka-admin.json');
		const mkaPrivPem = mkaPair.privateKey.export({ type: 'pkcs8', format: 'pem' });
		fs.writeFileSync(
			mkaKeyPath,
			JSON.stringify({
				device_kid: 'mka-root',
				ed25519_private_pem: mkaPrivPem,
				xwing_seed32_hex: crypto.randomBytes(32).toString('hex')
			}),
			{ mode: 0o600 }
		);

		vaultServer = await startLocalContentVaultServer(mkaPubB64);
		console.log(`[Setup] Local ContentVaultDO started at ${vaultServer.url}`);

		// Isolated omarchy-meshd setup
		const meshDir = path.join(tmpRoot, 'mesh');
		const meshSock = path.join(meshDir, 'mesh.sock');
		const meshDb = path.join(meshDir, 'mesh.db');
		const meshLockDir = path.join(meshDir, 'locks');
		const meshAgentsDir = path.join(meshDir, 'agents.d');
		const meshIdentityDir = path.join(meshDir, 'identity');
		for (const d of [meshDir, meshLockDir, meshAgentsDir, meshIdentityDir]) {
			fs.mkdirSync(d, { recursive: true, mode: 0o700 });
		}
		const liveAurisManifest = path.join(os.homedir(), '.config', 'omarchy', 'agents.d', 'auris.json');
		assert.ok(fs.existsSync(liveAurisManifest), `Missing ${liveAurisManifest}`);
		fs.copyFileSync(liveAurisManifest, path.join(meshAgentsDir, 'auris.json'));

		// Pre-prepare Machine A & B directories
		const machA = path.join(tmpRoot, 'machine-a');
		const machB = path.join(tmpRoot, 'machine-b');
		for (const m of [machA, machB]) {
			for (const sub of ['rt', 'state', 'data', 'config', 'locks', 'vault', 'home', 'home/.config']) {
				fs.mkdirSync(path.join(m, sub), { recursive: true, mode: 0o700 });
			}
			const consentPath = path.join(m, 'config', 'agent-os-consent.json');
			fs.writeFileSync(
				consentPath,
				JSON.stringify({
					version: 1,
					decision: 'granted',
					defaultMode: 'codrive',
					scopes: {
						os_agent_acp: true,
						external_mcp_register: true,
						live_telemetry_spotlight: false,
						safe_local_writes: true
					},
					updatedAt: '2026-12-14T00:00:00Z'
				}),
				{ mode: 0o600 }
			);
			fs.chmodSync(consentPath, 0o600);
		}

		// Seed Machine A with 2 real broadcast kit clips and index via omarchy-vault-sync.py
		const machAProjectDir = path.join(machA, 'source-media');
		fs.mkdirSync(machAProjectDir, { recursive: true });
		const clipA1 = path.join(machAProjectDir, 'cosmos-preroll.mp4');
		const clipA2 = path.join(machAProjectDir, 'archive-lab-preroll.mp4');
		fs.copyFileSync(SAMPLE_CLIP_1, clipA1);
		fs.copyFileSync(SAMPLE_CLIP_2, clipA2);
		const clip1Sha = sha256File(clipA1);
		const clip2Sha = sha256File(clipA2);

		execFileSync(
			'python3',
			[VAULT_SYNC_PY, '--no-default-roots', '--extra-root', machAProjectDir],
			{
				encoding: 'utf8',
				env: { ...process.env, OMARCHY_VAULT_ROOT: path.join(machA, 'vault') }
			}
		);
		const machAReg = JSON.parse(fs.readFileSync(path.join(machA, 'vault', 'vault-registry.json'), 'utf8'));
		assert.equal(machAReg.videos.length, 2, 'Machine A vault should index 2 clips');

		// Write empty registry on Machine B
		fs.writeFileSync(
			path.join(machB, 'vault', 'vault-registry.json'),
			JSON.stringify({ updatedAt: '2026-12-14T00:00:00Z', videos: [] })
		);

		// Start isolated omarchy-meshd
		spawnDaemon(
			'omarchy-meshd',
			MESHD_BIN,
			[
				'--socket',
				meshSock,
				'--db',
				meshDb,
				'--lock-dir',
				meshLockDir,
				'--agents-dir',
				meshAgentsDir,
				'--identity-dir',
				meshIdentityDir,
				'--context',
				'personal',
				'--tier',
				'standard',
				'--trusted-ui-binary',
				'node'
			],
			{
				HOME: path.join(tmpRoot, 'mesh-home')
			}
		);
		await waitForRpcReady(meshSock, 'health', 15000);

		// Start Machine A and Machine B headless omarchy-rocks daemons sharing the isolated meshd
		const commonRocksEnv = {
			OMARCHY_ROCKS_MESH_POLL_MS: '250',
			OMARCHY_ROCKS_ENABLE_LOOPBACK_TCP: '0',
			OMARCHY_ALLOW_TEST_MESH_LOOPBACK: '1'
		};

		spawnDaemon(
			'machine-a-rocks',
			ROCKS_BIN,
			[
				'--daemon',
				'--runtime-dir',
				path.join(machA, 'rt'),
				'--state-dir',
				path.join(machA, 'state'),
				'--data-dir',
				path.join(machA, 'data'),
				'--config-dir',
				path.join(machA, 'config'),
				'--agents-dir',
				meshAgentsDir,
				'--mesh-sock',
				meshSock,
				'--lock-dir',
				path.join(machA, 'locks'),
				'--context',
				'personal'
			],
			{
				...commonRocksEnv,
				HOME: path.join(machA, 'home'),
				XDG_CONFIG_HOME: path.join(machA, 'home/.config'),
				OMARCHY_VAULT_ROOT: path.join(machA, 'vault')
			}
		);

		spawnDaemon(
			'machine-b-rocks',
			ROCKS_BIN,
			[
				'--daemon',
				'--runtime-dir',
				path.join(machB, 'rt'),
				'--state-dir',
				path.join(machB, 'state'),
				'--data-dir',
				path.join(machB, 'data'),
				'--config-dir',
				path.join(machB, 'config'),
				'--agents-dir',
				path.join(machB, 'agents'),
				'--mesh-sock',
				meshSock,
				'--lock-dir',
				path.join(machB, 'locks'),
				'--context',
				'personal'
			],
			{
				...commonRocksEnv,
				HOME: path.join(machB, 'home'),
				XDG_CONFIG_HOME: path.join(machB, 'home/.config'),
				OMARCHY_VAULT_ROOT: path.join(machB, 'vault')
			}
		);

		const machACtl = path.join(machA, 'rt', 'control.sock');
		const machBCtl = path.join(machB, 'rt', 'control.sock');
		const machAMcp = path.join(machA, 'rt', 'mcp.sock');
		const machBMcp = path.join(machB, 'rt', 'mcp.sock');
		const machAAcp = path.join(machA, 'rt', 'acp.sock');
		const machBAcp = path.join(machB, 'rt', 'acp.sock');
		await waitForRpcReady(machACtl, 'health.v2', 15000);
		await waitForRpcReady(machBCtl, 'health.v2', 15000);
		await waitForRpcReady(machAMcp, 'server/discover', 15000);
		await waitForRpcReady(machBMcp, 'server/discover', 15000);

		const keyPathA = path.join(machA, 'config', 'linked-playlists', '.linked-device.json');
		const keyPathB = path.join(machB, 'config', 'linked-playlists', '.linked-device.json');
		assert.equal(fs.statSync(keyPathA).mode & 0o777, 0o600, 'Machine A .linked-device.json MUST be 0600');
		assert.equal(fs.statSync(keyPathB).mode & 0o777, 0o600, 'Machine B .linked-device.json MUST be 0600');
		const devKeyA = JSON.parse(fs.readFileSync(keyPathA, 'utf8'));
		const devKeyB = JSON.parse(fs.readFileSync(keyPathB, 'utf8'));
		const manifestA = JSON.parse(fs.readFileSync(path.join(meshAgentsDir, 'bezz.json'), 'utf8'));
		const manifestB = JSON.parse(fs.readFileSync(path.join(machB, 'agents', 'bezz.json'), 'utf8'));
		const bezzADid = manifestA.did || 'did:omarchy:bezz:curator';
		const bezzBDid = manifestB.did || 'did:omarchy:bezz:curator';
		assert.notEqual(devKeyA.device_kid, devKeyB.device_kid, 'Distinct device kids expected');

		const orchDid = 'did:omarchy:agent:orchestrator';
		await seedMeshAdmissionPolicies(meshSock, [orchDid, bezzADid, bezzBDid, 'did:omarchy:bezz:curator']);

		for (const dk of [devKeyA, devKeyB]) {
			await execFileAsync(
				VAULT_CLI,
				[
					'vault-register-device',
					'--vault-url',
					vaultServer.url,
					'--vault-scope',
					'op:e2e',
					'--key',
					mkaKeyPath,
					'--target-kid',
					dk.device_kid,
					'--target-ed25519-pub-b64',
					dk.ed25519_pub_b64,
					'--allow-loopback'
				],
				{ encoding: 'utf8' }
			);
		}
		console.log(`[Setup] Registered Machine A (${devKeyA.device_kid}) & Machine B (${devKeyB.device_kid}) with ContentVaultDO`);

		// =========================================================================
		// ACT 1: Dual-JWS agents.card discovery (auris + bezz) on omarchy-meshd
		// =========================================================================
		const meshCardResp = await unixRpc(meshSock, 'agents.card');
		const meshCard = meshCardResp.result;
		assert.equal(meshCard.schema, 'a2a.agent-card/v1');
		const agentIds = (meshCard.omarchy_agents ?? []).map((a) => a.agent_id);
		assert.ok(agentIds.includes('auris'), `Expected auris in agents.card, got ${agentIds}`);
		assert.ok(agentIds.includes('bezz'), `Expected bezz in agents.card, got ${agentIds}`);
		assert.ok((meshCard.signatures ?? []).length >= 2, 'Expected dual EdDSA + ML-DSA-65 JWS signatures on agents.card');
		console.log('[Act 1] PASS — Dual-JWS agents.card verified (auris + bezz)');

		// =========================================================================
		// ACT 2: A2A Thread Mesh negotiation querying Machine A archive inventory
		// =========================================================================
		const thResp = await unixRpc(meshSock, 'mesh.threads', {
			action: 'create',
			context_id: 'personal',
			kind: 'task',
			title: 'One-Way Broadcast Archive Sync'
		});
		const threadId = thResp.result.thread_id;
		assert.ok(threadId, 'Expected created mesh thread_id');

		const listReply = await sendAcpIntent(machAAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'vault.list',
			limit: 5
		});
		assert.equal(listReply.ok, true, `vault.list failed: ${JSON.stringify(listReply)}`);
		assert.equal(listReply.returnedCount, 2, 'Machine A should report 2 indexed archive clips');
		const bySha = new Map(listReply.items.map((it) => [it.sha256, it]));
		const item1 = bySha.get(clip1Sha);
		const item2 = bySha.get(clip2Sha);
		assert.ok(item1 && item2, 'Both source clip SHA-256 hashes must be returned');
		assert.ok(item1.content_ref.startsWith('vault_ref:'));
		// Adversarial: Remote Thread Mesh peer CANNOT trigger vault.list without local operator approval
		const remoteListDenied = await sendMeshIntentAndAwaitReply(meshSock, {
			senderDid: orchDid,
			recipientDid: devKeyA.device_kid,
			threadId,
			intent: {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'vault.list',
				limit: 5
			}
		});
		assert.equal(remoteListDenied.ok, false);
		assert.equal(remoteListDenied.error, 'remote_mesh_approval_required');
		// Discover Machine B device identity + 1216B X-Wing pubkey over Thread Mesh
		const bInfoReply = await sendMeshIntentAndAwaitReply(meshSock, {
			senderDid: orchDid,
			recipientDid: devKeyB.device_kid,
			threadId,
			intent: {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.status'
			}
		});
		assert.equal(bInfoReply.ok, true, `Machine B status failed: ${JSON.stringify(bInfoReply)}`);
		assert.ok(bInfoReply.xwing_pub_b64 && Buffer.from(bInfoReply.xwing_pub_b64, 'base64').length === 1216, 'Expected 1216B X-Wing pubkey from Machine B');
		console.log(`[Act 2] PASS — A2A Thread Mesh discovered 2 clips on Machine A & 1216B X-Wing key on Machine B (${threadId})`);

		// =========================================================================
		// ACT 3: Machine A Bezz creates single_owner LinkedPlaylist + E2EE upload (Clip 1)
		// =========================================================================
		const proposeReply = await sendAcpIntent(machAAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.propose_one_way',
			title: '9-Channel Broadcast Archive',
			cubi_domain: new URL(vaultServer.url).host,
			domain_id: 'dom_e2e_sync',
			sync_mode: 'single_owner',
			viewer_kid: bInfoReply.device_kid,
			viewer_ed25519_pub_b64: bInfoReply.ed25519_pub_b64,
			viewer_xwing_pub_b64: bInfoReply.xwing_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			items: [item1.content_ref]
		});
		assert.equal(proposeReply.ok, true, `propose_one_way failed: ${JSON.stringify(proposeReply)}`);
		const playlistId = proposeReply.playlist_id;
		assert.ok(playlistId && playlistId.startsWith('lp_'));
		assert.ok(proposeReply.manifest_pointer?.bundle_id?.startsWith('vb_'), 'Expected ContentVaultDO manifest_pointer');
		assert.equal(proposeReply.author_ed25519_pub_b64, devKeyA.ed25519_pub_b64);
		console.log(`[Act 3] PASS — Machine A created signed single_owner ${playlistId} and uploaded Clip 1 + E2EE manifest_pointer`);

		// =========================================================================
		// ACT 4: Machine B Bezz accepts via local ACP (from Thread Mesh pointer),
		//        verifies Merkle proof, decrypts Clip 1 byte-for-byte, and creates Smart Channel
		// =========================================================================
		const acceptReply = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.accept',
			manifest_pointer: proposeReply.manifest_pointer,
			author_ed25519_pub_b64: proposeReply.author_ed25519_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			pull_blobs: true
		});
		assert.equal(acceptReply.ok, true, `Machine B accept failed: ${JSON.stringify(acceptReply)}`);
		assert.equal(acceptReply.smart_channel_id, `smart-linked-${playlistId}`);
		assert.equal(acceptReply.pulledCount, 1);

		const bStatus1 = await unixRpc(machBMcp, 'tools/call', {
			name: 'bezz_playlist_link_status',
			arguments: { playlistId },
			_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
		});
		const bList1 = await unixRpc(machBMcp, 'tools/call', {
			name: 'bezz_vault_list',
			arguments: {},
			_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
		});
		const bChannels1 = await unixRpc(machBMcp, 'tools/call', {
			name: 'bezz_list_channels',
			arguments: {},
			_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
		});
		const bPl1 = await unixRpc(machBMcp, 'tools/call', {
			name: 'bezz_get_playlist',
			arguments: { channelId: `smart-linked-${playlistId}` },
			_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
		});
		const parseToolJson = (rpcRes) => {
			assert.equal(Boolean(rpcRes.error), false, JSON.stringify(rpcRes));
			return JSON.parse(rpcRes.result.content[0].text);
		};
		const bVaultParsed1 = parseToolJson(bList1);
		assert.equal(bVaultParsed1.returnedCount, 1);
		assert.equal(bVaultParsed1.items[0].sha256, clip1Sha);

		// Verify extracted file on disk under incoming/ has exact byte-for-byte SHA-256 match
		const incomingFiles1 = listFilesRecursive(path.join(machB, 'vault', 'incoming'));
		assert.equal(incomingFiles1.length, 1, `Expected 1 decrypted file on Machine B, got ${incomingFiles1}`);
		assert.equal(sha256File(incomingFiles1[0]), clip1Sha, 'Clip 1 SHA-256 mismatch on Machine B');

		const bChParsed1 = parseToolJson(bChannels1);
		assert.ok(bChParsed1.channels.some((c) => c.id === `smart-linked-${playlistId}`), 'Expected smart-linked channel in Machine B channel list');
		const bPlParsed1 = parseToolJson(bPl1);
		assert.equal(bPlParsed1.ok, true);
		assert.equal(bPlParsed1.items.length, 1);
		const _ignoredStatus = parseToolJson(bStatus1);
		assert.equal(_ignoredStatus.ok, true);
		console.log(`[Act 4] PASS — Machine B decrypted Clip 1 byte-for-byte & materialized smart-linked-${playlistId}`);

		// =========================================================================
		// ACT 5: Incremental one-way sync (Clip 2 added on Machine A, Clip 1 deduped)
		// =========================================================================
		const addReply = await sendAcpIntent(machAAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.add_items',
			playlist_id: playlistId,
			viewer_xwing_pub_b64: bInfoReply.xwing_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			items: [item2.content_ref]
		});
		assert.equal(addReply.ok, true, `add_items failed: ${JSON.stringify(addReply)}`);
		assert.equal(addReply.revision, 3);
		assert.ok(addReply.manifest_pointer?.bundle_id?.startsWith('vb_'));

		const syncReply = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.sync',
			manifest_pointer: addReply.manifest_pointer,
			author_ed25519_pub_b64: addReply.author_ed25519_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			pull_blobs: true
		});
		assert.equal(syncReply.ok, true, `Incremental sync failed: ${JSON.stringify(syncReply)}`);
		assert.equal(syncReply.pulledCount, 1, 'Should pull only new Clip 2 and skip already-local Clip 1');
		assert.equal(syncReply.skippedDedup, 1, 'Should skip already-local Clip 1');

		const incomingFiles2 = listFilesRecursive(path.join(machB, 'vault', 'incoming'));
		assert.equal(incomingFiles2.length, 2, `Machine B incoming/ should now hold 2 clips, got ${incomingFiles2.length}`);
		const shasOnB = new Set(incomingFiles2.map((p) => sha256File(p)));
		assert.ok(shasOnB.has(clip1Sha) && shasOnB.has(clip2Sha), 'Both Clip 1 and Clip 2 must match byte-for-byte on Machine B');

		const bPlParsed2 = parseToolJson(
			await unixRpc(machBMcp, 'tools/call', {
				name: 'bezz_get_playlist',
				arguments: { channelId: `smart-linked-${playlistId}` },
				_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
			})
		);
		assert.equal(bPlParsed2.items.length, 2, 'Smart Channel on Machine B must now have 2 tracks');

		// Verify genuine SQLCipher encryption across all 5 stores (mesh, daemon, trust, vault-catalog, linked-playlists)
		for (const dbPath of [
			meshDb,
			path.join(machA, 'state', 'daemon.db'),
			path.join(machB, 'state', 'daemon.db'),
			path.join(machA, 'state', 'trust.db'),
			path.join(machB, 'state', 'trust.db'),
			path.join(machA, 'vault', 'vault-catalog.db'),
			path.join(machB, 'vault', 'vault-catalog.db'),
			path.join(machA, 'config', 'linked-playlists', 'linked-playlists.db'),
			path.join(machB, 'config', 'linked-playlists', 'linked-playlists.db')
		]) {
			const hdr = fs.readFileSync(dbPath).subarray(0, 16);
			assert.ok(hdr.length > 0, `Expected non-empty DB at ${dbPath}`);
			assert.equal(hdr.toString('utf8').startsWith('SQLite format 3'), false, `DB must be SQLCipher-encrypted: ${dbPath}`);
		}
		console.log('[Act 5] PASS — Incremental rev 3 sync pulled Clip 2 & deduped Clip 1 byte-for-byte (all 5 SQLCipher DB types verified)');

		// =========================================================================
		// ACT 6: RAM-Only Linked Playlist Streaming via VaultStreamProxy (zero disk writes)
		// =========================================================================
		const streamProposeReply = await sendAcpIntent(machAAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.propose_one_way',
			title: 'Cloud-Only Stream Verification',
			cubi_domain: new URL(vaultServer.url).host,
			domain_id: 'dom_e2e_stream',
			sync_mode: 'single_owner',
			viewer_kid: bInfoReply.device_kid,
			viewer_ed25519_pub_b64: bInfoReply.ed25519_pub_b64,
			viewer_xwing_pub_b64: bInfoReply.xwing_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			items: [item1.content_ref]
		});
		assert.equal(streamProposeReply.ok, true, `stream propose_one_way failed: ${JSON.stringify(streamProposeReply)}`);
		const streamPlaylistId = streamProposeReply.playlist_id;
		const streamItem = streamProposeReply.signed_manifest?.manifest?.items?.[0];
		assert.ok(streamItem?.item_id, 'Expected streamed playlist item_id');
		assert.ok(
			Number(streamItem?.vault_ref?.plaintext_total_bytes || 0) > 0
				&& Number(streamItem?.vault_ref?.payload_length_bytes || 0) > 0,
			`Expected vault_ref byte-range metadata for RAM streaming: ${JSON.stringify(streamItem?.vault_ref)}`
		);

		const incomingBeforeStream = new Set(listFilesRecursive(path.join(machB, 'vault', 'incoming')));
		const streamAcceptReply = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.accept',
			manifest_pointer: streamProposeReply.manifest_pointer,
			author_ed25519_pub_b64: streamProposeReply.author_ed25519_pub_b64,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true,
			pull_blobs: false
		});
		assert.equal(streamAcceptReply.ok, true, `Cloud-only accept failed: ${JSON.stringify(streamAcceptReply)}`);
		assert.equal(streamAcceptReply.pulledCount, 0, 'Cloud-only accept MUST NOT download blobs to disk');

		const streamStartReply = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.stream_item',
			playlist_id: streamPlaylistId,
			item_id: streamItem.item_id,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true
		});
		assert.equal(streamStartReply.ok, true, `playlist.link.stream_item failed: ${JSON.stringify(streamStartReply)}`);
		assert.equal(streamStartReply.ramOnly, true);
		assert.ok(
			typeof streamStartReply.streamUrl === 'string'
				&& streamStartReply.streamUrl.startsWith('http://127.0.0.1:')
				&& streamStartReply.streamUrl.includes('/vault/'),
			`Unexpected streamUrl: ${streamStartReply.streamUrl}`
		);

		const clip1Bytes = fs.readFileSync(clipA1);
		const fullStreamRes = await httpGetBuffer(streamStartReply.streamUrl);
		assert.equal(fullStreamRes.status, 200, `Expected HTTP 200 from VaultStreamProxy, got ${fullStreamRes.status}`);
		assert.equal(fullStreamRes.body.length, clip1Bytes.length, 'Streamed length must match original Clip 1');
		const streamedSha = crypto.createHash('sha256').update(fullStreamRes.body).digest('hex');
		assert.equal(streamedSha, clip1Sha, 'RAM-streamed SHA-256 must match Clip 1 byte-for-byte');

		const rangeStreamRes = await httpGetBuffer(streamStartReply.streamUrl, { Range: 'bytes=0-65535' });
		assert.equal(rangeStreamRes.status, 206, `Expected HTTP 206 Range response, got ${rangeStreamRes.status}`);
		assert.equal(rangeStreamRes.body.length, 65536);
		assert.equal(rangeStreamRes.body.compare(clip1Bytes.subarray(0, 65536)), 0, 'HTTP 206 prefix bytes must match Clip 1');

		const incomingAfterStream = listFilesRecursive(path.join(machB, 'vault', 'incoming'));
		assert.equal(
			incomingAfterStream.length,
			incomingBeforeStream.size,
			'RAM-only streaming MUST NOT write any file into Machine B incoming/ directory'
		);
		console.log(`[Act 6] PASS — RAM-only VaultStreamProxy verified Clip 1 (${clip1Bytes.length}B + HTTP 206 Range) with zero disk writes`);

		// =========================================================================
		// ACT 7: Adversarial Security Checks (7a..7e)
		// =========================================================================
		// 7a. One-way read-only subscriber mutation attempt rejected fail-closed (local ACP & remote Mesh)
		const viewerMutReply = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.add_items',
			playlist_id: playlistId,
			items: [clip1Sha]
		});
		assert.equal(viewerMutReply.ok, false);
		assert.equal(viewerMutReply.error, 'one_way_read_only_subscriber');
		const remoteRevokeDenied = await sendMeshIntentAndAwaitReply(meshSock, {
			senderDid: orchDid,
			recipientDid: devKeyA.device_kid,
			threadId,
			intent: {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.revoke',
				playlist_id: playlistId,
				member_kid: devKeyB.device_kid
			}
		});
		assert.equal(remoteRevokeDenied.ok, false);
		assert.equal(remoteRevokeDenied.error, 'remote_mesh_approval_required');

		// 7b. Tampered ciphertext chunk fails Merkle proof / AEAD verification on vault-pull
		const manifestPtrBundleId = addReply.manifest_pointer.bundle_id;
		const r2ChunkKey = [...vaultServer.r2.objects.keys()].find(
			(k) => k.includes(manifestPtrBundleId) && k.endsWith('/chunks/00000000')
		);
		assert.ok(r2ChunkKey, `Expected chunk 0 key for ${manifestPtrBundleId} in MockR2`);
		const origChunkObj = vaultServer.r2.objects.get(r2ChunkKey);
		const origChunkBackup = Buffer.from(origChunkObj.bytes);
		origChunkObj.bytes[0] ^= 0xff;
		let tamperCaught = false;
		try {
			const ptrFile = path.join(tmpRoot, 'tamper-ptr.json');
			fs.writeFileSync(ptrFile, JSON.stringify(addReply.manifest_pointer));
			await execFileAsync(
				VAULT_CLI,
				[
					'vault-pull',
					'--vault-url',
					vaultServer.url,
					'--vault-scope',
					'op:e2e',
					'--key',
					path.join(machB, 'config', 'linked-playlists', '.linked-device.json'),
					'--pointer',
					ptrFile,
					'--dest',
					path.join(tmpRoot, 'tamper-dest'),
					'--allow-loopback'
				],
				{ encoding: 'utf8' }
			);
		} catch {
			tamperCaught = true;
		} finally {
			origChunkObj.bytes = origChunkBackup;
		}
		assert.equal(tamperCaught, true, 'Tampered chunk MUST fail vault-pull Merkle/AEAD verification');

		// 7c. Rollback attack (re-submitting earlier rev 2 manifest_pointer) & forged signature must fail
		const rollbackReply = await sendMeshIntentAndAwaitReply(meshSock, {
			senderDid: orchDid,
			recipientDid: devKeyB.device_kid,
			threadId,
			intent: {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.sync',
				manifest_pointer: proposeReply.manifest_pointer,
				author_ed25519_pub_b64: proposeReply.author_ed25519_pub_b64,
				vault_url: vaultServer.url,
				vault_scope: 'op:e2e',
				allow_loopback: true
			}
		});
		assert.equal(rollbackReply.ok, false, 'Rollback to earlier manifest revision must fail');

		// Forged author signature over direct signed_manifest envelope
		const acpBReply = await unixRpc(path.join(machB, 'rt', 'acp.sock'), 'initialize', { protocolVersion: 1 });
		assert.equal(Boolean(acpBReply.error), false);
		// Fetch Machine A manifest pointer into memory to tamper title while preserving old signature
		const legitPtrFile = path.join(tmpRoot, 'legit-ptr.json');
		const legitDest = path.join(tmpRoot, 'legit-dest');
		fs.writeFileSync(legitPtrFile, JSON.stringify(addReply.manifest_pointer));
		await execFileAsync(
			VAULT_CLI,
			[
				'vault-pull',
				'--vault-url',
				vaultServer.url,
				'--vault-scope',
				'op:e2e',
				'--key',
				path.join(machB, 'config', 'linked-playlists', '.linked-device.json'),
				'--pointer',
				legitPtrFile,
				'--dest',
				legitDest,
				'--allow-loopback'
			],
			{ encoding: 'utf8' }
		);
		const legitEnv = JSON.parse(fs.readFileSync(path.join(legitDest, 'signed-manifest.json'), 'utf8'));
		const forgedEnv = structuredClone(legitEnv);
		forgedEnv.manifest.title = 'Forged Malicious Title';
		forgedEnv.manifest.members = forgedEnv.manifest.members.slice(0, 1);
		forgedEnv.manifest.items = [];
		const forgedSyncRes = await sendMeshIntentAndAwaitReply(meshSock, {
			senderDid: orchDid,
			recipientDid: devKeyB.device_kid,
			threadId,
			intent: {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.sync',
				signed_manifest: forgedEnv,
				author_ed25519_pub_b64: devKeyA.ed25519_pub_b64
			}
		});
		assert.equal(forgedSyncRes.ok, false, 'Forged manifest signature must be rejected');

		// 7d. Privacy Shield (local_only) lock held with kernel flock() on Machine B immediately blocks A2A sync
		const bShieldLockPath = path.join(machB, 'locks', 'e2e-shield.lock');
		const shieldHolder = spawn(
			'python3',
			[
				'-c',
				[
					'import fcntl, json, os, sys, time',
					'p = sys.argv[1]',
					'fd = os.open(p, os.O_RDWR | os.O_CREAT, 0o600)',
					'fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)',
					'os.ftruncate(fd, 0)',
					'os.write(fd, (json.dumps({"schema":"omarchy.privacy-shield-lock/v1","shield_id":"e2e-shield","context_id":"personal","tier":"local_only","pid":os.getpid()}) + "\\n").encode())',
					'sys.stdout.write("LOCKED\\n"); sys.stdout.flush()',
					'time.sleep(60)'
				].join('\n'),
				bShieldLockPath
			],
			{ stdio: ['ignore', 'pipe', 'pipe'] }
		);
		await new Promise((resolve, reject) => {
			let out = '';
			const t = setTimeout(() => reject(new Error('Shield holder did not lock')), 5000);
			shieldHolder.stdout.on('data', (d) => {
				out += d.toString();
				if (out.includes('LOCKED')) {
					clearTimeout(t);
					resolve();
				}
			});
		});
		try {
			const shieldStatusReply = await sendAcpIntent(machBAcp, {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.status',
				playlist_id: playlistId
			});
			assert.equal(shieldStatusReply.ok, false);
			assert.equal(shieldStatusReply.error, 'privacy_shield_egress_blocked');

			const shieldStreamReply = await sendAcpIntent(machBAcp, {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.stream_item',
				playlist_id: streamPlaylistId,
				item_id: streamItem.item_id,
				vault_url: vaultServer.url,
				vault_scope: 'op:e2e',
				allow_loopback: true
			});
			assert.equal(shieldStreamReply.ok, false);
			assert.equal(shieldStreamReply.error, 'privacy_shield_egress_blocked');

			const shieldSyncReply = await sendAcpIntent(machBAcp, {
				schema: 'omarchy.a2a-vault-intent/v1',
				action: 'playlist.link.sync',
				manifest_pointer: addReply.manifest_pointer,
				author_ed25519_pub_b64: devKeyA.ed25519_pub_b64,
				vault_url: vaultServer.url,
				vault_scope: 'op:e2e',
				allow_loopback: true
			});
			assert.equal(shieldSyncReply.ok, false);
			assert.equal(shieldSyncReply.error, 'privacy_shield_egress_blocked');

			const shieldMcpList = parseToolJson(
				await unixRpc(machBMcp, 'tools/call', {
					name: 'bezz_vault_list',
					arguments: {},
					_meta: { 'io.modelcontextprotocol/protocolVersion': '2026-07-28' }
				})
			);
			assert.equal(shieldMcpList.ok, false);
			assert.equal(shieldMcpList.error, 'privacy_shield_egress_blocked');

			let meshTimedOut = false;
			try {
				await sendMeshIntentAndAwaitReply(meshSock, {
					senderDid: orchDid,
					recipientDid: devKeyB.device_kid,
					threadId,
					timeoutMs: 1200,
					intent: {
						schema: 'omarchy.a2a-vault-intent/v1',
						action: 'playlist.link.status',
						playlist_id: playlistId
					}
				});
			} catch (err) {
				if (String(err?.message || '').includes('Timed out waiting for A2A reply')) {
					meshTimedOut = true;
				} else {
					throw err;
				}
			}
			assert.equal(meshTimedOut, true, 'Machine B MUST maintain Thread Mesh radio silence while Privacy Shield is active');
		} finally {
			shieldHolder.kill('SIGTERM');
			if (fs.existsSync(bShieldLockPath)) fs.unlinkSync(bShieldLockPath);
		}

		// 7e. Immediate 0s Revocation: Machine A revokes Machine B (epoch -> 2) & MKA revokes device on ContentVaultDO
		const revokeReply = await sendAcpIntent(machAAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.revoke',
			playlist_id: playlistId,
			member_kid: devKeyB.device_kid,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true
		});
		assert.equal(revokeReply.ok, true, `revoke failed: ${JSON.stringify(revokeReply)}`);
		assert.equal(revokeReply.newEpoch, 2);

		await execFileAsync(
			VAULT_CLI,
			[
				'vault-revoke-device',
				'--vault-url',
				vaultServer.url,
				'--vault-scope',
				'op:e2e',
				'--key',
				mkaKeyPath,
				'--target-kid',
				devKeyB.device_kid,
				'--allow-loopback'
			],
			{ encoding: 'utf8' }
		);

		let revokedFetchDenied = false;
		try {
			await execFileAsync(
				VAULT_CLI,
				[
					'vault-pull',
					'--vault-url',
					vaultServer.url,
					'--vault-scope',
					'op:e2e',
					'--key',
					path.join(machB, 'config', 'linked-playlists', '.linked-device.json'),
					'--pointer',
					legitPtrFile,
					'--dest',
					path.join(tmpRoot, 'revoked-dest'),
					'--allow-loopback'
				],
				{ encoding: 'utf8' }
			);
		} catch {
			revokedFetchDenied = true;
		}
		assert.equal(revokedFetchDenied, true, 'Revoked Machine B MUST be immediately rejected by ContentVaultDO (0s revocation)');

		const revokedStreamGrantDenied = await sendAcpIntent(machBAcp, {
			schema: 'omarchy.a2a-vault-intent/v1',
			action: 'playlist.link.stream_item',
			playlist_id: streamPlaylistId,
			item_id: streamItem.item_id,
			vault_url: vaultServer.url,
			vault_scope: 'op:e2e',
			allow_loopback: true
		});
		assert.equal(revokedStreamGrantDenied.ok, false, 'Revoked Machine B MUST be denied VaultGrant for RAM streaming');
		console.log('[Act 7] PASS — All 5 adversarial checks verified (viewer mutation lock, chunk tamper, rollback+forge, local_only shield + stream block, 0s revocation)');

		console.log(JSON.stringify({ ok: true, actsPassed: 7, playlistId, streamPlaylistId, clip1Sha, clip2Sha }, null, 2));
	} finally {
		for (const p of procs.reverse()) {
			try {
				p.proc.kill('SIGTERM');
			} catch {
				// ignore
			}
		}
		await sleep(300);
		for (const p of procs) {
			try {
				if (p.proc.exitCode === null) p.proc.kill('SIGKILL');
				fs.closeSync(p.logFd);
			} catch {
				// ignore
			}
		}
		if (vaultServer) {
			await vaultServer.close();
		}
		fs.rmSync(tmpRoot, { recursive: true, force: true });
	}
}

main().catch((err) => {
	console.error('E2E Verification FAILED:', err);
	process.exit(1);
});
