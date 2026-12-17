import type {
	LibraryCommitResponse,
	LibraryEntriesResponse,
	LibraryEntrySummary,
	LibraryFormValues,
	LibraryGroup,
	LibraryKindInfo,
	LibraryLoadedEntry,
	LibraryOverview,
	LibrarySlotSequence,
	LibraryVersionsResponse,
} from './libraryTypes';
import type { ValidationResult } from '../workflow/workflowTypes';
import { LibraryApi, downloadXML, sanitizeFileName } from './libraryApi';
import { EntryEditor, type SlotEditor } from './libraryEditor.svelte';

const DISCARD_QUESTION = 'Discard the unsaved changes?';

export class LibraryController {
	readonly api: LibraryApi;
	#getModule: () => any;

	kindInfo: LibraryKindInfo | null = $state.raw(null);
	groups: LibraryGroup[] = $state.raw([]);
	entries: LibraryEntrySummary[] = $state.raw([]);
	selectedEntryUUID = $state('');
	runtimeSchemaVersion = $state(0);
	listsLoaded = $state(false);
	showArchived = $state(false);

	openEntryUUID = $state('');
	editor: EntryEditor | null = $state.raw(null);
	versions: LibraryVersionsResponse | null = $state.raw(null);

	busy = $state(false);
	message = $state('');
	messageIsError = $state(false);

	openSummary = $derived.by(() => this.entries.find((entry) => entry.uuid === this.openEntryUUID) ?? null);

	#refreshPromise: Promise<void> | null = null;
	#refreshPending = false;
	#loadToken = 0;

	constructor(getApp: () => any, getModule: () => any) {
		this.#getModule = getModule;
		this.api = new LibraryApi(getApp, () => String(getModule()?.uuid ?? ''));
	}

	get kind(): string {
		return String(this.#getModule()?.kind ?? '');
	}

	showMessage(text: string, isError: boolean = false): void {
		this.message = text;
		this.messageIsError = isError;
	}

	// Runs one user action; errors end up in the message line. Resolves to true on success.
	async run(action: () => Promise<void>): Promise<boolean> {
		this.busy = true;
		try {
			await action();
			return true;
		} catch (err) {
			this.showMessage(this.api.errorText(err), true);
			return false;
		} finally {
			this.busy = false;
		}
	}

	// Refetches the lists (and the versions of the open entry). Calls during a running refresh are
	// coalesced into one more pass of the running refresh.
	refresh(): Promise<void> {
		if (this.#refreshPromise) {
			this.#refreshPending = true;
			return this.#refreshPromise;
		}
		this.#refreshPromise = this.#refreshLoop().finally(() => {
			this.#refreshPromise = null;
		});
		return this.#refreshPromise;
	}

	async #refreshLoop(): Promise<void> {
		try {
			do {
				this.#refreshPending = false;
				await this.#fetchLists();
			} while (this.#refreshPending);
		} catch (err) {
			this.showMessage(this.api.errorText(err), true);
			return;
		}
		await this.#reloadOpenEntryIfStale();
	}

	async #fetchLists(): Promise<void> {
		const kind = this.kind;
		if (kind === '') return;

		const archived = this.showArchived ? '&archived=1' : '';
		const [overview, list] = await Promise.all([
			this.api.get<LibraryOverview>('/library'),
			this.api.get<LibraryEntriesResponse>(`/library/entries?kind=${encodeURIComponent(kind)}${archived}`),
		]);

		this.kindInfo = (overview?.kinds ?? []).find((info) => info.schematype === kind) ?? null;
		this.groups = list?.groups ?? [];
		this.entries = list?.entries ?? [];
		this.selectedEntryUUID = list?.selectedentryuuid ?? '';
		this.runtimeSchemaVersion = Number(list?.runtimeschemaversion ?? this.kindInfo?.runtimeschemaversion ?? 0) || 0;
		this.listsLoaded = true;

		if (this.openEntryUUID !== '') await this.#fetchVersions(this.openEntryUUID);
	}

	async #fetchVersions(entryUUID: string): Promise<void> {
		const data = await this.api.get<LibraryVersionsResponse>(
			`/library/versions?kind=${encodeURIComponent(this.kind)}&entry=${encodeURIComponent(entryUUID)}`,
		);
		if (entryUUID === this.openEntryUUID) this.versions = data;
	}

	// Follows changes of other users, unless there are local edits or an older version is being viewed.
	async #reloadOpenEntryIfStale(): Promise<void> {
		const editor = this.editor;
		if (!editor || editor.dirty || this.busy || !editor.data.version.ishead) return;
		const summary = this.entries.find((entry) => entry.uuid === editor.data.entry.uuid);
		if (!summary || summary.headuuid === undefined || summary.headuuid === editor.data.version.uuid) return;
		try {
			await this.#loadEntry(editor.data.entry.uuid, '');
		} catch (err) {
			this.showMessage(this.api.errorText(err), true);
		}
	}

	async #loadEntry(entryUUID: string, versionUUID: string): Promise<void> {
		const token = ++this.#loadToken;
		const payload: Record<string, unknown> = { entryuuid: entryUUID };
		if (versionUUID !== '') payload.versionuuid = versionUUID;
		const data = await this.api.post<LibraryLoadedEntry>('loadentry', payload);
		if (token !== this.#loadToken) return;
		this.openEntryUUID = entryUUID;
		this.editor = new EntryEditor(data);
	}

	confirmDiscard(): boolean {
		return !this.editor?.dirty || confirm(DISCARD_QUESTION);
	}

	// Opens an entry (its current version, or a specific version read only).
	openEntry(entryUUID: string, versionUUID: string = ''): Promise<boolean> {
		const editor = this.editor;
		if (editor && editor.data.entry.uuid === entryUUID && versionUUID === '' && editor.data.version.ishead) return Promise.resolve(true);
		if (!this.confirmDiscard()) return Promise.resolve(false);

		return this.run(async () => {
			if (entryUUID !== this.openEntryUUID) {
				this.editor = null;
				this.versions = null;
			}
			this.openEntryUUID = entryUUID;
			this.showMessage('');
			await this.#loadEntry(entryUUID, versionUUID);
			await this.#fetchVersions(entryUUID);
		});
	}

	#viewedVersionUUID(): string {
		const version = this.editor?.data.version;
		return version && !version.ishead ? version.uuid : '';
	}

	discard(): Promise<boolean> {
		const editor = this.editor;
		if (!editor || !confirm(DISCARD_QUESTION)) return Promise.resolve(false);
		return this.run(async () => {
			await this.#loadEntry(editor.data.entry.uuid, this.#viewedVersionUUID());
			this.showMessage('');
		});
	}

	commit(allowRelease: boolean): Promise<boolean> {
		const editor = this.editor;
		if (!editor) return Promise.resolve(false);
		const entryUUID = editor.data.entry.uuid;
		return this.run(async () => {
			const data = await this.api.post<LibraryCommitResponse>('commit', editor.commitPayload(allowRelease));
			if (data.status === 'committed') {
				await this.#loadEntry(entryUUID, '');
				this.showMessage(`Saved as version ${data.versionnumber}`);
			} else if (data.status === 'conflict') {
				this.showMessage('This entry was changed in the meantime. Discard your changes to load the current version.', true);
				return;
			} else if (data.status === 'nochanges') {
				await this.#loadEntry(entryUUID, '');
				this.showMessage('Nothing to commit: the content equals the current version.');
			}
			await this.refresh();
		});
	}

	// Slot sequences

	loadDefaultSequence(slot: SlotEditor): Promise<boolean> {
		return this.run(async () => {
			const data = await this.api.post<{ slot: LibrarySlotSequence }>('defaultsequence', { slot: slot.name });
			if (!data?.slot?.sequence) {
				this.showMessage(data?.slot?.sequenceerror || 'There is no factory default for this slot.', true);
				return;
			}
			slot.apply(data.slot, true);
			this.showMessage('Factory default loaded. Commit to store it.');
		});
	}

	async validateSlot(slot: SlotEditor): Promise<void> {
		if (!slot.hasSequence) return;
		try {
			const data = await this.api.post<{ validation: ValidationResult }>('validatesequence', {
				slot: slot.name,
				sequence: $state.snapshot(slot.workflow.sequence),
			});
			slot.issues = data?.validation?.issues ?? [];
		} catch (err) {
			this.showMessage(this.api.errorText(err), true);
		}
	}

	// Entry actions

	selectOnMachine(entryUUID: string): Promise<boolean> {
		return this.run(async () => {
			await this.api.post('selectentry', { entryuuid: entryUUID });
			this.showMessage('Selected for the machine.');
			await this.refresh();
		});
	}

	exportVersion(entryName: string, versionUUID: string, versionNumber: number | undefined): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(async () => {
			const payload: Record<string, unknown> = { entryuuid: entryUUID };
			if (versionUUID !== '') payload.versionuuid = versionUUID;
			const data = await this.api.post<{ xml: string }>('exportentry', payload);
			downloadXML(`${sanitizeFileName(`${entryName}_v${versionNumber ?? 0}`)}.xml`, data.xml);
		});
	}

	async #createdEntry(entryUUID: string | undefined, text: string): Promise<void> {
		await this.refresh();
		this.showMessage(text);
		if (entryUUID && this.confirmDiscard()) {
			this.openEntryUUID = entryUUID;
			this.versions = null;
			await this.#loadEntry(entryUUID, '');
			await this.#fetchVersions(entryUUID);
		}
	}

	createEntry(values: LibraryFormValues): Promise<boolean> {
		return this.run(async () => {
			const payload: Record<string, unknown> = { name: values.name.trim() };
			if (values.description.trim() !== '') payload.description = values.description.trim();
			if (values.groupuuid !== '') payload.groupuuid = values.groupuuid;
			const data = await this.api.post<{ entryuuid: string }>('createentry', payload);
			await this.#createdEntry(data?.entryuuid, `Created ${values.name.trim()}.`);
		});
	}

	duplicateEntry(entryUUID: string, name: string): Promise<boolean> {
		return this.run(async () => {
			const data = await this.api.post<{ entryuuid: string }>('duplicateentry', { entryuuid: entryUUID, name: name.trim() });
			await this.#createdEntry(data?.entryuuid, `Created ${name.trim()}.`);
		});
	}

	importEntry(file: File): Promise<boolean> {
		return this.run(async () => {
			const xml = await file.text();
			const data = await this.api.post<{ entryuuid: string }>('importentry', { xml });
			await this.#createdEntry(data?.entryuuid, `Imported ${file.name}.`);
		});
	}

	updateEntry(entryUUID: string, values: LibraryFormValues): Promise<boolean> {
		return this.run(async () => {
			await this.api.post('updateentry', {
				entryuuid: entryUUID,
				name: values.name.trim(),
				description: values.description.trim(),
				groupuuid: values.groupuuid,
				archived: values.archived ? '1' : '0',
			});
			await this.#reloadEditor(false);
			await this.refresh();
		});
	}

	migrateAll(): Promise<boolean> {
		return this.run(async () => {
			const data = await this.api.post<{ created: number }>('migrateall', {});
			const created = Number(data?.created) || 0;
			this.showMessage(`${created} ${created === 1 ? 'entry' : 'entries'} migrated`);
			await this.refresh();
		});
	}

	// Groups

	createGroup(values: LibraryFormValues): Promise<boolean> {
		return this.run(async () => {
			await this.api.post('creategroup', { name: values.name.trim(), sortorder: sortOrder(values.sortorder) });
			await this.refresh();
		});
	}

	updateGroup(groupUUID: string, values: LibraryFormValues): Promise<boolean> {
		return this.run(async () => {
			await this.api.post('updategroup', { groupuuid: groupUUID, name: values.name.trim(), sortorder: sortOrder(values.sortorder) });
			await this.refresh();
		});
	}

	deleteGroup(groupUUID: string): Promise<boolean> {
		return this.run(async () => {
			await this.api.post('deletegroup', { groupuuid: groupUUID });
			await this.refresh();
		});
	}

	// Versions

	// Reloads the editor after a version change; local edits are only replaced when requested.
	async #reloadEditor(discardEdits: boolean, versionUUID: string = this.#viewedVersionUUID()): Promise<void> {
		const editor = this.editor;
		if (editor && (discardEdits || !editor.dirty)) await this.#loadEntry(editor.data.entry.uuid, versionUUID);
	}

	restoreVersion(versionUUID: string): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(async () => {
			await this.api.post('restoreversion', { entryuuid: entryUUID, versionuuid: versionUUID });
			await this.#reloadEditor(true, '');
			this.showMessage('Restored as a new version.');
			await this.refresh();
		});
	}

	switchHead(versionUUID: string): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(async () => {
			await this.api.post('switchhead', { entryuuid: entryUUID, versionuuid: versionUUID });
			await this.#reloadEditor(true, '');
			this.showMessage('The current version was changed.');
			await this.refresh();
		});
	}

	releaseVersion(versionUUID: string): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(async () => {
			await this.api.post('releaseversion', { entryuuid: entryUUID, versionuuid: versionUUID });
			await this.#reloadEditor(false);
			this.showMessage('Version released.');
			await this.refresh();
		});
	}
}

function sortOrder(value: number): number {
	const n = Math.floor(Number(value));
	return Number.isFinite(n) && n > 0 ? n : 0;
}
