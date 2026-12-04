import assert from 'node:assert/strict';
import test from 'node:test';
import {
	buildFtsMatchQuery,
	isSafeMediaUrl,
	normalizeTag,
	validateAndNormalizePlaylist
} from '../src/validation.ts';

test('isSafeMediaUrl allows public https and blocks dangerous/private schemes', () => {
	assert.equal(isSafeMediaUrl('https://www.youtube.com/watch?v=OMOKpcY12jI'), true);
	assert.equal(isSafeMediaUrl('https://archive.org/details/example'), true);
	assert.equal(isSafeMediaUrl('javascript:alert(1)'), false);
	assert.equal(isSafeMediaUrl('file:///etc/passwd'), false);
	assert.equal(isSafeMediaUrl('http://127.0.0.1:8080/secret'), false);
	assert.equal(isSafeMediaUrl('http://192.168.1.5/stream.m3u8'), false);
	assert.equal(isSafeMediaUrl('https://localhost/video.mp4'), false);
	assert.equal(isSafeMediaUrl('https://user:pass@example.com/v.mp4'), false);
});

test('buildFtsMatchQuery sanitizes punctuation safely for FTS5', () => {
	assert.equal(buildFtsMatchQuery('e/acc "techno" 80\'s!'), '"acc"* AND "techno"* AND "80"*');
	assert.equal(buildFtsMatchQuery('Bauhaus Bela Lugosi'), '"bauhaus"* AND "bela"* AND "lugosi"*');
	assert.equal(buildFtsMatchQuery('   !!! '), '');
});

test('normalizeTag cleans tags cleanly', () => {
	assert.equal(normalizeTag('  E/ACC!! '), 'e/acc');
	assert.equal(normalizeTag('Omarchy Linux'), 'omarchy-linux');
});

test('validateAndNormalizePlaylist normalizes direct & bundle payloads and strips unsafe local tracks', () => {
	const res = validateAndNormalizePlaylist({
		title: 'Omarchy Techno Optimist Mix',
		description: 'Curated e/acc and synthwave reels.',
		authorHandle: '@djsquircle',
		tags: ['Omarchy', 'e/acc', 'omarchy'],
		items: [
			{
				id: 'yt-1',
				title: 'Bauhaus - Bela Lugosi',
				creator: 'Bauhaus',
				connector: 'youtube',
				sourceUri: 'https://www.youtube.com/watch?v=OMOKpcY12jI',
				durationSec: 570
			},
			{
				id: 'bad-local',
				title: 'Local Secret',
				sourceUri: 'file:///home/tony/secret.mp4'
			}
		]
	});
	assert.equal(res.ok, true);
	if (res.ok) {
		assert.equal(res.data.authorHandle, 'djsquircle');
		assert.equal(res.data.trackCount, 1);
		assert.deepEqual(res.data.tags, ['omarchy', 'e/acc']);
		assert.deepEqual(res.data.sourceDomains, ['www.youtube.com']);
		assert.equal(res.data.totalDurationSec, 570);
	}
});
