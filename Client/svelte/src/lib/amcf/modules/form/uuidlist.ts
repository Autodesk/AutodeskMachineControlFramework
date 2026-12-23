// UUID list helpers for the uuidlist form field. The rules mirror AMC::CUUIDList on the server,
// which stays authoritative: the field only gives early feedback before the OK event saves.

export interface UUIDListDeclaration {
	ordered: boolean;
	minitems: number;
	maxitems: number;
}

export interface UUIDListValidation {
	valid: boolean;
	message: string;
	itemErrors: Map<number, string>;
}

export const UUIDLIST_MAXITEMS = 65536;
export const NIL_UUID = '00000000-0000-0000-0000-000000000000';

const UUID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/;
const UUID_SEARCH = /[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}/gi;

export function resolveDeclaration (decl: Partial<UUIDListDeclaration> | undefined | null): UUIDListDeclaration {
	const maxitems = typeof decl?.maxitems === 'number' && decl.maxitems > 0 ? Math.min(decl.maxitems, UUIDLIST_MAXITEMS) : UUIDLIST_MAXITEMS;
	const minitems = typeof decl?.minitems === 'number' && decl.minitems > 0 ? Math.min(decl.minitems, maxitems) : 0;
	return { ordered: decl?.ordered === true, minitems, maxitems };
}

/** Returns the canonical lowercase form, or null if the text is not a single UUID. Surrounding braces are accepted. */
export function normalizeUUID (text: string): string | null {
	let t = String(text ?? '').trim();
	if (t.startsWith('{') && t.endsWith('}')) t = t.slice(1, -1).trim();
	t = t.toLowerCase();
	return UUID_PATTERN.test(t) ? t : null;
}

export function parseUUIDListJSON (json: string): string[] {
	if (String(json ?? '').trim() === '') return [];
	let parsed: unknown;
	try {
		parsed = JSON.parse(json);
	} catch {
		throw new Error('the stored value is not a JSON array of UUIDs');
	}
	if (!Array.isArray(parsed)) throw new Error('the stored value is not a JSON array of UUIDs');
	return parsed.map((entry, i) => {
		if (typeof entry !== 'string') throw new Error(`item ${i + 1} is not a string`);
		return entry;
	});
}

export function uuidListToJSON (items: string[]): string {
	return JSON.stringify(items);
}

/** Finds all UUIDs in free text (JSON, CSV, one per line, log output), in order of appearance, without duplicates. */
export function extractUUIDs (text: string): string[] {
	const found: string[] = [];
	const seen = new Set<string>();
	for (const match of String(text ?? '').matchAll(UUID_SEARCH)) {
		const uuid = match[0].toLowerCase();
		if (seen.has(uuid)) continue;
		seen.add(uuid);
		found.push(uuid);
	}
	return found;
}

export function arrangeItems (items: string[], decl: UUIDListDeclaration): string[] {
	return decl.ordered ? [...items] : [...items].sort();
}

/** Appends UUIDs that are not in the list yet. Nil UUIDs, duplicates and items over the limit are skipped and counted. */
export function mergeUUIDs (items: string[], incoming: string[], decl: UUIDListDeclaration): { items: string[]; added: number; skipped: number } {
	const result = [...items];
	const seen = new Set(items);
	let added = 0;
	let skipped = 0;
	for (const raw of incoming) {
		const uuid = normalizeUUID(raw);
		if (uuid === null || uuid === NIL_UUID || seen.has(uuid) || result.length >= decl.maxitems) {
			skipped++;
			continue;
		}
		seen.add(uuid);
		result.push(uuid);
		added++;
	}
	return { items: arrangeItems(result, decl), added, skipped };
}

export function validateUUIDList (items: string[], decl: UUIDListDeclaration): UUIDListValidation {
	const itemErrors = new Map<number, string>();
	const seen = new Map<string, number>();
	items.forEach((item, i) => {
		const uuid = normalizeUUID(item);
		if (uuid === null) itemErrors.set(i, `item ${i + 1} is not a valid UUID`);
		else if (uuid === NIL_UUID) itemErrors.set(i, `item ${i + 1} is the nil UUID`);
		else if (seen.has(uuid)) itemErrors.set(i, `item ${i + 1} duplicates item ${(seen.get(uuid) ?? 0) + 1}`);
		else seen.set(uuid, i);
	});

	let message = itemErrors.values().next().value ?? '';
	if (!message && items.length < decl.minitems) message = `at least ${decl.minitems} item${decl.minitems === 1 ? '' : 's'} required`;
	if (!message && items.length > decl.maxitems) message = `at most ${decl.maxitems} item${decl.maxitems === 1 ? '' : 's'} allowed`;
	return { valid: message === '', message, itemErrors };
}
