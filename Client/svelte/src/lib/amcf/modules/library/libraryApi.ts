import { NIL_UUID, type LibraryGroup, type LibraryLoadedVersion, type LibraryParameterType } from './libraryTypes';

export const CUSTOM_NAME_PATTERN = /^[A-Za-z_][A-Za-z0-9_]*$/;
export const CUSTOM_NAME_MAXLENGTH = 128;

const INTEGER_PATTERN = /^[+-]?\d+$/;
const DOUBLE_PATTERN = /^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/;

export class LibraryApi {
	#getApp: () => any;
	#getModuleUUID: () => string;

	constructor(getApp: () => any, getModuleUUID: () => string) {
		this.#getApp = getApp;
		this.#getModuleUUID = getModuleUUID;
	}

	async get<T>(subURL: string): Promise<T> {
		const response = await this.#getApp().axiosGetRequest(subURL);
		return response.data as T;
	}

	async post<T>(requestType: string, payload: Record<string, unknown>): Promise<T> {
		const response = await this.#getApp().axiosPostRequest(`/widget/${this.#getModuleUUID()}/${requestType}`, payload);
		return response.data as T;
	}

	errorText(err: any): string {
		const data = err?.response?.data;
		if (data && typeof data.message === 'string') return data.message;
		const app = this.#getApp();
		if (app?.extractErrorMessage) return app.extractErrorMessage(err);
		return String(err?.message ?? err);
	}

	imageURL(icon: string): string {
		const app = this.#getApp();
		return app?.getImageURL ? app.getImageURL(icon) : '';
	}
}

export function isUngrouped(groupUUID: string | undefined): boolean {
	return !groupUUID || groupUUID === NIL_UUID;
}

export function sortGroups(groups: LibraryGroup[]): LibraryGroup[] {
	return [...groups].sort((a, b) => a.sortorder - b.sortorder || a.name.localeCompare(b.name));
}

// The stored version a loaded version is based on; a migrated version is only in memory and refers to its source.
export function storedVersionUUID(version: LibraryLoadedVersion): string {
	if (version.uuid) return version.uuid;
	return version.sourceuuid ?? '';
}

export function sanitizeFileName(name: string): string {
	const sanitized = name.replace(/[^A-Za-z0-9._-]/g, '_');
	return sanitized === '' ? 'entry' : sanitized;
}

export function downloadXML(fileName: string, xml: string): void {
	const blob = new Blob([xml], { type: 'application/xml' });
	const url = URL.createObjectURL(blob);
	const link = document.createElement('a');
	link.href = url;
	link.download = fileName;
	link.click();
	URL.revokeObjectURL(url);
}

export function formatDate(ts: string): string {
	if (!ts) return '';
	try {
		const d = new Date(ts.replace(' UTC', 'Z').replace('Z UTC', 'Z'));
		if (Number.isNaN(d.getTime())) return ts;
		return d.toLocaleString([], { dateStyle: 'short', timeStyle: 'short' });
	} catch {
		return ts;
	}
}

export function isNumericType(type: LibraryParameterType): boolean {
	return type === 'integer' || type === 'double';
}

export function isValidNumber(type: LibraryParameterType, value: string): boolean {
	const trimmed = value.trim();
	if (type === 'integer') return INTEGER_PATTERN.test(trimmed);
	if (type === 'double') return DOUBLE_PATTERN.test(trimmed);
	return true;
}

export function isValidJSON(value: string): boolean {
	if (value.trim() === '') return true;
	try {
		JSON.parse(value);
		return true;
	} catch {
		return false;
	}
}

export function parseJSONObject<T>(text: string): T | null {
	if (!text || text.trim() === '') return null;
	try {
		const parsed = JSON.parse(text);
		return parsed !== null && typeof parsed === 'object' ? (parsed as T) : null;
	} catch {
		return null;
	}
}
