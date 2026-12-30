import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';

import { galleryProviderIds } from '../../server/src/gallery/model.ts';
import { gallerySelection } from '../../server/src/gallery/service.ts';
import { sampleJourneyPath } from '../../server/src/providers/journey-path.ts';

const repository = new URL('../../', import.meta.url);
const read = name => JSON.parse(readFileSync(new URL(name, repository), 'utf-8'));
const contract = read('shared/contracts/compatibility.json');
const golden = read('shared/fixtures/scenes-v1.json');

test('the versioned shared fixture reuses the D1001 weather payloads', () => {
    assert.equal(golden.version, contract.fixtureVersion);
    for (const item of golden.weather) {
        const response = read(item.fixture);
        assert.equal(response.payload.version, item.version, item.caseId);
        assert.equal(response.payload.current.temperature_c, item.temperatureC, item.caseId);
        assert.equal(response.payload.hourly.length, item.hourly, item.caseId);
        assert.equal(response.payload.daily.length, item.daily, item.caseId);
        assert.ok(Date.parse(response.observedAt) < Date.parse(response.expiresAt), item.caseId);
        if (item.localHour) {
            const hour = response.payload.hourly.find(sample => sample.time === item.localHour);
            assert.equal(hour?.precipitation_pct, item.probabilityPercent, item.caseId);
            assert.equal(hour?.is_day, item.daylight, item.caseId);
        }
    }
});

test('Gallery capability and provider restrictions match the Worker parser', () => {
    assert.deepEqual(galleryProviderIds, contract.worker.gallery.providerIds);
    for (const item of golden.gallery) {
        const query = item.query.replace('{allProviders}', galleryProviderIds.join(','))
            .replace('{syntheticArtwork}', 'a'.repeat(64));
        const selection = gallerySelection(new URLSearchParams(query), item.rotation);
        assert.equal(Boolean(selection), item.accepted, item.caseId);
        if (item.wikimedia) assert.equal(selection?.wikimedia, true, item.caseId);
    }
});

test('Journey preserves both ends and every segment boundary within the point budget', () => {
    let sequence = 0;
    const source = golden.journey.segmentLengths.map(length => Array.from({ length }, () => sequence++));
    const selected = sampleJourneyPath(source);
    const segments = [[]];
    for (const point of selected) {
        if (point === null) segments.push([]);
        else segments.at(-1).push(point);
    }
    assert.equal(segments.length, source.length);
    assert.ok(selected.length <= contract.worker.journey.maxSelectedPoints);
    assert.deepEqual(segments.map(segment => segment[0]), golden.journey.expectedFirst);
    assert.deepEqual(segments.map(segment => segment.at(-1)), golden.journey.expectedLast);
    assert.ok(segments.every(segment => segment.every((point, i) => i === 0 || point > segment[i - 1])));
    const crowded = sampleJourneyPath(Array.from({ length: 65 }, (_, index) => [index]));
    assert.equal(crowded[0], 0);
    assert.equal(crowded.at(-1), 64);
    assert.ok(crowded.length <= contract.worker.journey.maxSelectedPoints);
    assert.ok(crowded.every((point, index) => index % 2 ? point === null : point !== null));
});
