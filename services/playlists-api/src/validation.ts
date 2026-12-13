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
	subtitle: string;
	description: string;
	genre: string;
	mood: string;
	language: string;
	curatorNote: string;
	authorHandle: string;
	tags: string[];
	sourceDomains: string[];
	items: PlaylistTrack[];
	trackCount: number;
	totalDurationSec: number;
	coverUrl: string;
	shareUri: string;
	featured: boolean;
	featuredRank: number;
}

export interface NormalizedCommentInput {
	body: string;
	authorHandle: string;
}

export const MAX_BODY_BYTES = 256 * 1024;
export const MAX_ITEMS = 250;
export const MAX_TAGS = 12;

export const ALLOWED_GENRES = [
	'AI Music Videos',
	'e/acc & Future',
	'Tech & Linux',
	'Industrial & Goth',
	'80s Music Videos',
	'AI & Ideas',
	'Sci-Fi Cinema',
	'Action & Surf',
	'Electronic & Synth',
	'Documentary',
	'Live & Visuals',
	'Curated Mix'
] as const;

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

function trimEdgeHyphens(value: string): string {
	let start = 0;
	let end = value.length;
	while (start < end && value.charCodeAt(start) === 45) {
		start++;
	}
	while (end > start && value.charCodeAt(end - 1) === 45) {
		end--;
	}
	return start === 0 && end === value.length ? value : value.slice(start, end);
}

export function normalizeTag(raw: string): string {
	const collapsed = raw
		.trim()
		.toLowerCase()
		.replace(/[^a-z0-9/+_-]+/g, '-');
	return trimEdgeHyphens(collapsed).slice(0, 32);
}

export function slugify(input: string): string {
	const collapsed = input
		.toLowerCase()
		.replace(/[^a-z0-9]+/g, '-');
	const base = trimEdgeHyphens(collapsed).slice(0, 48);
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
	return val
		.replace(/[\u0000-\u0008\u000B\u000C\u000E-\u001F\u007F]/g, '')
		.trim()
		.replace(/\s+/g, ' ')
		.slice(0, maxLen);
}

function clampMultiline(val: unknown, maxLen: number): string {
	if (typeof val !== 'string') return '';
	return val
		.replace(/[\u0000-\u0008\u000B\u000C\u000E-\u001F\u007F]/g, '')
		.replace(/\r\n/g, '\n')
		.trim()
		.replace(/\n{3,}/g, '\n\n')
		.slice(0, maxLen);
}

export function validateRatingInput(
	body: unknown
): { ok: true; score: number } | { ok: false; error: string } {
	if (!body || typeof body !== 'object') {
		return { ok: false, error: 'Request body must be a JSON object.' };
	}
	const rawScore = (body as Record<string, unknown>).score;
	const num = typeof rawScore === 'number' ? rawScore : Number(rawScore);
	if (!Number.isInteger(num) || num < 1 || num > 5) {
		return { ok: false, error: 'score must be an integer between 1 and 5.' };
	}
	return { ok: true, score: num };
}

export function validateCommentInput(
	body: unknown
): { ok: true; data: NormalizedCommentInput } | { ok: false; error: string } {
	if (!body || typeof body !== 'object') {
		return { ok: false, error: 'Request body must be a JSON object.' };
	}
	const obj = body as Record<string, unknown>;
	const text = clampMultiline(obj.body ?? obj.comment ?? obj.text ?? '', 600);
	if (text.length < 2) {
		return { ok: false, error: 'Comment must be between 2 and 600 characters.' };
	}
	const rawAuthor = clampString(obj.authorHandle ?? obj.author_handle ?? '', 48);
	const authorHandle = rawAuthor.replace(/^@+/, '');
	return { ok: true, data: { body: text, authorHandle } };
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

	const subtitle = clampString(root.subtitle ?? source.subtitle ?? '', 140);
	const description = clampString(
		root.description ?? source.description ?? subtitle ?? '',
		600
	);
	const genre = clampString(root.genre ?? source.genre ?? '', 48);
	const mood = clampString(root.mood ?? source.mood ?? '', 48);
	const rawLang = clampString(root.language ?? source.language ?? 'en', 12).toLowerCase();
	const language = /^[a-z]{2}(-[a-z]{2})?$/.test(rawLang) ? rawLang : 'en';
	const curatorNote = clampMultiline(
		root.curatorNote ?? root.curator_note ?? source.curatorNote ?? source.curator_note ?? '',
		400
	);

	const rawAuthor = clampString(
		root.authorHandle ?? root.author_handle ?? root.author ?? source.author ?? '',
		48
	);
	const authorHandle = rawAuthor.replace(/^@+/, '');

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
		const sourceUri =
			typeof row.sourceUri === 'string'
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
	const tagSource = root.tags ?? source.tags;
	if (Array.isArray(tagSource)) {
		for (const t of tagSource) if (typeof t === 'string') rawTags.push(t);
	} else if (typeof tagSource === 'string') {
		rawTags.push(...tagSource.split(/[,;]/));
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
	const shareUriLower = shareUriRaw.toLowerCase();
	const shareUri =
		(shareUriLower.startsWith('omarchy-rocks://') ||
			shareUriLower.startsWith('omarchyrocks://') ||
			shareUriLower.startsWith('aimvc://') ||
			shareUriLower.startsWith('omarchytv://')) &&
		shareUriRaw.length <= 131072
			? shareUriRaw
			: '';

	const featuredRankRaw = Number(root.featuredRank ?? root.featured_rank ?? 0);
	const featuredRank =
		Number.isFinite(featuredRankRaw) && featuredRankRaw >= 0
			? Math.min(999, Math.floor(featuredRankRaw))
			: 0;

	return {
		ok: true,
		data: {
			title,
			subtitle,
			description,
			genre,
			mood,
			language,
			curatorNote,
			authorHandle,
			tags: Array.from(tagsSet),
			sourceDomains: Array.from(domainsSet).sort(),
			items,
			trackCount: items.length,
			totalDurationSec,
			coverUrl,
			shareUri,
			featured: root.featured === true,
			featuredRank
		}
	};
}
