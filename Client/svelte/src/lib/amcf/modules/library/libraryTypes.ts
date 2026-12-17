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
	capabilities: Record<string, string>;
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
	// Only present when the runtime schema version is known.
	headuuid?: string;
	releaseduuid?: string;
}

export interface LibraryEntriesResponse {
	schematype: string;
	runtimeschemaversion: number;
	selectedentryuuid: string;
	groups: LibraryGroup[];
	entries: LibraryEntrySummary[];
}

// GET /library/versions

export interface LibraryBranch {
	schemaversion: number;
	headuuid: string;
	releaseduuid: string;
}

export interface LibraryVersionInfo {
	uuid: string;
	versionnumber: number;
	schemaversion: number;
	parentuuid: string;
	restoredfromuuid: string;
	elevatedfromuuid: string;
	name: string;
	released: boolean;
	sha256: string;
	username: string;
	timestamp: string;
}

export interface LibraryVersionsResponse {
	entryuuid: string;
	name: string;
	runtimeschemaversion: number;
	branches: LibraryBranch[];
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
	// Empty if the content only exists in memory (elevated from an older schema); it becomes the head on commit.
	uuid: string;
	name?: string;
	versionnumber?: number;
	schemaversion: number;
	runtimeschemaversion: number;
	released: boolean;
	migrated: boolean;
	sourceuuid?: string;
	sourceschemaversion?: number;
	ishead: boolean;
}

export interface LibraryLoadedEntry {
	entry: LibraryLoadedEntryInfo;
	version: LibraryLoadedVersion;
	parameters: LibraryParameter[];
	custom: { name: string; value: string }[];
	requirements: { key: string; value: string }[];
	slots: LibrarySlotContent[];
	catalogs: Record<string, OperationTypeEntry[]>;
}

export type LibraryCommitResponse =
	| { status: 'committed'; versionuuid: string; versionnumber: number }
	| { status: 'conflict'; headuuid: string }
	| { status: 'nochanges'; versionuuid?: string };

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
	capabilities?: Record<string, string>;
}
