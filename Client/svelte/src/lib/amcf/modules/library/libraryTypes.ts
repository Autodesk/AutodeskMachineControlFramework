import type {
	BindingReference,
	OperationSequenceData,
	OperationTypeEntry,
	ValidationResult,
} from '../workflow/workflowTypes';

export const NIL_UUID = '00000000-0000-0000-0000-000000000000';

// GET /library

export interface LibraryLoadedInfo {
	entryuuid: string;
	entryname: string;
	versionuuid: string;
	versionname: string;
	versionnumber: number;
	schemaversion: number;
	migratedinmemory: boolean;
}

export interface LibraryKindSlot {
	name: string;
	statemachine: string;
	required: boolean;
}

export interface LibraryKindInfo {
	uuid: string;
	schematype: string;
	name: string;
	runtimeschemaversion: number;
	selectedentryuuid: string;
	loaded: LibraryLoadedInfo | null;
	slots: LibraryKindSlot[];
}

export interface LibraryOverview {
	kinds: LibraryKindInfo[];
}

// GET /library/entries

export interface LibraryGroup {
	uuid: string;
	name: string;
	sortorder: number;
}

export interface LibraryEntrySummary {
	uuid: string;
	name: string;
	description: string;
	groupuuid: string;
	archived: boolean;
	timestamp: string;
	// The version this software uses (the newest version whose schema it can read); '' if none.
	currentuuid: string;
	currentversionnumber: number;
}

export interface LibraryEntriesResponse {
	schematype: string;
	runtimeschemaversion: number;
	selectedentryuuid: string;
	groups: LibraryGroup[];
	entries: LibraryEntrySummary[];
}

// GET /library/versions

export interface LibraryVersionInfo {
	uuid: string;
	versionnumber: number;
	schemaversion: number;
	parentuuid: string;
	restoredfromuuid: string;
	name: string;
	sha256: string;
	username: string;
	timestamp: string;
	// False for versions written by newer software (schema newer than the runtime schema).
	readable: boolean;
}

export interface LibraryVersionsResponse {
	entryuuid: string;
	name: string;
	runtimeschemaversion: number;
	currentuuid: string;
	// Ascending by version number.
	versions: LibraryVersionInfo[];
}

// Custom request: loadentry

export type LibraryParameterType =
	| 'string'
	| 'uuid'
	| 'integer'
	| 'double'
	| 'bool'
	| 'enum'
	| 'scalarfunction'
	| 'uuidlist'
	| 'asset'
	| 'unknown';

export interface LibraryEnumOption {
	value: string;
	caption: string;
	status: 'active' | 'deprecated' | 'retired';
}

export interface LibraryParameter {
	path: string;
	statemachine: string;
	group: string;
	parameter: string;
	description: string;
	type: LibraryParameterType;
	value: string;
	default: string;
	present: boolean;
	options?: LibraryEnumOption[];
}

export interface LibrarySlotSequence {
	hassequence: boolean;
	sequence?: OperationSequenceData;
	validation?: ValidationResult;
	sequenceerror?: string;
	references: BindingReference[];
}

export interface LibrarySlotContent extends LibrarySlotSequence {
	name: string;
	statemachine: string;
	required: boolean;
	hasdefault: boolean;
}

export interface LibraryLoadedEntryInfo {
	uuid: string;
	name: string;
	description: string;
	groupuuid: string;
	archived: boolean;
}

export interface LibraryLoadedVersion {
	runtimeschemaversion: number;
	// False while a specific older version is viewed (read only).
	iscurrent: boolean;
	uuid: string;
	name: string;
	versionnumber: number;
	schemaversion: number;
	// The current version was written with an older schema and is shown migrated in memory; it is stored on the next save.
	migrated: boolean;
	sourceuuid?: string;
	sourceschemaversion?: number;
}

export interface LibraryLoadedEntry {
	entry: LibraryLoadedEntryInfo;
	version: LibraryLoadedVersion;
	parameters: LibraryParameter[];
	custom: { name: string; value: string }[];
	slots: LibrarySlotContent[];
	catalogs: Record<string, OperationTypeEntry[]>;
}

export type LibraryCommitResponse =
	// reloaded: the entry was in use and has been reloaded on the machine; reloaderror: why reloading failed.
	| { status: 'committed'; versionuuid: string; versionnumber: number; reloaded: boolean; reloaderror?: string }
	| { status: 'conflict'; currentuuid: string }
	| { status: 'nochanges'; versionuuid?: string };

// loaded is missing if the library has no select event; loaderror: why the selected entry could not be loaded.
export interface LibrarySelectResponse {
	status: 'selected';
	loaded?: boolean;
	loaderror?: string;
}

export interface LibraryRestoreResponse {
	versionuuid: string;
}

// Global notification API of the application (app.notify).

export type NotificationSeverity = 'success' | 'info' | 'warning' | 'error';

export interface NotificationRequest {
	severity: NotificationSeverity;
	title?: string;
	message: string;
	source?: string;
	action?: { caption: string; callback: () => void };
}

// Confirmation dialog request; resolves to true when confirmed.
export interface LibraryConfirmRequest {
	title: string;
	message: string;
	confirmLabel: string;
	destructive?: boolean;
}

// Values of the shared name dialog.

export interface LibraryFormValues {
	name: string;
	description: string;
	groupuuid: string;
	archived: boolean;
	sortorder: number;
}

export interface LibraryFormFields {
	description?: boolean;
	group?: boolean;
	archived?: boolean;
	sortorder?: boolean;
}

export interface LibraryFormRequest {
	title: string;
	description?: string;
	submitLabel: string;
	fields: LibraryFormFields;
	initial?: Partial<LibraryFormValues>;
	// Resolves to true when the dialog may close.
	submit: (values: LibraryFormValues) => Promise<boolean>;
}

// Configuration snapshot stored with a build (GET /executions/configurationsnapshot).

export interface ConfigurationSnapshot {
	timestamp?: string;
	configurations?: {
		schematype: string;
		name: string;
		versionuuid: string | null;
		versionnumber?: number;
		schemaversion?: number;
	}[];
	library?: {
		schematype: string;
		entryuuid: string;
		entryname: string;
		versionuuid: string;
		versionname: string;
		versionnumber: number;
		schemaversion: number;
		migratedinmemory: boolean;
	}[];
}
