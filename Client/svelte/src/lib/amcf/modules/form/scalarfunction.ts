// Client-side mirror of the server scalar function rules (Implementation/Core/amc_scalarfunction.cpp).
// The server stays authoritative; messages are kept identical so the user sees the same text in both places.

export type ScalarFunctionPoint = [number, number];

export type ScalarFunctionMonotonicity = 'none' | 'increasing' | 'strictlyincreasing' | 'decreasing' | 'strictlydecreasing';
export type ScalarFunctionInterpolation = 'linear' | 'step';
export type ScalarFunctionExtrapolation = 'clamp' | 'linear' | 'error';

export interface ScalarFunctionDeclaration {
	xmin?: number;
	xmax?: number;
	ymin?: number;
	ymax?: number;
	spanxdomain: boolean;
	monotonicity: ScalarFunctionMonotonicity;
	tolerance: number;
	interpolation: ScalarFunctionInterpolation;
	extrapolation: ScalarFunctionExtrapolation;
	fixedx: boolean;
	minpoints: number;
	maxpoints: number;
	xcaption: string;
	ycaption: string;
	xunit: string;
	yunit: string;
	defaultpoints: ScalarFunctionPoint[];
}

export interface ScalarFunctionValidation {
	valid: boolean;
	message: string;
	rowErrors: Map<number, string>;
}

export const SCALARFUNCTION_MAXPOINTS = 4096;
export const SCALARFUNCTION_DEFAULTMINPOINTS = 2;
const FIXEDX_RELATIVE_EPSILON = 1.0e-9;

function pointCaption(index: number): string {
	return `point ${index + 1}`;
}

export function scalarfunctionValuesAreEqual(a: number, b: number): boolean {
	const scale = Math.max(1.0, Math.abs(a), Math.abs(b));
	return Math.abs(a - b) <= FIXEDX_RELATIVE_EPSILON * scale;
}

function hasLimit(v: unknown): v is number {
	return typeof v === 'number' && Number.isFinite(v);
}

function formatG(v: number, precision: number): string {
	const [mantissa, exponentText] = v.toExponential(precision - 1).split('e');
	const exponent = parseInt(exponentText, 10);
	const stripZeros = (s: string) => (s.includes('.') ? s.replace(/0+$/, '').replace(/\.$/, '') : s);
	if (exponent < -4 || exponent >= precision) {
		const abs = Math.abs(exponent);
		return `${stripZeros(mantissa)}e${exponent < 0 ? '-' : '+'}${abs < 10 ? '0' : ''}${abs}`;
	}
	return stripZeros(v.toFixed(precision - 1 - exponent));
}

/** Number formatting of the server messages (printf "%.15g", falling back to "%.17g" when not round-tripping). */
export function formatServerNumber(v: number): string {
	if (v === 0) return '0';
	if (!Number.isFinite(v)) return String(v);
	const short = formatG(v, 15);
	return Number(short) === v ? short : formatG(v, 17);
}

/** Display formatting: up to 6 significant decimals, no trailing zeros. */
export function formatNumber(v: number): string {
	if (!Number.isFinite(v)) return '–';
	if (v === 0) return '0';
	const text = Math.abs(v) < 1 ? v.toPrecision(6) : v.toFixed(6);
	return String(Number(text));
}

export function parseScalarFunctionJSON(value: string): ScalarFunctionPoint[] {
	if (value === undefined || value === null || String(value).trim() === '') return [];

	const arrayMessage = 'a scalar function must be a JSON array of [x, y] pairs';
	let document: unknown;
	try {
		document = JSON.parse(String(value));
	} catch {
		throw new Error(arrayMessage);
	}
	if (!Array.isArray(document)) throw new Error(arrayMessage);

	return document.map((entry: unknown, index: number): ScalarFunctionPoint => {
		if (!Array.isArray(entry) || entry.length !== 2 || typeof entry[0] !== 'number' || typeof entry[1] !== 'number')
			throw new Error(`${pointCaption(index)}: expected a pair of numbers [x, y]`);
		return [entry[0], entry[1]];
	});
}

export function scalarfunctionToJSON(points: ScalarFunctionPoint[]): string {
	return JSON.stringify(points.map((p) => [p[0], p[1]]));
}

function withUnit(v: number, unit: string): string {
	return unit ? `${formatNumber(v)} ${unit}` : formatNumber(v);
}

export function validateScalarFunction(points: ScalarFunctionPoint[], decl: Partial<ScalarFunctionDeclaration>): ScalarFunctionValidation {
	const rowErrors = new Map<number, string>();
	let message = '';

	const fail = (text: string, row?: number, hint?: string) => {
		if (!message) message = text;
		if (row !== undefined && !rowErrors.has(row)) rowErrors.set(row, hint ? `${text} (${hint})` : text);
	};

	const count = points.length;
	const xunit = decl.xunit || '';
	const yunit = decl.yunit || '';

	// (1) basic rules
	if (count === 0) fail('a scalar function needs at least one point');
	if (count > SCALARFUNCTION_MAXPOINTS) fail(`a scalar function allows at most ${SCALARFUNCTION_MAXPOINTS} points`);
	for (let i = 0; i < count; i++) {
		const [x, y] = points[i];
		if (!Number.isFinite(x) || !Number.isFinite(y)) fail(`${pointCaption(i)}: x and y must be finite numbers`, i);
		if (i > 0 && x <= points[i - 1][0]) fail(`${pointCaption(i)}: x must be larger than the x of the previous point`, i);
	}

	// (2) point count
	const minPoints = typeof decl.minpoints === 'number' ? decl.minpoints : SCALARFUNCTION_DEFAULTMINPOINTS;
	const maxPoints = typeof decl.maxpoints === 'number' ? decl.maxpoints : SCALARFUNCTION_MAXPOINTS;
	if (count < minPoints) fail(`the scalar function needs at least ${minPoints} points, but has ${count}`);
	if (count > maxPoints) fail(`the scalar function allows at most ${maxPoints} points, but has ${count}`);

	// (3) fixed set points
	const fixed = decl.fixedx && Array.isArray(decl.defaultpoints) ? decl.defaultpoints : [];
	if (fixed.length > 0) {
		if (count !== fixed.length) {
			fail(`the set points are fixed: the scalar function must have exactly ${fixed.length} points`);
		} else {
			for (let i = 0; i < count; i++) {
				if (!scalarfunctionValuesAreEqual(points[i][0], fixed[i][0]))
					fail(`${pointCaption(i)}: the set points are fixed, x must be ${formatServerNumber(fixed[i][0])}`, i);
			}
		}
	}

	// (4) limits
	for (let i = 0; i < count; i++) {
		const [x, y] = points[i];
		if (hasLimit(decl.xmin) && x < decl.xmin) fail(`${pointCaption(i)}: x is below the minimum of ${formatServerNumber(decl.xmin)}`, i);
		if (hasLimit(decl.xmax) && x > decl.xmax) fail(`${pointCaption(i)}: x is above the maximum of ${formatServerNumber(decl.xmax)}`, i);
		if (hasLimit(decl.ymin) && y < decl.ymin) fail(`${pointCaption(i)}: y is below the minimum of ${formatServerNumber(decl.ymin)}`, i);
		if (hasLimit(decl.ymax) && y > decl.ymax) fail(`${pointCaption(i)}: y is above the maximum of ${formatServerNumber(decl.ymax)}`, i);
	}

	// (5) domain span
	if (decl.spanxdomain && count > 0) {
		if (hasLimit(decl.xmin) && !scalarfunctionValuesAreEqual(points[0][0], decl.xmin))
			fail(`the first point must lie on x = ${formatServerNumber(decl.xmin)}`, 0);
		if (hasLimit(decl.xmax) && !scalarfunctionValuesAreEqual(points[count - 1][0], decl.xmax))
			fail(`the last point must lie on x = ${formatServerNumber(decl.xmax)}`, count - 1);
	}

	// (6) monotonicity
	const tolerance = typeof decl.tolerance === 'number' ? decl.tolerance : 0;
	for (let i = 1; i < count; i++) {
		const [x0, y0] = points[i - 1];
		const [x1, y1] = points[i];
		const dy = y1 - y0;
		const here = `${withUnit(y1, yunit)} at ${withUnit(x1, xunit)}`;
		const before = `${withUnit(y0, yunit)} at ${withUnit(x0, xunit)}`;
		switch (decl.monotonicity) {
			case 'increasing':
				if (dy < 0) fail(`${pointCaption(i)}: y must not decrease`, i, `${here} is below ${before}`);
				break;
			case 'strictlyincreasing':
				if (dy <= 0 || dy < tolerance)
					fail(`${pointCaption(i)}: y must increase by at least ${formatServerNumber(tolerance)}`, i,
						dy <= 0 ? `${here} is not above ${before}` : `${here} is only ${withUnit(dy, yunit)} above ${before}`);
				break;
			case 'decreasing':
				if (dy > 0) fail(`${pointCaption(i)}: y must not increase`, i, `${here} is above ${before}`);
				break;
			case 'strictlydecreasing':
				if (dy >= 0 || -dy < tolerance)
					fail(`${pointCaption(i)}: y must decrease by at least ${formatServerNumber(tolerance)}`, i,
						dy >= 0 ? `${here} is not below ${before}` : `${here} is only ${withUnit(-dy, yunit)} below ${before}`);
				break;
			default:
				break;
		}
	}

	return { valid: message === '', message, rowErrors };
}

/** Index i with x[i] <= x < x[i+1], restricted to [0, count - 2]. Requires at least two points. */
function findSegment(points: ScalarFunctionPoint[], x: number): number {
	let low = 0;
	let high = points.length;
	while (low < high) {
		const mid = (low + high) >> 1;
		if (x < points[mid][0]) high = mid;
		else low = mid + 1;
	}
	return Math.min(Math.max(low - 1, 0), points.length - 2);
}

export function evaluateScalarFunction(points: ScalarFunctionPoint[], decl: Partial<ScalarFunctionDeclaration>, x: number): number {
	const count = points.length;
	if (count === 0 || !Number.isFinite(x)) return NaN;

	const first = points[0];
	const last = points[count - 1];
	const linear = decl.interpolation !== 'step';

	if (x < first[0] || x > last[0]) {
		if (decl.extrapolation === 'error') return NaN;
		if (decl.extrapolation === 'linear' && count >= 2 && linear) {
			const p0 = x < first[0] ? points[0] : points[count - 2];
			const p1 = x < first[0] ? points[1] : points[count - 1];
			return p0[1] + ((x - p0[0]) * (p1[1] - p0[1])) / (p1[0] - p0[0]);
		}
		return x < first[0] ? first[1] : last[1];
	}

	if (count === 1) return first[1];

	const segment = findSegment(points, x);
	const p0 = points[segment];
	const p1 = points[segment + 1];
	if (!linear) return x >= p1[0] ? p1[1] : p0[1];
	return p0[1] + ((x - p0[0]) * (p1[1] - p0[1])) / (p1[0] - p0[0]);
}

export function isInvertible(points: ScalarFunctionPoint[], decl: Partial<ScalarFunctionDeclaration>): boolean {
	if (points.length < 2 || decl.interpolation === 'step') return false;
	const increasing = decl.monotonicity === 'strictlyincreasing';
	if (!increasing && decl.monotonicity !== 'strictlydecreasing') return false;
	for (let i = 1; i < points.length; i++) {
		const dy = points[i][1] - points[i - 1][1];
		if (!Number.isFinite(dy) || (increasing ? dy <= 0 : dy >= 0)) return false;
	}
	return true;
}

/** x for a given y on an invertible scalar function; NaN outside the range of y values or when not invertible. */
export function evaluateInverse(points: ScalarFunctionPoint[], decl: Partial<ScalarFunctionDeclaration>, y: number): number {
	if (!Number.isFinite(y) || !isInvertible(points, decl)) return NaN;
	for (let i = 1; i < points.length; i++) {
		const [x0, y0] = points[i - 1];
		const [x1, y1] = points[i];
		if (y >= Math.min(y0, y1) && y <= Math.max(y0, y1)) return x0 + ((y - y0) * (x1 - x0)) / (y1 - y0);
	}
	return NaN;
}

/** Roughly `count` evenly spaced round axis ticks (steps of 1, 2 or 5 times a power of ten) within [min, max]. */
export function niceTicks(min: number, max: number, count: number = 5): number[] {
	const span = max - min;
	if (!Number.isFinite(span) || span <= 0) return Number.isFinite(min) ? [min] : [];
	const raw = span / count;
	const magnitude = Math.pow(10, Math.floor(Math.log10(raw)));
	const normalized = raw / magnitude;
	const step = (normalized < 1.5 ? 1 : normalized < 3 ? 2 : normalized < 7 ? 5 : 10) * magnitude;
	const ticks: number[] = [];
	for (let v = Math.ceil(min / step) * step; v <= max + step * 1e-9; v += step) ticks.push(Number(v.toPrecision(12)));
	return ticks;
}

type ColumnSeparator = '\t' | ';' | ',' | 'whitespace';

function splitFields(line: string, separator: ColumnSeparator): string[] {
	if (separator === 'whitespace') return line.trim().split(/\s+/);
	const fields = line.split(separator).map((f) => f.trim());
	while (fields.length > 1 && fields[fields.length - 1] === '') fields.pop();
	return fields;
}

/** Parses one number as typed or pasted; with decimalComma a single ',' is read as the decimal separator. */
export function parseNumberText(field: string, decimalComma: boolean = true): number | null {
	let text = field.trim();
	if (text.length >= 2 && text.startsWith('"') && text.endsWith('"')) text = text.slice(1, -1).trim();
	if (decimalComma) {
		if ((text.match(/,/g) || []).length > 1) return null;
		text = text.replace(',', '.');
	}
	if (!/^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/.test(text)) return null;
	const v = Number(text);
	return Number.isFinite(v) ? v : null;
}

function shorten(text: string): string {
	const t = text.trim();
	return t.length > 40 ? `${t.slice(0, 40)}…` : t;
}

function parseTableWith(lines: string[], separator: ColumnSeparator, decimalComma: boolean, fixedX: number[] | null): { points: ScalarFunctionPoint[] } | { error: string } {
	const rows: number[][] = [];
	let columns = 0;

	for (let lineIndex = 0; lineIndex < lines.length; lineIndex++) {
		const line = lines[lineIndex];
		if (line.trim() === '') continue;

		const values = splitFields(line, separator).map((f) => parseNumberText(f, decimalComma));
		if (values.some((v) => v === null)) {
			if (rows.length === 0) continue;
			return { error: `line ${lineIndex + 1}: "${shorten(line)}" is not a row of numbers` };
		}
		if (values.length > 2) return { error: `line ${lineIndex + 1}: expected 2 columns (x and y), but found ${values.length}` };
		if (columns === 0) columns = values.length;
		else if (values.length !== columns) return { error: `line ${lineIndex + 1}: expected ${columns} column${columns === 1 ? '' : 's'}, but found ${values.length}` };
		rows.push(values as number[]);
	}

	if (rows.length === 0) return { error: 'no rows of numbers found' };

	if (columns === 1) {
		if (!fixedX) return { error: 'two columns (x and y) are required' };
		if (rows.length !== fixedX.length)
			return { error: `expected ${fixedX.length} y values, one per fixed set point, but found ${rows.length}` };
		return { points: rows.map((r, i): ScalarFunctionPoint => [fixedX[i], r[0]]) };
	}

	if (fixedX) {
		if (rows.length !== fixedX.length)
			return { error: `the set points are fixed: expected ${fixedX.length} rows, but found ${rows.length}` };
		for (let i = 0; i < rows.length; i++) {
			if (!scalarfunctionValuesAreEqual(rows[i][0], fixedX[i]))
				return { error: `row ${i + 1}: x = ${formatNumber(rows[i][0])} does not match the fixed set point ${formatNumber(fixedX[i])}` };
		}
	}

	return { points: rows.map((r): ScalarFunctionPoint => [r[0], r[1]]) };
}

/**
 * Parses spreadsheet, CSV or measurement-device text into scalar function points. Rows are returned as given,
 * never sorted or merged, so validation can report problems.
 */
export function parsePastedTable(text: string, fixedX: number[] | null): { points: ScalarFunctionPoint[] } | { error: string } {
	const lines = String(text ?? '').replace(/^\uFEFF/, '').split(/\r\n|\n|\r/);

	const candidates: { separator: ColumnSeparator; decimalComma: boolean }[] = [];
	if (lines.some((l) => l.includes('\t'))) candidates.push({ separator: '\t', decimalComma: true });
	else if (lines.some((l) => l.includes(';'))) candidates.push({ separator: ';', decimalComma: true });
	else if (lines.some((l) => l.includes(','))) {
		candidates.push({ separator: ',', decimalComma: false });
		// A single column with decimal commas, or space-separated columns with decimal commas
		candidates.push({ separator: 'whitespace', decimalComma: true });
	} else candidates.push({ separator: 'whitespace', decimalComma: true });

	let firstResult: { points: ScalarFunctionPoint[] } | { error: string } | null = null;
	for (const candidate of candidates) {
		const result = parseTableWith(lines, candidate.separator, candidate.decimalComma, fixedX);
		if ('points' in result) return result;
		if (!firstResult) firstResult = result;
	}
	return firstResult ?? { error: 'no rows of numbers found' };
}
