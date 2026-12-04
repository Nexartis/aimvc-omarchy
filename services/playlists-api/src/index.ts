import {
	MAX_BODY_BYTES,
	buildFtsMatchQuery,
	normalizeTag,
	slugify,
	validateAndNormalizePlaylist,
	type PlaylistTrack
} from './validation';

interface Env {
	DB: D1Database;
	PUBLIC_BASE_URL?: string;
	SITE_URL?: string;
	SENTINEL_API_URL?: string;
	SEED_ADMIN_KEY?: string;
}

interface PlaylistRow {
	id: string;
	slug: string;
	title: string;
	description: string;
	author_handle: string;
	author_verified: number;
	tags_json: string;
	source_domains_json: string;
	items_json: string;
	track_count: number;
	total_duration_sec: number;
	cover_url: string;
	content_hash: string;
	share_uri: string;
	imports_count: number;
	upvotes_count: number;
	featured: number;
	created_at: string;
	updated_at: string;
}

const CORS_HEADERS: Record<string, string> = {
	'Access-Control-Allow-Origin': '*',
	'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
	'Access-Control-Allow-Headers': 'Content-Type, Authorization, X-Seed-Key, Mcp-Session-Id',
	'Access-Control-Max-Age': '86400'
};

function jsonResponse(payload: unknown, status = 200, extraHeaders?: Record<string, string>): Response {
	return new Response(JSON.stringify(payload), {
		status,
		headers: {
			'Content-Type': 'application/json; charset=utf-8',
			'Cache-Control': 'no-store',
			...CORS_HEADERS,
			...extraHeaders
		}
	});
}

async function sha256Hex(input: string): Promise<string> {
	const bytes = new TextEncoder().encode(input);
	const digest = await crypto.subtle.digest('SHA-256', bytes);
	return Array.from(new Uint8Array(digest))
		.map((b) => b.toString(16).padStart(2, '0'))
		.join('');
}

function randomId(prefix: string): string {
	const bytes = new Uint8Array(6);
	crypto.getRandomValues(bytes);
	const token = Array.from(bytes)
		.map((b) => b.toString(36).padStart(2, '0'))
		.join('')
		.slice(0, 10);
	return `${prefix}_${token}`;
}

function safeJsonArray<T>(raw: string): T[] {
	try {
		const parsed = JSON.parse(raw);
		return Array.isArray(parsed) ? (parsed as T[]) : [];
	} catch {
		return [];
	}
}

function serializePlaylist(row: PlaylistRow, includeItems: boolean, baseUrl: string) {
	const tags = safeJsonArray<string>(row.tags_json);
	const sourceDomains = safeJsonArray<string>(row.source_domains_json);
	const base = baseUrl.replace(/\/+$/, '');
	const obj: Record<string, unknown> = {
		id: row.id,
		slug: row.slug,
		title: row.title,
		description: row.description,
		authorHandle: row.author_handle,
		authorVerified: row.author_verified === 1,
		tags,
		sourceDomains,
		trackCount: row.track_count,
		totalDurationSec: row.total_duration_sec,
		coverUrl: row.cover_url,
		shareUri: row.share_uri,
		importsCount: row.imports_count,
		upvotesCount: row.upvotes_count,
		featured: row.featured === 1,
		createdAt: row.created_at,
		updatedAt: row.updated_at,
		url: `${base}/v1/playlists/${row.id}`
	};
	if (includeItems) {
		obj.items = safeJsonArray<PlaylistTrack>(row.items_json);
	}
	return obj;
}

async function checkRateLimit(
	db: D1Database,
	action: string,
	ip: string,
	maxPerHour: number
): Promise<boolean> {
	const nowSec = Math.floor(Date.now() / 1000);
	const hourBucket = Math.floor(nowSec / 3600);
	const ipHash = (await sha256Hex(`${action}:${ip}:${hourBucket}`)).slice(0, 24);
	const bucketKey = `${action}:${hourBucket}:${ipHash}`;
	const expiresAt = (hourBucket + 2) * 3600;

	const existing = await db
		.prepare('SELECT count FROM rate_limits WHERE bucket_key = ?1')
		.bind(bucketKey)
		.first<{ count: number }>();

	if (existing && existing.count >= maxPerHour) {
		return false;
	}

	await db
		.prepare(
			'INSERT INTO rate_limits (bucket_key, count, expires_at) VALUES (?1, 1, ?2) ON CONFLICT(bucket_key) DO UPDATE SET count = count + 1'
		)
		.bind(bucketKey, expiresAt)
		.run();

	// Opportunistic cleanup of expired buckets (~5% of writes)
	if ((nowSec & 15) === 0) {
		await db.prepare('DELETE FROM rate_limits WHERE expires_at < ?1').bind(nowSec).run();
	}
	return true;
}

async function verifyOptionalSentinelToken(
	authHeader: string | null,
	sentinelApiUrl: string
): Promise<{ verified: boolean; email?: string }> {
	if (!authHeader || !authHeader.startsWith('Bearer ')) return { verified: false };
	const token = authHeader.slice(7).trim();
	if (token.length < 20) return { verified: false };
	try {
		const resp = await fetch(`${sentinelApiUrl.replace(/\/+$/, '')}/api/auth/validate`, {
			method: 'POST',
			headers: {
				'Content-Type': 'application/json',
				Authorization: `Bearer ${token}`
			},
			body: JSON.stringify({ token })
		});
		if (!resp.ok) return { verified: false };
		const data = (await resp.json()) as { valid?: boolean; user?: { email?: string }; email?: string };
		const email = data?.user?.email || data?.email;
		if (data?.valid || email) {
			return { verified: true, email };
		}
	} catch {
		// Treat Sentinel lookup failures as unverified rather than blocking public sharing
	}
	return { verified: false };
}

async function queryPlaylists(
	env: Env,
	params: {
		q?: string;
		tag?: string;
		sort?: string;
		since?: string;
		limit?: number;
		offset?: number;
		includeItems?: boolean;
	}
) {
	const limit = Math.max(1, Math.min(50, Math.floor(params.limit ?? 24)));
	const offset = Math.max(0, Math.floor(params.offset ?? 0));
	const q = (params.q ?? '').trim();
	const tag = normalizeTag(params.tag ?? '');
	const since = (params.since ?? '').trim();
	const sort = (params.sort ?? 'recent').toLowerCase();

	const orderSql =
		sort === 'popular'
			? 'p.upvotes_count DESC, p.imports_count DESC, p.created_at DESC'
			: sort === 'imports'
				? 'p.imports_count DESC, p.created_at DESC'
				: 'p.featured DESC, p.created_at DESC';

	const ftsQuery = buildFtsMatchQuery(q);
	const where: string[] = [];
	const binds: unknown[] = [];

	let fromSql = 'FROM playlists p';
	if (ftsQuery) {
		fromSql = 'FROM playlists p INNER JOIN playlists_fts f ON f.playlist_id = p.id';
		binds.push(ftsQuery);
		where.push(`playlists_fts MATCH ?${binds.length}`);
	}

	if (tag) {
		binds.push(`%"${tag}"%`);
		where.push(`p.tags_json LIKE ?${binds.length}`);
	}

	if (since) {
		binds.push(since);
		where.push(`p.updated_at > ?${binds.length}`);
	}

	const whereSql = where.length > 0 ? `WHERE ${where.join(' AND ')}` : '';
	binds.push(limit, offset);

	const sql = `SELECT p.* ${fromSql} ${whereSql} ORDER BY ${orderSql} LIMIT ?${binds.length - 1} OFFSET ?${binds.length}`;
	const result = await env.DB.prepare(sql)
		.bind(...binds)
		.all<PlaylistRow>();

	const baseUrl = env.PUBLIC_BASE_URL || 'https://playlists.omarchyrocks.com';
	const playlists = (result.results ?? []).map((row) =>
		serializePlaylist(row, Boolean(params.includeItems), baseUrl)
	);

	return {
		ok: true,
		playlists,
		count: playlists.length,
		limit,
		offset
	};
}

async function getPlaylistByIdOrSlug(env: Env, idOrSlug: string): Promise<PlaylistRow | null> {
	return await env.DB.prepare('SELECT * FROM playlists WHERE id = ?1 OR slug = ?1 LIMIT 1')
		.bind(idOrSlug)
		.first<PlaylistRow>();
}

async function publishPlaylistCore(
	env: Env,
	body: unknown,
	opts: { ip: string; authHeader: string | null; seedKey: string | null }
): Promise<{ status: number; payload: Record<string, unknown> }> {
	const isSeedCall = Boolean(env.SEED_ADMIN_KEY && opts.seedKey === env.SEED_ADMIN_KEY);
	if (!isSeedCall) {
		const allowed = await checkRateLimit(env.DB, 'publish', opts.ip, 20);
		if (!allowed) {
			return {
				status: 429,
				payload: { ok: false, error: 'rate_limited', message: 'Too many playlists shared from this IP. Try again later.' }
			};
		}
	}

	const parsed = validateAndNormalizePlaylist(body);
	if (!parsed.ok) {
		return { status: 400, payload: { ok: false, error: 'validation_error', message: parsed.error } };
	}

	const data = parsed.data;
	const canonicalForHash = JSON.stringify({
		title: data.title.toLowerCase(),
		uris: data.items.map((it) => it.sourceUri)
	});
	const contentHash = await sha256Hex(canonicalForHash);
	const baseUrl = env.PUBLIC_BASE_URL || 'https://playlists.omarchyrocks.com';

	// Deduplicate identical playlists gracefully
	const existing = await env.DB.prepare('SELECT * FROM playlists WHERE content_hash = ?1 LIMIT 1')
		.bind(contentHash)
		.first<PlaylistRow>();
	if (existing) {
		return {
			status: 200,
			payload: {
				ok: true,
				created: false,
				deduplicated: true,
				playlist: serializePlaylist(existing, true, baseUrl)
			}
		};
	}

	const sentinelCheck = await verifyOptionalSentinelToken(
		opts.authHeader,
		env.SENTINEL_API_URL || 'https://sentinel.ocmeregistry.com'
	);
	const authorHandle =
		data.authorHandle !== 'anonymous'
			? data.authorHandle
			: sentinelCheck.email
				? sentinelCheck.email.split('@')[0]
				: 'anonymous';

	const id = randomId('pl');
	const slugBase = slugify(data.title);
	const slug = `${slugBase}-${id.slice(-4)}`;
	const nowIso = new Date().toISOString();
	const tagsJson = JSON.stringify(data.tags);
	const domainsJson = JSON.stringify(data.sourceDomains);
	const itemsJson = JSON.stringify(data.items);
	const trackTitlesText = data.items.map((t) => `${t.title} ${t.creator}`).join(' ');
	const featuredFlag = isSeedCall && data.featured ? 1 : 0;

	await env.DB.batch([
		env.DB.prepare(
			`INSERT INTO playlists (
				id, slug, title, description, author_handle, author_verified,
				tags_json, source_domains_json, items_json, track_count, total_duration_sec,
				cover_url, content_hash, share_uri, imports_count, upvotes_count, featured,
				created_at, updated_at
			) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, 0, 0, ?15, ?16, ?16)`
		).bind(
			id,
			slug,
			data.title,
			data.description,
			authorHandle,
			sentinelCheck.verified ? 1 : 0,
			tagsJson,
			domainsJson,
			itemsJson,
			data.trackCount,
			data.totalDurationSec,
			data.coverUrl,
			contentHash,
			data.shareUri,
			featuredFlag,
			nowIso
		),
		env.DB.prepare(
			`INSERT INTO playlists_fts (playlist_id, title, description, tags_text, author_handle, track_titles_text)
			 VALUES (?1, ?2, ?3, ?4, ?5, ?6)`
		).bind(id, data.title, data.description, data.tags.join(' '), authorHandle, trackTitlesText)
	]);

	const created = await getPlaylistByIdOrSlug(env, id);
	return {
		status: 201,
		payload: {
			ok: true,
			created: true,
			playlist: created ? serializePlaylist(created, true, baseUrl) : { id, slug }
		}
	};
}

async function queryMonitorFeed(
	env: Env,
	params: { since?: string; tags?: string[]; limit?: number }
) {
	const limit = Math.max(1, Math.min(30, Math.floor(params.limit ?? 15)));
	const since = (params.since ?? '').trim();
	const tags = (params.tags ?? []).map(normalizeTag).filter((t) => t.length >= 2);

	const where: string[] = [];
	const binds: unknown[] = [];

	if (since) {
		binds.push(since);
		where.push(`updated_at > ?${binds.length}`);
	}

	if (tags.length > 0) {
		const tagClauses = tags.map((t) => {
			binds.push(`%"${t}"%`);
			return `tags_json LIKE ?${binds.length}`;
		});
		where.push(`(${tagClauses.join(' OR ')})`);
	}

	const whereSql = where.length > 0 ? `WHERE ${where.join(' AND ')}` : '';
	binds.push(limit);

	const result = await env.DB.prepare(
		`SELECT * FROM playlists ${whereSql} ORDER BY updated_at DESC LIMIT ?${binds.length}`
	)
		.bind(...binds)
		.all<PlaylistRow>();

	const baseUrl = env.PUBLIC_BASE_URL || 'https://playlists.omarchyrocks.com';
	const rows = result.results ?? [];
	const playlists = rows.map((row) => serializePlaylist(row, true, baseUrl));
	const nextCursor = rows.length > 0 ? rows[0].updated_at : since || new Date().toISOString();

	return {
		ok: true,
		since: since || null,
		nextCursor,
		newCount: playlists.length,
		playlists
	};
}

async function queryTopTags(env: Env) {
	const rows = await env.DB.prepare('SELECT tags_json FROM playlists ORDER BY created_at DESC LIMIT 500')
		.all<{ tags_json: string }>();
	const counts = new Map<string, number>();
	for (const row of rows.results ?? []) {
		for (const tag of safeJsonArray<string>(row.tags_json)) {
			counts.set(tag, (counts.get(tag) ?? 0) + 1);
		}
	}
	const tags = Array.from(counts.entries())
		.map(([tag, count]) => ({ tag, count }))
		.sort((a, b) => b.count - a.count || a.tag.localeCompare(b.tag))
		.slice(0, 40);
	return { ok: true, tags };
}

// ============================================================================
// Streamable HTTP MCP Endpoint (POST /mcp) — allows Bezz & external OS agents
// to search, inspect, monitor, and publish playlists directly over JSON-RPC 2.0
// ============================================================================
const MCP_TOOLS = [
	{
		name: 'playlists_search',
		description:
			'Full-text search community-shared video playlists on omarchyrocks.com by keyword, track title, creator, or tag.',
		inputSchema: {
			type: 'object',
			properties: {
				query: { type: 'string', description: 'Search keywords (title, track, artist, vibe).' },
				tag: { type: 'string', description: 'Optional single tag filter (e.g. omarchy, e/acc, synthwave).' },
				sort: {
					type: 'string',
					enum: ['recent', 'popular', 'imports'],
					description: 'Sort order (default recent).'
				},
				limit: { type: 'integer', description: 'Max playlists to return (1-30, default 10).' }
			}
		}
	},
	{
		name: 'playlists_get',
		description: 'Fetch a complete community playlist with all playable track URIs by id or slug.',
		inputSchema: {
			type: 'object',
			properties: {
				id: { type: 'string', description: 'Playlist ID (pl_...) or slug.' }
			},
			required: ['id']
		}
	},
	{
		name: 'playlists_monitor_feed',
		description:
			'Monitor the community D1 playlist hub for newly shared or updated playlists and tracks since an ISO-8601 cursor.',
		inputSchema: {
			type: 'object',
			properties: {
				since: {
					type: 'string',
					description: 'Optional ISO-8601 UTC timestamp cursor from a previous check.'
				},
				tags: {
					type: 'array',
					items: { type: 'string' },
					description: 'Optional list of tags to watch (e.g. ["omarchy", "e/acc"]).'
				},
				limit: { type: 'integer', description: 'Max new playlists to return (1-30, default 15).' }
			}
		}
	},
	{
		name: 'playlists_list_tags',
		description: 'List active community playlist tags and how many playlists use each tag.',
		inputSchema: {
			type: 'object',
			properties: {}
		}
	},
	{
		name: 'playlists_publish',
		description: 'Share a curated playlist of safe public http(s) video URLs to the omarchyrocks.com D1 hub.',
		inputSchema: {
			type: 'object',
			properties: {
				title: { type: 'string', description: 'Playlist title (2-120 chars).' },
				description: { type: 'string', description: 'Short description of the playlist vibe.' },
				authorHandle: { type: 'string', description: 'Creator handle or nickname.' },
				tags: {
					type: 'array',
					items: { type: 'string' },
					description: 'Up to 12 tags.'
				},
				items: {
					type: 'array',
					description: 'Playable media items with safe public http(s) sourceUri.',
					items: {
						type: 'object',
						properties: {
							title: { type: 'string' },
							creator: { type: 'string' },
							connector: { type: 'string' },
							sourceUri: { type: 'string' },
							durationSec: { type: 'integer' },
							thumbnailUrl: { type: 'string' }
						},
						required: ['title', 'sourceUri']
					}
				}
			},
			required: ['title', 'items']
		}
	}
];

async function handleMcpRequest(request: Request, env: Env, ip: string): Promise<Response> {
	let rpc: { jsonrpc?: string; id?: unknown; method?: string; params?: Record<string, unknown> };
	try {
		rpc = (await request.json()) as typeof rpc;
	} catch {
		return jsonResponse({ jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }, 400);
	}

	const id = rpc.id ?? null;
	const method = rpc.method ?? '';

	if (method === 'initialize') {
		return jsonResponse({
			jsonrpc: '2.0',
			id,
			result: {
				protocolVersion: '2025-03-26',
				capabilities: { tools: {} },
				serverInfo: { name: 'omarchyrocks-playlists-mcp', version: '0.1.0' }
			}
		});
	}

	if (method === 'notifications/initialized' || method === 'ping') {
		return jsonResponse({ jsonrpc: '2.0', id, result: {} });
	}

	if (method === 'tools/list') {
		return jsonResponse({ jsonrpc: '2.0', id, result: { tools: MCP_TOOLS } });
	}

	if (method === 'tools/call') {
		const params = rpc.params ?? {};
		const name = typeof params.name === 'string' ? params.name : '';
		const args = (params.arguments && typeof params.arguments === 'object'
			? params.arguments
			: {}) as Record<string, unknown>;

		let toolResult: unknown;
		let isError = false;

		try {
			if (name === 'playlists_search') {
				toolResult = await queryPlaylists(env, {
					q: typeof args.query === 'string' ? args.query : '',
					tag: typeof args.tag === 'string' ? args.tag : '',
					sort: typeof args.sort === 'string' ? args.sort : 'recent',
					limit: typeof args.limit === 'number' ? args.limit : 10,
					includeItems: false
				});
			} else if (name === 'playlists_get') {
				const target = typeof args.id === 'string' ? args.id.trim() : '';
				const row = target ? await getPlaylistByIdOrSlug(env, target) : null;
				if (!row) {
					isError = true;
					toolResult = { ok: false, error: 'not_found' };
				} else {
					toolResult = {
						ok: true,
						playlist: serializePlaylist(row, true, env.PUBLIC_BASE_URL || 'https://playlists.omarchyrocks.com')
					};
				}
			} else if (name === 'playlists_monitor_feed') {
				toolResult = await queryMonitorFeed(env, {
					since: typeof args.since === 'string' ? args.since : '',
					tags: Array.isArray(args.tags) ? args.tags.filter((t): t is string => typeof t === 'string') : [],
					limit: typeof args.limit === 'number' ? args.limit : 15
				});
			} else if (name === 'playlists_list_tags') {
				toolResult = await queryTopTags(env);
			} else if (name === 'playlists_publish') {
				const pub = await publishPlaylistCore(env, args, {
					ip,
					authHeader: request.headers.get('Authorization'),
					seedKey: request.headers.get('X-Seed-Key')
				});
				isError = pub.status >= 400;
				toolResult = pub.payload;
			} else {
				return jsonResponse({
					jsonrpc: '2.0',
					id,
					error: { code: -32601, message: `Unknown tool: ${name}` }
				});
			}
		} catch (err) {
			isError = true;
			toolResult = { ok: false, error: err instanceof Error ? err.message : 'Internal tool error' };
		}

		return jsonResponse({
			jsonrpc: '2.0',
			id,
			result: {
				isError,
				content: [{ type: 'text', text: JSON.stringify(toolResult) }]
			}
		});
	}

	return jsonResponse({
		jsonrpc: '2.0',
		id,
		error: { code: -32601, message: `Method not found: ${method}` }
	});
}

export default {
	async fetch(request: Request, env: Env): Promise<Response> {
		if (request.method === 'OPTIONS') {
			return new Response(null, { status: 204, headers: CORS_HEADERS });
		}

		const url = new URL(request.url);
		const path = url.pathname.replace(/\/+$/, '') || '/';
		const ip = request.headers.get('CF-Connecting-IP') || '0.0.0.0';

		// Root info card
		if (request.method === 'GET' && path === '/') {
			return jsonResponse({
				service: 'aimvc-playlists-api',
				site: env.SITE_URL || 'https://omarchyrocks.com',
				endpoints: {
					health: '/v1/health',
					playlists: '/v1/playlists',
					feed: '/v1/feed',
					tags: '/v1/tags',
					mcp: '/mcp'
				}
			});
		}

		// Health
		if (request.method === 'GET' && path === '/v1/health') {
			const stats = await env.DB.prepare(
				'SELECT COUNT(*) AS playlists, COALESCE(SUM(track_count), 0) AS tracks FROM playlists'
			).first<{ playlists: number; tracks: number }>();
			return jsonResponse({
				status: 'ok',
				service: 'aimvc-playlists-api',
				db: 'd1',
				playlists: stats?.playlists ?? 0,
				tracks: stats?.tracks ?? 0,
				timestamp: new Date().toISOString()
			});
		}

		// Streamable HTTP MCP endpoint
		if (request.method === 'POST' && path === '/mcp') {
			return handleMcpRequest(request, env, ip);
		}

		// Top tags
		if (request.method === 'GET' && path === '/v1/tags') {
			return jsonResponse(await queryTopTags(env));
		}

		// Bezz continuous monitoring feed
		if (request.method === 'GET' && path === '/v1/feed') {
			const since = url.searchParams.get('since') ?? '';
			const tagsParam = url.searchParams.get('tags') ?? '';
			const tags = tagsParam ? tagsParam.split(',').filter(Boolean) : [];
			const limit = Number(url.searchParams.get('limit') ?? '15');
			return jsonResponse(await queryMonitorFeed(env, { since, tags, limit }));
		}

		// List / search playlists
		if (request.method === 'GET' && path === '/v1/playlists') {
			const res = await queryPlaylists(env, {
				q: url.searchParams.get('q') ?? '',
				tag: url.searchParams.get('tag') ?? '',
				sort: url.searchParams.get('sort') ?? 'recent',
				since: url.searchParams.get('since') ?? '',
				limit: Number(url.searchParams.get('limit') ?? '24'),
				offset: Number(url.searchParams.get('offset') ?? '0'),
				includeItems: url.searchParams.get('includeItems') === '1'
			});
			return jsonResponse(res);
		}

		// Publish playlist
		if (request.method === 'POST' && path === '/v1/playlists') {
			const cl = Number(request.headers.get('Content-Length') ?? '0');
			if (cl > MAX_BODY_BYTES) {
				return jsonResponse({ ok: false, error: 'payload_too_large' }, 413);
			}
			const rawText = await request.text();
			if (rawText.length > MAX_BODY_BYTES) {
				return jsonResponse({ ok: false, error: 'payload_too_large' }, 413);
			}
			let body: unknown;
			try {
				body = JSON.parse(rawText);
			} catch {
				return jsonResponse({ ok: false, error: 'invalid_json' }, 400);
			}
			const pub = await publishPlaylistCore(env, body, {
				ip,
				authHeader: request.headers.get('Authorization'),
				seedKey: request.headers.get('X-Seed-Key')
			});
			return jsonResponse(pub.payload, pub.status);
		}

		// Single playlist GET / import / upvote
		const singleMatch = /^\/v1\/playlists\/([a-zA-Z0-9_-]+)(?:\/(import|upvote))?$/.exec(path);
		if (singleMatch) {
			const idOrSlug = singleMatch[1];
			const subAction = singleMatch[2];
			const row = await getPlaylistByIdOrSlug(env, idOrSlug);
			if (!row) {
				return jsonResponse({ ok: false, error: 'not_found' }, 404);
			}
			const baseUrl = env.PUBLIC_BASE_URL || 'https://playlists.omarchyrocks.com';

			if (request.method === 'GET' && !subAction) {
				return jsonResponse({ ok: true, playlist: serializePlaylist(row, true, baseUrl) });
			}

			if (request.method === 'POST' && subAction === 'import') {
				await env.DB.prepare('UPDATE playlists SET imports_count = imports_count + 1 WHERE id = ?1')
					.bind(row.id)
					.run();
				row.imports_count += 1;
				return jsonResponse({ ok: true, playlist: serializePlaylist(row, true, baseUrl) });
			}

			if (request.method === 'POST' && subAction === 'upvote') {
				const allowed = await checkRateLimit(env.DB, 'upvote', ip, 60);
				if (!allowed) {
					return jsonResponse({ ok: false, error: 'rate_limited' }, 429);
				}
				const voterHash = (await sha256Hex(`vote:${row.id}:${ip}`)).slice(0, 32);
				const insertRes = await env.DB.prepare(
					'INSERT OR IGNORE INTO playlist_upvotes (playlist_id, voter_hash, created_at) VALUES (?1, ?2, ?3)'
				)
					.bind(row.id, voterHash, new Date().toISOString())
					.run();
				const added = (insertRes.meta?.changes ?? 0) > 0;
				if (added) {
					await env.DB.prepare('UPDATE playlists SET upvotes_count = upvotes_count + 1 WHERE id = ?1')
						.bind(row.id)
						.run();
					row.upvotes_count += 1;
				}
				return jsonResponse({
					ok: true,
					upvoted: added,
					upvotesCount: row.upvotes_count
				});
			}
		}

		return jsonResponse({ ok: false, error: 'not_found' }, 404);
	}
};
