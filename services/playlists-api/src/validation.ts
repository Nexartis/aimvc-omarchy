export interface PlaylistTrack {
	id: string;
	title: string;
	creator: string;
	connector: string;
	sourceUri: string;
	durationSec: number;
	thumbnailUrl: string;
	publishedAt: string;
}

export interface NormalizedPlaylistInput {
	title: string;
	description: string;
	authorHandle: string;
	tags: string[];
	sourceDomains: string[];
	items: PlaylistTrack[];
	trackCount: number;
	totalDurationSec: number;
	coverUrl: string;
	shareUri: string;
	featured: boolean;
}

export const MAX_BODY_BYTES = 256 * 1024;
export const MAX_ITEMS = 250;
export const MAX_TAGS = 12;

function isPrivateOrLocalHost(hostname: string): boolean {
	const h = hostname.trim().toLowerCase().replace(/^\[|\]$/g, '');
	if (!h) return true;
	if (
		h === 'localhost' ||
		h === '0.0.0.0' ||
		h === '::1' ||
		h === '::' ||
		h.endsWith('.local') ||
		h.endsWith('.localhost') ||
		h.endsWith('.internal') ||
		h.endsWith('.home.arpa')
	) {
		return true;
	}
	if (/^127\./.test(h) || /^10\./.test(h) || /^192\.168\./.test(h) || /^169\.254\./.test(h)) {
		return true;
	}
	const m172 = /^172\.(\d+)\./.exec(h);
	if (m172) {
		const octet = Number(m172[1]);
		if (octet >= 16 && octet <= 31) return true;
	}
	if (/^(fc|fd|fe8|fe9|fea|feb)/i.test(h)) return true;
	return false;
}

export function isSafeMediaUrl(raw: unknown): boolean {
	if (typeof raw !== 'string') return false;
	const trimmed = raw.trim();
	if (!trimmed || trimmed.length > 2048) return false;
	let parsed: URL;
	try {
		parsed = new URL(trimmed);
	} catch {
		return false;
	}
	const proto = parsed.protocol.toLowerCase();
	if (proto !== 'https:' && proto !== 'http:') return false;
	if (parsed.username || parsed.password) return false;
	if (isPrivateOrLocalHost(parsed.hostname)) return false;
	return true;
}

export function normalizeTag(raw: string): string {
	return raw
		.trim()
		.toLowerCase()
		.replace(/[^a-z0-9/+_-]+/g, '-')
		.replace(/^-+|-+$/g, '')
		.slice(0, 32);
}

export function slugify(input: string): string {
	const base = input
		.toLowerCase()
		.replace(/[^a-z0-9]+/g, '-')
		.replace(/^-+|-+$/g, '')
		.slice(0, 48);
	return base || 'playlist';
}

export function buildFtsMatchQuery(rawQuery: string): string {
	const tokens = rawQuery
		.toLowerCase()
		.replace(/[^a-z0-9]+/g, ' ')
		.trim()
		.split(/\s+/)
		.filter((t) => t.length >= 2)
		.slice(0, 8);
	if (tokens.length === 0) return '';
	return tokens.map((t) => `"${t}"*`).join(' AND ');
}

function clampString(val: unknown, maxLen: number): string {
	if (typeof val !== 'string') return '';
	return val.trim().replace(/\s+/g, ' ').slice(0, maxLen);
}

export function validateAndNormalizePlaylist(
	body: unknown
): { ok: true; data: NormalizedPlaylistInput } | { ok: false; error: string } {
	if (!body || typeof body !== 'object') {
		return { ok: false, error: 'Request body must be a JSON object.' };
	}

	const root = body as Record<string, unknown>;
	// Support both direct payloads and aimvc-omarchy PlaylistCodec::toBundleJson() envelopes
	const source =
		root.channel && typeof root.channel === 'object'
			? (root.channel as Record<string, unknown>)
			: root;

	const title = clampString(root.title ?? source.title, 120);
	if (title.length < 2) {
		return { ok: false, error: 'title must be between 2 and 120 characters.' };
	}

	const description = clampString(
		root.description ?? source.description ?? source.subtitle ?? '',
		600
	);

	const rawAuthor = clampString(
		root.authorHandle ?? root.author_handle ?? root.author ?? source.author ?? 'anonymous',
		48
	);
	const authorHandle = rawAuthor.replace(/^@+/, '') || 'anonymous';

	const rawItems = Array.isArray(root.items)
		? root.items
		: Array.isArray(source.items)
			? source.items
			: null;

	if (!rawItems || rawItems.length === 0) {
		return { ok: false, error: 'items must be a non-empty array of playable media tracks.' };
	}
	if (rawItems.length > MAX_ITEMS) {
		return { ok: false, error: `items cannot exceed ${MAX_ITEMS} tracks.` };
	}

	const items: PlaylistTrack[] = [];
	const domainsSet = new Set<string>();
	let totalDurationSec = 0;
	let firstThumb = '';

	for (let i = 0; i < rawItems.length; i += 1) {
		const raw = rawItems[i];
		if (!raw || typeof raw !== 'object') continue;
		const row = raw as Record<string, unknown>;
		const sourceUri = typeof row.sourceUri === 'string'
			? row.sourceUri.trim()
			: typeof row.url === 'string'
				? row.url.trim()
				: '';

		if (!isSafeMediaUrl(sourceUri)) {
			// Skip local file:// paths silently if mixed in; reject outright if zero safe tracks remain
			continue;
		}

		const parsedUrl = new URL(sourceUri);
		domainsSet.add(parsedUrl.hostname.toLowerCase());

		const trackTitle = clampString(row.title, 180) || `Track ${items.length + 1}`;
		const creator = clampString(row.creator ?? row.channel ?? '', 120);
		const connector = clampString(row.connector ?? 'web', 32).toLowerCase() || 'web';
		const durationSec = Math.max(
			0,
			Math.min(86400, Math.floor(Number(row.durationSec ?? row.duration ?? 0) || 0))
		);
		const thumbRaw = typeof row.thumbnailUrl === 'string' ? row.thumbnailUrl.trim() : '';
		const thumbnailUrl = isSafeMediaUrl(thumbRaw) ? thumbRaw : '';
		if (!firstThumb && thumbnailUrl) firstThumb = thumbnailUrl;

		const id = clampString(row.id, 96) || `trk-${i + 1}`;
		const publishedAt = clampString(row.publishedAt ?? '', 40);

		totalDurationSec += durationSec;
		items.push({
			id,
			title: trackTitle,
			creator,
			connector,
			sourceUri,
			durationSec,
			thumbnailUrl,
			publishedAt
		});
	}

	if (items.length === 0) {
		return {
			ok: false,
			error: 'Playlist must contain at least 1 track with a safe public http(s) URL.'
		};
	}

	const rawTags: string[] = [];
	if (Array.isArray(root.tags)) {
		for (const t of root.tags) if (typeof t === 'string') rawTags.push(t);
	} else if (typeof root.tags === 'string') {
		rawTags.push(...root.tags.split(/[,;]/));
	}
	if (typeof source.query === 'string' && source.query.trim()) {
		rawTags.push(source.query.trim());
	}

	const tagsSet = new Set<string>();
	for (const rawTag of rawTags) {
		const norm = normalizeTag(rawTag);
		if (norm.length >= 2) {
			tagsSet.add(norm);
			if (tagsSet.size >= MAX_TAGS) break;
		}
	}

	const coverRaw = typeof root.coverUrl === 'string' ? root.coverUrl.trim() : '';
	const coverUrl = isSafeMediaUrl(coverRaw) ? coverRaw : firstThumb;

	const shareUriRaw = typeof root.shareUri === 'string' ? root.shareUri.trim() : '';
	const shareUri =
		(shareUriRaw.startsWith('aimvc://') || shareUriRaw.startsWith('omarchytv://')) &&
		shareUriRaw.length <= 131072
			? shareUriRaw
			: '';

	return {
		ok: true,
		data: {
			title,
			description,
			authorHandle,
			tags: Array.from(tagsSet),
			sourceDomains: Array.from(domainsSet).sort(),
			items,
			trackCount: items.length,
			totalDurationSec,
			coverUrl,
			shareUri,
			featured: root.featured === true
		}
	};
}
