import type {
	LibraryCommitResponse,
	LibrarySelectResponse,
	LibraryConfirmRequest,
	LibraryEntriesResponse,
	LibraryEntrySummary,
	LibraryFormValues,
	LibraryGroup,
	LibraryKindInfo,
	LibraryLoadedEntry,
	LibraryOverview,
	LibraryRestoreResponse,
	LibrarySlotSequence,
	LibraryVersionInfo,
	LibraryVersionsResponse,
	NotificationRequest,
	NotificationSeverity,
} from './libraryTypes';
import type { ValidationResult } from '../workflow/workflowTypes';
import { LibraryApi, downloadXML, isUngrouped, sanitizeFileName, storedVersionUUID } from './libraryApi';
import { EntryEditor, type SlotEditor } from './libraryEditor.svelte';

const DEFAULT_SOURCE = 'Materials';

export class LibraryController {
	readonly api: LibraryApi;
	#getApp: () => any;
	#getModule: () => any;

	kindInfo: LibraryKindInfo | null = $state.raw(null);
	groups: LibraryGroup[] = $state.raw([]);
	// All entries of the kind, archived ones included; the views filter them.
	entries: LibraryEntrySummary[] = $state.raw([]);
	selectedEntryUUID = $state('');
	runtimeSchemaVersion = $state(0);
	listsLoaded = $state(false);

	openEntryUUID = $state('');
	editor: EntryEditor | null = $state.raw(null);
	versions: LibraryVersionsResponse | null = $state.raw(null);

	busy = $state(false);

	// Replaced by the module with a dialog; resolves to true when the user confirms.
	confirmHandler: (request: LibraryConfirmRequest) => Promise<boolean> = (request) => Promise.resolve(confirm(request.message));

	openSummary = $derived.by(() => this.entries.find((entry) => entry.uuid === this.openEntryUUID) ?? null);
	loadedEntryUUID = $derived(this.kindInfo?.loaded?.entryuuid ?? '');

	#refreshPromise: Promise<void> | null = null;
	#refreshPending = false;
	#loadToken = 0;
	#initialEntryOpened = false;

	constructor(getApp: () => any, getModule: () => any) {
		this.#getApp = getApp;
		this.#getModule = getModule;
		this.api = new LibraryApi(getApp, () => String(getModule()?.uuid ?? ''));
	}

	get kind(): string {
		return String(this.#getModule()?.kind ?? '');
	}

	get userLogin(): string {
		const app = this.#getApp();
		return typeof app?.userLogin === 'function' ? String(app.userLogin() ?? '') : '';
	}

	get source(): string {
		return String(this.#getModule()?.caption ?? '') || this.kindInfo?.name || DEFAULT_SOURCE;
	}

	notify(severity: NotificationSeverity, message: string, title?: string, action?: NotificationRequest['action']): void {
		const request: NotificationRequest = { severity, message, source: this.source };
		if (title) request.title = title;
		if (action) request.action = action;
		const app = this.#getApp();
		if (typeof app?.notify === 'function') app.notify(request);
		else console.warn(`[${request.source}] ${title ? `${title}: ` : ''}${message}`);
	}

	confirm(request: LibraryConfirmRequest): Promise<boolean> {
		return this.confirmHandler(request);
	}

	// Runs one user action; errors become error notifications. Resolves to true on success.
	async run(errorTitle: string, action: () => Promise<void>): Promise<boolean> {
		this.busy = true;
		try {
			await action();
			return true;
		} catch (err) {
			this.notify('error', this.api.errorText(err), errorTitle);
			return false;
		} finally {
			this.busy = false;
		}
	}

	entryName(entryUUID: string): string {
		return this.entries.find((entry) => entry.uuid === entryUUID)?.name ?? (this.editor?.data.entry.uuid === entryUUID ? this.editor.data.entry.name : 'the entry');
	}

	groupName(groupUUID: string): string {
		if (isUngrouped(groupUUID)) return 'Ungrouped';
		return this.groups.find((group) => group.uuid === groupUUID)?.name ?? 'Ungrouped';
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
			this.notify('error', this.api.errorText(err), 'Could not load the library');
			return;
		}
		if (!this.#initialEntryOpened) await this.#openInitialEntry();
		else await this.#reloadOpenEntryIfStale();
	}

	async #fetchLists(): Promise<void> {
		const kind = this.kind;
		if (kind === '') return;

		const [overview, list] = await Promise.all([
			this.api.get<LibraryOverview>('/library'),
			this.api.get<LibraryEntriesResponse>(`/library/entries?kind=${encodeURIComponent(kind)}&archived=1`),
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

	// Opens the entry in use on the machine (or the selected, or the first one) when the page is shown first.
	async #openInitialEntry(): Promise<void> {
		if (!this.listsLoaded) return;
		this.#initialEntryOpened = true;
		if (this.openEntryUUID !== '') return;

		const known = (uuid: string) => uuid !== '' && this.entries.some((entry) => entry.uuid === uuid);
		let entryUUID = '';
		if (known(this.loadedEntryUUID)) entryUUID = this.loadedEntryUUID;
		else if (known(this.selectedEntryUUID)) entryUUID = this.selectedEntryUUID;
		else entryUUID = [...this.entries].filter((entry) => !entry.archived).sort((a, b) => a.name.localeCompare(b.name))[0]?.uuid ?? '';
		if (entryUUID === '') return;

		await this.run('Could not open the entry', async () => {
			this.openEntryUUID = entryUUID;
			await this.#loadEntry(entryUUID, '');
			await this.#fetchVersions(entryUUID);
		});
	}

	// Follows changes of other users, unless there are local edits or an older version is being viewed.
	async #reloadOpenEntryIfStale(): Promise<void> {
		const editor = this.editor;
		if (!editor || editor.dirty || this.busy || !editor.data.version.iscurrent) return;
		const summary = this.entries.find((entry) => entry.uuid === editor.data.entry.uuid);
		if (!summary || summary.currentuuid === storedVersionUUID(editor.data.version)) return;
		try {
			await this.#loadEntry(editor.data.entry.uuid, '');
		} catch (err) {
			this.notify('error', this.api.errorText(err), 'Could not reload the entry');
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

	confirmDiscard(): Promise<boolean> {
		const editor = this.editor;
		if (!editor?.dirty) return Promise.resolve(true);
		return this.confirm({
			title: 'Discard unsaved changes?',
			message: `Discard the unsaved changes of ${this.entryName(editor.data.entry.uuid)}?`,
			confirmLabel: 'Discard',
			destructive: true,
		});
	}

	// Opens an entry (its current version, or a specific version read only).
	async openEntry(entryUUID: string, versionUUID: string = ''): Promise<boolean> {
		const editor = this.editor;
		if (editor && editor.data.entry.uuid === entryUUID && versionUUID === '' && editor.data.version.iscurrent) return true;
		if (!(await this.confirmDiscard())) return false;

		return this.run('Could not open the entry', async () => {
			if (entryUUID !== this.openEntryUUID) {
				this.editor = null;
				this.versions = null;
			}
			this.openEntryUUID = entryUUID;
			await this.#loadEntry(entryUUID, versionUUID);
			await this.#fetchVersions(entryUUID);
		});
	}

	#viewedVersionUUID(): string {
		const version = this.editor?.data.version;
		return version && !version.iscurrent ? version.uuid : '';
	}

	async discard(): Promise<boolean> {
		const editor = this.editor;
		if (!editor || !(await this.confirmDiscard())) return false;
		return this.run('Could not discard the changes', () => this.#loadEntry(editor.data.entry.uuid, this.#viewedVersionUUID()));
	}

	// Loads the current version and drops local edits (after a conflict).
	reloadCurrent(): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		if (entryUUID === '') return Promise.resolve(false);
		return this.run('Could not reload the entry', async () => {
			await this.#loadEntry(entryUUID, '');
			await this.refresh();
		});
	}

	commit(): Promise<boolean> {
		const editor = this.editor;
		if (!editor) return Promise.resolve(false);
		const entryUUID = editor.data.entry.uuid;
		const name = this.entryName(entryUUID);
		return this.run(`Could not save ${name}`, async () => {
			const data = await this.api.post<LibraryCommitResponse>('commit', editor.commitPayload());
			if (data.status === 'committed') {
				await this.#loadEntry(entryUUID, '');
				const reloaded = data.reloaded === true ? ' It has been reloaded on the machine.' : '';
				this.notify('success', `Saved ${name} as version ${data.versionnumber}.${reloaded}`);
				if (data.reloaderror)
					this.notify('warning', `The machine still uses the previous version: ${data.reloaderror}`, `Could not reload ${name}`);
			} else if (data.status === 'conflict') {
				this.notify(
					'warning',
					`${name} was saved by someone else in the meantime. Reload to get the current version; your changes are discarded.`,
					'Not saved',
					{ caption: 'Reload', callback: () => { this.reloadCurrent(); } },
				);
				return;
			} else if (data.status === 'nochanges') {
				await this.#loadEntry(entryUUID, '');
				this.notify('info', 'Nothing to save: the content equals the current version.');
			}
			await this.refresh();
		});
	}

	// Slot sequences

	loadDefaultSequence(slot: SlotEditor): Promise<boolean> {
		return this.run('Could not load the factory default', async () => {
			const data = await this.api.post<{ slot: LibrarySlotSequence }>('defaultsequence', {
				slot: slot.name,
				custom: this.editor ? $state.snapshot(this.editor.customValues) : {},
			});
			if (!data?.slot?.sequence) {
				this.notify('warning', data?.slot?.sequenceerror || `There is no factory default for ${slot.name}.`);
				return;
			}
			slot.apply(data.slot, true);
			this.notify('info', `Factory default loaded for ${slot.name}. Save a version to store it.`);
		});
	}

	async validateSlot(slot: SlotEditor): Promise<void> {
		if (!slot.hasSequence) return;
		try {
			const data = await this.api.post<{ validation: ValidationResult }>('validatesequence', {
				slot: slot.name,
				sequence: $state.snapshot(slot.workflow.sequence),
				custom: this.editor ? $state.snapshot(this.editor.customValues) : {},
			});
			slot.issues = data?.validation?.issues ?? [];
		} catch (err) {
			this.notify('error', this.api.errorText(err), `Could not validate ${slot.name}`);
		}
	}

	// Entry actions

	selectOnMachine(entryUUID: string): Promise<boolean> {
		const name = this.entryName(entryUUID);
		return this.run(`Could not select ${name}`, async () => {
			const data = await this.api.post<LibrarySelectResponse>('selectentry', { entryuuid: entryUUID });
			if (data?.loaded === false)
				this.notify('warning', data.loaderror || 'The machine could not load it.', `${name} is selected but not loaded`);
			else
				this.notify('success', `${name} is selected for use on the machine.`);
			await this.refresh();
		});
	}

	exportVersion(entryName: string, versionUUID: string, versionNumber: number | undefined): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(`Could not export ${entryName}`, async () => {
			const payload: Record<string, unknown> = { entryuuid: entryUUID };
			if (versionUUID !== '') payload.versionuuid = versionUUID;
			const data = await this.api.post<{ xml: string }>('exportentry', payload);
			const fileName = `${sanitizeFileName(`${entryName}_v${versionNumber ?? 0}`)}.xml`;
			downloadXML(fileName, data.xml);
			this.notify('success', `Exported ${fileName}.`);
		});
	}

	async #openCreatedEntry(entryUUID: string | undefined, text: string): Promise<void> {
		await this.refresh();
		this.notify('success', text);
		if (entryUUID && (await this.confirmDiscard())) {
			this.openEntryUUID = entryUUID;
			this.versions = null;
			await this.#loadEntry(entryUUID, '');
			await this.#fetchVersions(entryUUID);
		}
	}

	createEntry(values: LibraryFormValues): Promise<boolean> {
		const name = values.name.trim();
		return this.run(`Could not create ${name}`, async () => {
			const payload: Record<string, unknown> = { name };
			if (values.description.trim() !== '') payload.description = values.description.trim();
			if (values.groupuuid !== '') payload.groupuuid = values.groupuuid;
			const data = await this.api.post<{ entryuuid: string }>('createentry', payload);
			await this.#openCreatedEntry(data?.entryuuid, `Created ${name}.`);
		});
	}

	duplicateEntry(entryUUID: string, name: string): Promise<boolean> {
		const newName = name.trim();
		return this.run(`Could not duplicate ${this.entryName(entryUUID)}`, async () => {
			const data = await this.api.post<{ entryuuid: string }>('duplicateentry', { entryuuid: entryUUID, name: newName });
			await this.#openCreatedEntry(data?.entryuuid, `Created ${newName}.`);
		});
	}

	importEntry(file: File): Promise<boolean> {
		return this.run(`Could not import ${file.name}`, async () => {
			const xml = await file.text();
			const data = await this.api.post<{ entryuuid: string }>('importentry', { xml });
			await this.#openCreatedEntry(data?.entryuuid, `Imported ${file.name}.`);
		});
	}

	#updateEntryRequest(entryUUID: string, values: LibraryFormValues): Promise<void> {
		return this.api.post('updateentry', {
			entryuuid: entryUUID,
			name: values.name.trim(),
			description: values.description.trim(),
			groupuuid: values.groupuuid,
			archived: values.archived ? '1' : '0',
		});
	}

	#summaryValues(summary: LibraryEntrySummary): LibraryFormValues {
		return {
			name: summary.name,
			description: summary.description ?? '',
			groupuuid: isUngrouped(summary.groupuuid) ? '' : summary.groupuuid,
			archived: summary.archived,
			sortorder: 0,
		};
	}

	async #afterEntryUpdate(entryUUID: string): Promise<void> {
		if (entryUUID === this.openEntryUUID) await this.#reloadEditor(false);
		await this.refresh();
	}

	updateEntry(entryUUID: string, values: LibraryFormValues): Promise<boolean> {
		return this.run(`Could not update ${this.entryName(entryUUID)}`, async () => {
			await this.#updateEntryRequest(entryUUID, values);
			await this.#afterEntryUpdate(entryUUID);
		});
	}

	setArchived(summary: LibraryEntrySummary, archived: boolean): Promise<boolean> {
		return this.run(`Could not ${archived ? 'archive' : 'unarchive'} ${summary.name}`, async () => {
			await this.#updateEntryRequest(summary.uuid, { ...this.#summaryValues(summary), archived });
			this.notify('success', `${summary.name} ${archived ? 'archived' : 'unarchived'}.`);
			await this.#afterEntryUpdate(summary.uuid);
		});
	}

	moveEntry(summary: LibraryEntrySummary, groupUUID: string): Promise<boolean> {
		return this.run(`Could not move ${summary.name}`, async () => {
			await this.#updateEntryRequest(summary.uuid, { ...this.#summaryValues(summary), groupuuid: groupUUID });
			await this.#afterEntryUpdate(summary.uuid);
		});
	}

	// Groups

	createGroup(values: LibraryFormValues): Promise<boolean> {
		const name = values.name.trim();
		return this.run(`Could not create the group ${name}`, async () => {
			await this.api.post('creategroup', { name, sortorder: sortOrder(values.sortorder) });
			await this.refresh();
		});
	}

	updateGroup(groupUUID: string, values: LibraryFormValues): Promise<boolean> {
		return this.run('Could not update the group', async () => {
			await this.api.post('updategroup', { groupuuid: groupUUID, name: values.name.trim(), sortorder: sortOrder(values.sortorder) });
			await this.refresh();
		});
	}

	deleteGroup(groupUUID: string): Promise<boolean> {
		return this.run('Could not delete the group', async () => {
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

	restoreVersion(version: LibraryVersionInfo): Promise<boolean> {
		const entryUUID = this.openEntryUUID;
		return this.run(`Could not restore version ${version.versionnumber}`, async () => {
			await this.api.post<LibraryRestoreResponse>('restoreversion', { entryuuid: entryUUID, versionuuid: version.uuid });
			await this.#reloadEditor(true, '');
			await this.refresh();
			const restored = this.editor?.data.version;
			const number = restored && restored.iscurrent && restored.versionnumber > 0 ? ` as version ${restored.versionnumber}` : ' as a new version';
			this.notify('success', `Restored version ${version.versionnumber}${number}.`);
		});
	}
}

function sortOrder(value: number): number {
	const n = Math.floor(Number(value));
	return Number.isFinite(n) && n > 0 ? n : 0;
}
