import test from 'node:test';
import assert from 'node:assert/strict';
import {
	isSafeMediaUrl,
	buildFtsMatchQuery,
	normalizeTag,
	slugify,
	validateAndNormalizePlaylist,
	validateRatingInput,
	validateCommentInput
} from '../src/validation.ts';

test('isSafeMediaUrl allows public https and blocks dangerous/private schemes', () => {
	assert.equal(isSafeMediaUrl('https://www.youtube.com/watch?v=dQw4w9WgXcQ'), true);
	assert.equal(isSafeMediaUrl('https://archive.org/details/earth-vs-the-flying-saucers-color'), true);
	assert.equal(isSafeMediaUrl('file:///etc/passwd'), false);
	assert.equal(isSafeMediaUrl('javascript:alert(1)'), false);
	assert.equal(isSafeMediaUrl('http://127.0.0.1:8080/video.mp4'), false);
	assert.equal(isSafeMediaUrl('http://192.168.1.50/stream.m3u8'), false);
	assert.equal(isSafeMediaUrl('http://localhost/test.mp4'), false);
	assert.equal(isSafeMediaUrl('https://user:pass@example.com/a.mp4'), false);
});

test('buildFtsMatchQuery sanitizes punctuation safely for FTS5', () => {
	assert.equal(buildFtsMatchQuery('Late 80s! Goth & Industrial?'), '"late"* AND "80s"* AND "goth"* AND "industrial"*');
	assert.equal(buildFtsMatchQuery('a'), '');
	assert.equal(buildFtsMatchQuery('  """ --  '), '');
});

test('normalizeTag cleans tags cleanly', () => {
	assert.equal(normalizeTag('  e/acc  '), 'e/acc');
	assert.equal(normalizeTag('Omarchy Linux!!'), 'omarchy-linux');
	assert.equal(normalizeTag('---e/acc---'), 'e/acc');
	assert.equal(normalizeTag('-'.repeat(50000)), '');
	assert.equal(slugify('---Hello World---'), 'hello-world');
	assert.equal(slugify('-'.repeat(50000)), 'playlist');
});

test('validateAndNormalizePlaylist normalizes full metadata & strips unsafe local tracks', () => {
	const result = validateAndNormalizePlaylist({
		title: '  e/acc Synthwave Nights  ',
		subtitle: 'Late-night builder transmissions',
		description: 'High-signal music videos for late-night shipping.',
		genre: 'e/acc & Future',
		mood: 'Visionary',
		language: 'en',
		curatorNote: 'Best played in Lunar Ambient mode.',
		authorHandle: '@djsquircle',
		tags: ['e/acc', 'Omarchy', 'e/acc'],
		featured: true,
		featuredRank: 1,
		items: [
			{
				title: 'Safe Track',
				creator: 'Creator A',
				connector: 'youtube',
				sourceUri: 'https://www.youtube.com/watch?v=abc12345678',
				durationSec: 210
			},
			{
				title: 'Unsafe Local File',
				sourceUri: 'file:///home/user/secret.mp4',
				durationSec: 60
			}
		]
	});
	assert.equal(result.ok, true);
	if (result.ok) {
		assert.equal(result.data.title, 'e/acc Synthwave Nights');
		assert.equal(result.data.subtitle, 'Late-night builder transmissions');
		assert.equal(result.data.genre, 'e/acc & Future');
		assert.equal(result.data.mood, 'Visionary');
		assert.equal(result.data.curatorNote, 'Best played in Lunar Ambient mode.');
		assert.equal(result.data.authorHandle, 'djsquircle');
		assert.equal(result.data.trackCount, 1);
		assert.equal(result.data.totalDurationSec, 210);
		assert.equal(result.data.featured, true);
		assert.equal(result.data.featuredRank, 1);
		assert.deepEqual(result.data.tags, ['e/acc', 'omarchy']);
		assert.deepEqual(result.data.sourceDomains, ['www.youtube.com']);
	}
});

test('validateRatingInput enforces integer 1..5', () => {
	assert.deepEqual(validateRatingInput({ score: 5 }), { ok: true, score: 5 });
	assert.deepEqual(validateRatingInput({ score: 1 }), { ok: true, score: 1 });
	assert.equal(validateRatingInput({ score: 0 }).ok, false);
	assert.equal(validateRatingInput({ score: 6 }).ok, false);
	assert.equal(validateRatingInput({ score: 3.5 }).ok, false);
	assert.equal(validateRatingInput({}).ok, false);
});

test('validateCommentInput trims and enforces length limits', () => {
	const ok = validateCommentInput({ body: '  Killer transition from track 2 to 3!\n\nLoved it.  ', authorHandle: '@tony' });
	assert.equal(ok.ok, true);
	if (ok.ok) {
		assert.equal(ok.data.authorHandle, 'tony');
		assert.equal(ok.data.body, 'Killer transition from track 2 to 3!\n\nLoved it.');
	}
	assert.equal(validateCommentInput({ body: 'a' }).ok, false);
	assert.equal(validateCommentInput({ body: '   ' }).ok, false);
});

test('validateAndNormalizePlaylist accepts omarchy-rocks://, omarchyrocks://, aimvc://, and omarchytv:// share URIs', () => {
	const base = {
		title: 'Omarchy Rocks Showcase',
		items: [{ title: 'Track 1', sourceUri: 'https://www.youtube.com/watch?v=abc12345678', durationSec: 120 }]
	};
	for (const scheme of ['omarchy-rocks://', 'omarchyrocks://', 'aimvc://', 'omarchytv://']) {
		const uri = `${scheme}playlist?v=1&d=eJxLSk0FAA`;
		const res = validateAndNormalizePlaylist({ ...base, shareUri: uri });
		assert.equal(res.ok, true);
		if (res.ok) assert.equal(res.data.shareUri, uri);
	}
	const bad = validateAndNormalizePlaylist({ ...base, shareUri: 'javascript://playlist?v=1&d=abc' });
	assert.equal(bad.ok, true);
	if (bad.ok) assert.equal(bad.data.shareUri, '');
});
