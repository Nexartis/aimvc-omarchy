#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';

const targetBase = (
	process.argv[2] || 'https://aimvc-playlists-api.nexartis.workers.dev'
).replace(/\/+$/, '');
const defaultsPath = path.resolve(
	import.meta.dirname,
	'../../../assets/defaults/smart-channels.json'
);
const raw = JSON.parse(fs.readFileSync(defaultsPath, 'utf8'));
const channels = Array.isArray(raw) ? raw : Array.isArray(raw.channels) ? raw.channels : [];

if (!process.env.SEED_ADMIN_KEY) {
	console.error('Error: SEED_ADMIN_KEY env var is required to seed featured playlists.');
	process.exit(1);
}

for (const ch of channels) {
	const payload = {
		title: ch.title,
		subtitle: ch.subtitle || '',
		description: ch.description || ch.subtitle || ch.query || 'Curated launch playlist for AIMVC.',
		genre: ch.genre || 'Curated Mix',
		mood: ch.mood || '',
		language: ch.language || 'en',
		curatorNote: ch.curatorNote || '',
		authorHandle: ch.authorHandle || 'omarchyrocks',
		tags: Array.isArray(ch.tags) && ch.tags.length > 0 ? ch.tags : ['omarchy', 'featured'],
		featured: ch.featured !== false,
		featuredRank: Number.isFinite(Number(ch.featuredRank)) ? Number(ch.featuredRank) : 0,
		items: ch.items || []
	};

	const resp = await fetch(`${targetBase}/v1/playlists`, {
		method: 'POST',
		headers: {
			'Content-Type': 'application/json',
			'X-Seed-Key': process.env.SEED_ADMIN_KEY
		},
		body: JSON.stringify(payload)
	});
	const data = await resp.json();
	console.log(
		`[${payload.featuredRank}] ${ch.title} (${payload.genre}) -> HTTP ${resp.status} created=${data.created} updated=${data.updated ?? false} id=${data.playlist?.id ?? 'err'} ${data.error ?? ''}`
	);
	if (!resp.ok) {
		process.exitCode = 1;
	}
}
