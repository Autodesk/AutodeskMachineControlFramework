import type {
	BindingReference,
	OperationSequenceData,
	ValidationIssue,
} from '../workflow/workflowTypes';
import { createWorkflowState, resetWorkflowState, type WorkflowState } from '../workflow/workflowStore';
import type { LibraryLoadedEntry, LibraryParameter, LibrarySlotContent, LibrarySlotSequence } from './libraryTypes';
import {
	CUSTOM_NAME_MAXLENGTH,
	CUSTOM_NAME_PATTERN,
	REQUIREMENT_KEY_PATTERN,
	isNumericType,
	isValidNumber,
} from './libraryApi';

function emptySequence(name: string): OperationSequenceData {
	return {
		name,
		displayname: '',
		description: '',
		context: '',
		bindinggroup: '',
		revision: 0,
		operations: [],
	};
}

export class SlotEditor {
	readonly info: LibrarySlotContent;

	workflow: WorkflowState = $state(createWorkflowState(emptySequence('')));
	hasSequence = $state(false);
	issues: ValidationIssue[] = $state.raw([]);
	sequenceError = $state('');
	references: BindingReference[] = $state.raw([]);

	errorCount = $derived.by(() => this.issues.filter((issue) => issue.severity === 'error').length);

	constructor(info: LibrarySlotContent) {
		this.info = info;
		this.apply(info, false);
	}

	get name(): string {
		return this.info.name;
	}

	get dirty(): boolean {
		return this.workflow.dirty;
	}

	// Loads slot content into the editor; dirty content (e.g. a factory default) counts as a change to commit.
	apply(content: LibrarySlotSequence, dirty: boolean): void {
		this.hasSequence = content.sequence !== undefined && content.sequence !== null;
		resetWorkflowState(this.workflow, content.sequence ?? emptySequence(this.info.name), dirty && this.hasSequence);
		this.issues = content.validation?.issues ?? [];
		this.sequenceError = content.sequenceerror ?? '';
		this.references = content.references ?? this.info.references ?? [];
	}

	revert(): void {
		this.apply(this.info, false);
	}
}

export interface EditableRow {
	id: number;
	key: string;
	value: string;
}

function rowsKey(rows: EditableRow[]): string {
	return JSON.stringify(rows.map((row) => [row.key, row.value]).sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0)));
}

function rowsToMap(rows: EditableRow[]): Record<string, string> {
	const result: Record<string, string> = {};
	for (const row of rows) result[row.key] = row.value;
	return result;
}

function validateRows(rows: EditableRow[], pattern: RegExp, maxLength: number, label: string): Record<number, string> {
	const errors: Record<number, string> = {};
	const seen: Record<string, boolean> = {};
	for (const row of rows) {
		if (row.key === '') errors[row.id] = `The ${label} must not be empty`;
		else if (row.key.length > maxLength) errors[row.id] = `The ${label} must be at most ${maxLength} characters`;
		else if (!pattern.test(row.key)) errors[row.id] = `Invalid ${label}`;
		else if (seen[row.key] === true) errors[row.id] = `Duplicate ${label}`;
		seen[row.key] = true;
	}
	return errors;
}

export class EntryEditor {
	readonly data: LibraryLoadedEntry;
	readonly slots: SlotEditor[];

	values: Record<string, string> = $state({});
	custom: EditableRow[] = $state([]);
	requirements: EditableRow[] = $state([]);
	commitName = $state('');
	commitRelease = $state(false);

	#nextRowId = 1;
	#initialCustom = '';
	#initialRequirements = '';

	changedParameters = $derived.by(() => {
		const changed: Record<string, string> = {};
		for (const parameter of this.data.parameters) {
			const value = this.values[parameter.path];
			if (value !== undefined && value !== parameter.value) changed[parameter.path] = value;
		}
		return changed;
	});

	// Paths of changed numeric parameters whose text is not a valid number.
	invalidNumbers = $derived.by(() =>
		this.data.parameters
			.filter((parameter) => {
				if (!isNumericType(parameter.type)) return false;
				const value = this.values[parameter.path] ?? '';
				return value !== parameter.value && !isValidNumber(parameter.type, value);
			})
			.map((parameter) => parameter.path),
	);

	customErrors = $derived.by(() => validateRows(this.custom, CUSTOM_NAME_PATTERN, CUSTOM_NAME_MAXLENGTH, 'name'));
	requirementErrors = $derived.by(() => validateRows(this.requirements, REQUIREMENT_KEY_PATTERN, Number.MAX_SAFE_INTEGER, 'key'));

	parametersDirty = $derived.by(() => Object.keys(this.changedParameters).length > 0);
	customDirty = $derived.by(() => rowsKey(this.custom) !== this.#initialCustom);
	requirementsDirty = $derived.by(() => rowsKey(this.requirements) !== this.#initialRequirements);
	dirtySlots = $derived.by(() => this.slots.filter((slot) => slot.dirty));
	dirty = $derived.by(() => this.parametersDirty || this.customDirty || this.requirementsDirty || this.dirtySlots.length > 0);

	// Reasons that prevent a commit, in the order they are shown.
	commitBlockers = $derived.by(() => {
		const blockers: string[] = [];
		const invalidCount = this.invalidNumbers.length;
		if (invalidCount > 0) blockers.push(`${invalidCount} invalid number${invalidCount === 1 ? '' : 's'}`);
		if (this.customDirty && Object.keys(this.customErrors).length > 0) blockers.push('invalid custom parameters');
		if (this.requirementsDirty && Object.keys(this.requirementErrors).length > 0) blockers.push('invalid requirements');
		const slotsWithErrors = this.dirtySlots.filter((slot) => slot.errorCount > 0);
		if (slotsWithErrors.length > 0) blockers.push(`sequence errors in ${slotsWithErrors.map((slot) => slot.name).join(', ')}`);
		return blockers;
	});

	constructor(data: LibraryLoadedEntry) {
		this.data = {
			...data,
			parameters: data.parameters ?? [],
			custom: data.custom ?? [],
			requirements: data.requirements ?? [],
			slots: data.slots ?? [],
			catalogs: data.catalogs ?? {},
		};

		const values: Record<string, string> = {};
		for (const parameter of this.data.parameters) values[parameter.path] = parameter.value;
		this.values = values;

		this.custom = this.data.custom.map((item) => this.#row(item.name, item.value));
		this.requirements = this.data.requirements.map((item) => this.#row(item.key, item.value));
		this.#initialCustom = rowsKey(this.custom);
		this.#initialRequirements = rowsKey(this.requirements);

		this.slots = this.data.slots.map((slot) => new SlotEditor(slot));
	}

	#row(key: string, value: string): EditableRow {
		return { id: this.#nextRowId++, key, value };
	}

	slot(name: string): SlotEditor | undefined {
		return this.slots.find((slot) => slot.name === name);
	}

	setValue(path: string, value: string): void {
		this.values[path] = value;
	}

	isChanged(parameter: LibraryParameter): boolean {
		return (this.values[parameter.path] ?? parameter.value) !== parameter.value;
	}

	setRowField(list: 'custom' | 'requirements', id: number, field: 'key' | 'value', value: string): void {
		const row = this[list].find((item) => item.id === id);
		if (row) row[field] = value;
	}

	addCustom(): void {
		this.custom.push(this.#row('', ''));
	}

	removeCustom(id: number): void {
		this.custom = this.custom.filter((row) => row.id !== id);
	}

	addRequirement(): void {
		this.requirements.push(this.#row('', ''));
	}

	removeRequirement(id: number): void {
		this.requirements = this.requirements.filter((row) => row.id !== id);
	}

	commitPayload(allowRelease: boolean): Record<string, unknown> {
		const payload: Record<string, unknown> = {
			entryuuid: this.data.entry.uuid,
			baseversionuuid: this.data.version.uuid ?? '',
			name: this.commitName.trim(),
			release: allowRelease && this.commitRelease ? '1' : '0',
			parameters: { ...this.changedParameters },
		};
		if (this.customDirty) payload.custom = rowsToMap(this.custom);
		if (this.requirementsDirty) payload.requirements = rowsToMap(this.requirements);

		const sequences: Record<string, OperationSequenceData> = {};
		for (const slot of this.dirtySlots) {
			if (slot.hasSequence) sequences[slot.name] = $state.snapshot(slot.workflow.sequence);
		}
		if (Object.keys(sequences).length > 0) payload.sequences = sequences;
		return payload;
	}
}
