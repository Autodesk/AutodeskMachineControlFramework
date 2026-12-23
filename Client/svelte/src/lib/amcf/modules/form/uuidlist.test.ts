// @ts-nocheck -- run by `node --experimental-strip-types --test`; the project has no @types/node.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import {
	resolveDeclaration, normalizeUUID, parseUUIDListJSON, uuidListToJSON, extractUUIDs, arrangeItems, mergeUUIDs, validateUUIDList, NIL_UUID
} from './uuidlist.ts';

const A = '3f2a6c1e-0b7d-4a8e-9c21-5d4e6f708192';
const B = '7d1e2f30-4a5b-4c6d-8e9f-a0b1c2d3e4f5';
const C = '00e1d2c3-b4a5-4697-8879-6a5b4c3d2e1f';

test('declaration defaults and clamping', () => {
	assert.deepEqual(resolveDeclaration(undefined), { ordered: false, minitems: 0, maxitems: 65536 });
	assert.deepEqual(resolveDeclaration({ ordered: true, minitems: 5, maxitems: 3 }), { ordered: true, minitems: 3, maxitems: 3 });
});

test('normalization accepts case and braces, rejects other forms', () => {
	assert.equal(normalizeUUID(` ${A.toUpperCase()} `), A);
	assert.equal(normalizeUUID(`{${A}}`), A);
	assert.equal(normalizeUUID(A.replaceAll('-', '')), null);
	assert.equal(normalizeUUID('not-a-uuid'), null);
	assert.equal(normalizeUUID(''), null);
});

test('stored JSON round trip', () => {
	assert.deepEqual(parseUUIDListJSON(''), []);
	assert.deepEqual(parseUUIDListJSON(`["${A}","${B}"]`), [A, B]);
	assert.equal(uuidListToJSON([A, B]), `["${A}","${B}"]`);
	assert.throws(() => parseUUIDListJSON('{}'), /JSON array/);
	assert.throws(() => parseUUIDListJSON('[1]'), /item 1/);
});

test('extracting from pasted text keeps order and drops duplicates', () => {
	const text = `id;name\n${B};second\n${A.toUpperCase()};first\n"${B}"`;
	assert.deepEqual(extractUUIDs(text), [B, A]);
	assert.deepEqual(extractUUIDs('nothing here'), []);
});

test('unordered lists are sorted, ordered lists keep their order', () => {
	assert.deepEqual(arrangeItems([B, A, C], { ordered: false, minitems: 0, maxitems: 10 }), [C, A, B]);
	assert.deepEqual(arrangeItems([B, A, C], { ordered: true, minitems: 0, maxitems: 10 }), [B, A, C]);
});

test('merging skips duplicates, nil, invalid and items over the limit', () => {
	const decl = { ordered: true, minitems: 0, maxitems: 3 };
	const result = mergeUUIDs([A], [A, NIL_UUID, 'junk', B, C, '11111111-2222-4333-8444-555555555555'], decl);
	assert.deepEqual(result.items, [A, B, C]);
	assert.equal(result.added, 2);
	assert.equal(result.skipped, 4);
});

test('validation reports item errors before count limits', () => {
	const decl = { ordered: true, minitems: 2, maxitems: 3 };
	assert.equal(validateUUIDList([A, B], decl).valid, true);
	assert.match(validateUUIDList([A], decl).message, /at least 2 items/);
	assert.match(validateUUIDList([A, B, C, '11111111-2222-4333-8444-555555555555'], decl).message, /at most 3 items/);

	const duplicate = validateUUIDList([A, A], decl);
	assert.equal(duplicate.valid, false);
	assert.equal(duplicate.itemErrors.get(1), 'item 2 duplicates item 1');
	assert.match(validateUUIDList([NIL_UUID, A], decl).message, /nil UUID/);
});
