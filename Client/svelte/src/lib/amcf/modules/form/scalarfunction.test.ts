// @ts-nocheck -- run by `node --experimental-strip-types --test`; the project has no @types/node.
import { test } from 'node:test';
import assert from 'node:assert/strict';

import {
	parseScalarFunctionJSON, scalarfunctionToJSON, validateScalarFunction, evaluateScalarFunction, isInvertible, evaluateInverse,
	parsePastedTable, formatNumber, formatServerNumber, niceTicks
} from './scalarfunction.ts';

test('axis ticks are round numbers within the range', () => {
	assert.deepEqual(niceTicks(0, 100, 5), [0, 20, 40, 60, 80, 100]);
	assert.deepEqual(niceTicks(-0.05, 1.05, 5), [0, 0.2, 0.4, 0.6, 0.8, 1]);
	assert.deepEqual(niceTicks(3, 3, 5), [3]);
});

const base = {
	spanxdomain: false, monotonicity: 'none', tolerance: 0, interpolation: 'linear', extrapolation: 'clamp',
	fixedx: false, minpoints: 2, maxpoints: 4096, xcaption: 'Power', ycaption: 'Output', xunit: '%', yunit: 'W', defaultpoints: []
};

test('JSON round trip keeps the numbers as given', () => {
	const points = parseScalarFunctionJSON('[[0,0],[5,1.27],[100,18]]');
	assert.deepEqual(points, [[0, 0], [5, 1.27], [100, 18]]);
	assert.equal(scalarfunctionToJSON(points), '[[0,0],[5,1.27],[100,18]]');
	assert.deepEqual(parseScalarFunctionJSON(''), []);
});

test('invalid JSON reports the server messages', () => {
	assert.throws(() => parseScalarFunctionJSON('{'), /a scalar function must be a JSON array of \[x, y\] pairs/);
	assert.throws(() => parseScalarFunctionJSON('[[0,0],[1]]'), /point 2: expected a pair of numbers \[x, y\]/);
});

test('x must strictly increase', () => {
	const r = validateScalarFunction([[0, 0], [5, 1], [5, 2], [4, 3]], base);
	assert.equal(r.valid, false);
	assert.equal(r.message, 'point 3: x must be larger than the x of the previous point');
	assert.deepEqual([...r.rowErrors.keys()], [2, 3]);
});

test('point count limits', () => {
	assert.equal(validateScalarFunction([[0, 0]], base).message, 'the scalar function needs at least 2 points, but has 1');
	assert.equal(validateScalarFunction([[0, 0], [1, 1], [2, 2]], { ...base, maxpoints: 2 }).message, 'the scalar function allows at most 2 points, but has 3');
	assert.equal(validateScalarFunction([], base).message, 'a scalar function needs at least one point');
});

test('fixed set points', () => {
	const decl = { ...base, fixedx: true, defaultpoints: [[0, 0], [50, 1], [100, 2]] };
	assert.equal(validateScalarFunction([[0, 0], [100, 2]], decl).message, 'the set points are fixed: the scalar function must have exactly 3 points');
	const r = validateScalarFunction([[0, 0], [55, 1], [100, 2]], decl);
	assert.equal(r.message, 'point 2: the set points are fixed, x must be 50');
	assert.ok(validateScalarFunction([[0, 0], [50 + 1e-12, 1], [100, 2]], decl).valid);
});

test('limits and domain span', () => {
	const decl = { ...base, xmin: 0, xmax: 100, ymin: 0, ymax: 20, spanxdomain: true };
	assert.equal(validateScalarFunction([[-1, 0], [100, 1]], decl).message, 'point 1: x is below the minimum of 0');
	assert.equal(validateScalarFunction([[0, 0], [100, 21]], decl).message, 'point 2: y is above the maximum of 20');
	assert.equal(validateScalarFunction([[1, 0], [100, 1]], decl).message, 'the first point must lie on x = 0');
	assert.equal(validateScalarFunction([[0, 0], [90, 1]], decl).message, 'the last point must lie on x = 100');
	assert.equal(validateScalarFunction([[0, 0], [100, 0.5]], { ...decl, ymin: 0.75 }).message, 'point 1: y is below the minimum of 0.75');
});

test('strict monotonicity keeps the server message and adds a hint per row', () => {
	const decl = { ...base, monotonicity: 'strictlyincreasing', tolerance: 0.1 };
	const r = validateScalarFunction([[50, 13], [55, 13.6], [60, 13.55], [65, 13.62]], decl);
	assert.equal(r.message, 'point 3: y must increase by at least 0.1');
	assert.equal(r.rowErrors.get(2), 'point 3: y must increase by at least 0.1 (13.55 W at 60 % is not above 13.6 W at 55 %)');
	assert.ok(r.rowErrors.has(3));
	assert.equal(validateScalarFunction([[0, 1], [1, 2]], { ...base, monotonicity: 'decreasing' }).message, 'point 2: y must not increase');
	assert.equal(validateScalarFunction([[0, 2], [1, 1]], { ...base, monotonicity: 'increasing' }).message, 'point 2: y must not decrease');
	assert.equal(validateScalarFunction([[0, 2], [1, 2]], { ...base, monotonicity: 'strictlydecreasing' }).message, 'point 2: y must decrease by at least 0');
});

test('evaluation with interpolation and extrapolation', () => {
	const points = [[0, 0], [10, 10], [20, 30]];
	assert.equal(evaluateScalarFunction(points, base, 5), 5);
	assert.equal(evaluateScalarFunction(points, base, 15), 20);
	assert.equal(evaluateScalarFunction(points, base, 30), 30);
	assert.equal(evaluateScalarFunction(points, { ...base, extrapolation: 'linear' }, 30), 50);
	assert.ok(Number.isNaN(evaluateScalarFunction(points, { ...base, extrapolation: 'error' }, -1)));
	assert.equal(evaluateScalarFunction(points, { ...base, interpolation: 'step' }, 15), 10);
	assert.equal(evaluateScalarFunction(points, { ...base, interpolation: 'step' }, 20), 30);
});

test('inverse evaluation', () => {
	const points = [[0, 0], [10, 10], [20, 30]];
	const decl = { ...base, monotonicity: 'strictlyincreasing' };
	assert.equal(isInvertible(points, base), false);
	assert.equal(isInvertible(points, decl), true);
	assert.equal(evaluateInverse(points, decl, 20), 15);
	assert.ok(Number.isNaN(evaluateInverse(points, decl, 31)));
	assert.equal(isInvertible([[0, 0], [1, 1], [2, 1]], decl), false);
});

test('paste: tab separated with decimal comma and header', () => {
	const r = parsePastedTable('Power\tOutput\n0\t0\n5\t1,27\n100\t18\n', null);
	assert.deepEqual(r, { points: [[0, 0], [5, 1.27], [100, 18]] });
});

test('paste: semicolon separated with decimal comma', () => {
	assert.deepEqual(parsePastedTable('x;y\r\n0;0,5\r\n10;2,25', null), { points: [[0, 0.5], [10, 2.25]] });
});

test('paste: comma separated uses decimal points', () => {
	assert.deepEqual(parsePastedTable('x,y\n0,0.5\n10,2.25\n', null), { points: [[0, 0.5], [10, 2.25]] });
});

test('paste: rows are never sorted', () => {
	assert.deepEqual(parsePastedTable('10\t1\n0\t0', null), { points: [[10, 1], [0, 0]] });
});

test('paste: one column of y values for fixed set points, also with decimal commas', () => {
	assert.deepEqual(parsePastedTable('1\n2\n3', [0, 50, 100]), { points: [[0, 1], [50, 2], [100, 3]] });
	assert.deepEqual(parsePastedTable('1,5\n2,5\n3,5', [0, 50, 100]), { points: [[0, 1.5], [50, 2.5], [100, 3.5]] });
	assert.ok('error' in parsePastedTable('1\n2', [0, 50, 100]));
	assert.ok('error' in parsePastedTable('1\n2', null));
});

test('paste: two columns for fixed set points must match x', () => {
	assert.deepEqual(parsePastedTable('0\t1\n50\t2', [0, 50]), { points: [[0, 1], [50, 2]] });
	const r = parsePastedTable('0\t1\n55\t2', [0, 50]);
	assert.equal(r.error, 'row 2: x = 55 does not match the fixed set point 50');
});

test('paste: garbage after data is an error', () => {
	assert.ok('error' in parsePastedTable('0\t1\nabc\t2', null));
	assert.ok('error' in parsePastedTable('hello world', null));
});

test('number formatting', () => {
	assert.equal(formatNumber(1.2700000001), '1.27');
	assert.equal(formatNumber(0.000123456789), '0.000123457');
	assert.equal(formatNumber(100), '100');
	assert.equal(formatServerNumber(0.75), '0.75');
	assert.equal(formatServerNumber(0.1 + 0.2), '0.30000000000000004');
	assert.equal(formatServerNumber(1e-5), '1e-05');
	assert.equal(formatServerNumber(1.5e20), '1.5e+20');
	assert.equal(formatServerNumber(123456), '123456');
});
