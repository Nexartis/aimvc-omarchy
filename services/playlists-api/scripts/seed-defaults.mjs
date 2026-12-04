#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';

const targetBase = (process.argv[2] || 'https://aimvc-playlists-api.nexartis.workers.dev').replace(/\/+$/, '');
const defaultsPath = path.resolve(import.meta.dirname, '../../../assets/defaults/smart-channels.json');
const raw = JSON.parse(fs.readFileSync(defaultsPath, 'utf8'));
const channels = Array.isArray(raw) ? raw : Array.isArray(raw.channels) ? raw.channels : [];

const tagHints = {
	'smart-sci-fi-classics-marathon': ['sci-fi', 'cinema', 'classics', 'omarchy'],
	'smart-late-80s-industrial-goth-classics': ['goth', 'industrial', '80s', 'solunaria'],
	'smart-best-of-dhh-unfiltered-interviews': ['dhh', 'omarchy', 'linux', 'rails'],
	'smart-the-80s-dance': ['80s', 'dance', 'music-videos'],
	'smart-mavericks-big-wave-surfing': ['surfing', 'mavericks', '4k', 'ambient'],
	'smart-technological-optimism': ['e/acc', 'techno-optimism', 'ai', 'omarchy'],
	'smart-best-of-lex-fridman': ['lex-fridman', 'ai', 'science', 'interviews']
};

for (const ch of channels) {
	const payload = {
		title: ch.title,
		description: ch.subtitle || ch.query || 'Curated starter playlist from aimvc-omarchy.',
		authorHandle: 'omarchyrocks',
		tags: tagHints[ch.id] || ['omarchy', 'curated'],
		featured: true,
		items: ch.items || []
	};

	const resp = await fetch(`${targetBase}/v1/playlists`, {
		method: 'POST',
		headers: {
			'Content-Type': 'application/json',
			...(process.env.SEED_ADMIN_KEY ? { 'X-Seed-Key': process.env.SEED_ADMIN_KEY } : {})
		},
		body: JSON.stringify(payload)
	});
	const data = await resp.json();
	console.log(`${ch.title} -> HTTP ${resp.status} created=${data.created} id=${data.playlist?.id}`);
}
