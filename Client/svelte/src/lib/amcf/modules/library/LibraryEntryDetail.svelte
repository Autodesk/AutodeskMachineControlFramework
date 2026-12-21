<script lang="ts">
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import Copy from '@lucide/svelte/icons/copy';
	import Pencil from '@lucide/svelte/icons/pencil';
	import Download from '@lucide/svelte/icons/download';
	import Archive from '@lucide/svelte/icons/archive';
	import ArchiveRestore from '@lucide/svelte/icons/archive-restore';
	import Info from '@lucide/svelte/icons/info';
	import LibraryEntryPicker from './LibraryEntryPicker.svelte';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryFormRequest } from './libraryTypes';
	import { formatDate, isUngrouped } from './libraryApi';

	let {
		ctl,
		canEdit,
		canSelect,
		label,
		noun,
		showForm,
		onnew,
		onimport,
		onmanage,
	}: {
		ctl: LibraryController;
		canEdit: boolean;
		canSelect: boolean;
		label: string;
		noun: string;
		showForm: (request: LibraryFormRequest) => void;
		onnew: () => void;
		onimport: () => void;
		onmanage: () => void;
	} = $props();

	let editor = $derived(ctl.editor);
	let version = $derived(editor?.data.version);
	let editable = $derived(canEdit && version?.iscurrent === true);

	// The list is refreshed on every change, so it is more current than the loaded entry.
	let entry = $derived.by(() => {
		if (!editor) return null;
		const loaded = editor.data.entry;
		const summary = ctl.openSummary;
		return {
			uuid: loaded.uuid,
			name: summary?.name ?? loaded.name,
			description: summary?.description ?? loaded.description,
			groupuuid: summary?.groupuuid ?? loaded.groupuuid,
			archived: summary?.archived ?? loaded.archived,
		};
	});

	let currentVersion = $derived.by(() => {
		const data = ctl.versions;
		if (!data || data.entryuuid !== ctl.openEntryUUID) return null;
		return data.versions.find((item) => item.uuid === data.currentuuid) ?? null;
	});

	let loaded = $derived(ctl.kindInfo?.loaded ?? null);
	let machineState = $derived.by((): 'inuse' | 'failed' | 'other' => {
		if (!entry) return 'other';
		if (ctl.loadedEntryUUID === entry.uuid) return 'inuse';
		if (ctl.selectedEntryUUID === entry.uuid) return 'failed';
		return 'other';
	});

	function duplicate() {
		if (!entry) return;
		const source = entry;
		showForm({
			title: `Duplicate ${noun}`,
			description: `Creates a new ${noun} from the current version of ${source.name}.`,
			submitLabel: 'Duplicate',
			fields: {},
			initial: { name: `${source.name} (copy)` },
			submit: (values) => ctl.duplicateEntry(source.uuid, values.name),
		});
	}

	function editDetails() {
		if (!entry) return;
		const source = entry;
		showForm({
			title: 'Edit details',
			submitLabel: 'Save',
			fields: { description: true, group: true },
			initial: {
				name: source.name,
				description: source.description,
				groupuuid: isUngrouped(source.groupuuid) ? '' : source.groupuuid,
				archived: source.archived,
			},
			submit: (values) => ctl.updateEntry(source.uuid, { ...values, archived: source.archived }),
		});
	}

	function exportCurrent() {
		if (!entry) return;
		ctl.exportVersion(entry.name, currentVersion?.uuid ?? '', currentVersion?.versionnumber ?? ctl.openSummary?.currentversionnumber);
	}

	async function toggleArchived() {
		const summary = ctl.openSummary;
		if (!summary) return;
		if (!summary.archived) {
			const confirmed = await ctl.confirm({
				title: `Archive ${summary.name}?`,
				message: `Archived entries are hidden from the list. They can be unarchived in the Manage dialog.`,
				confirmLabel: 'Archive',
			});
			if (!confirmed) return;
		}
		ctl.setArchived(summary, !summary.archived);
	}
</script>

<div class="flex h-full min-h-0 flex-col">
	<div class="border-b p-3">
		<LibraryEntryPicker {ctl} {canEdit} {label} {noun} {onnew} {onimport} {onmanage} />
	</div>

	<!-- Fixed height in every state, so that nothing below moves. -->
	<div class="flex h-[76px] shrink-0 flex-col justify-center border-b px-3">
		{#if !entry}
			<!-- Nothing open: the space stays reserved. -->
		{:else if machineState === 'inuse'}
			<div class="flex h-9 items-center gap-2 rounded-md bg-success/10 px-3 text-sm font-semibold text-success">
				<span class="size-2 shrink-0 rounded-full bg-current"></span>
				In use on the machine
			</div>
			<div class="mt-1 truncate text-xs text-muted-foreground">
				{#if loaded}
					Version {loaded.versionnumber} loaded{loaded.migratedinmemory ? ` (migrated from schema v${loaded.schemaversion})` : ''}.
				{/if}
			</div>
		{:else if machineState === 'failed'}
			<div class="flex h-9 items-center gap-2 rounded-md bg-amber-50 px-3 text-sm font-semibold text-amber-800 dark:bg-amber-950/50 dark:text-amber-300">
				<span class="size-2 shrink-0 rounded-full bg-amber-500"></span>
				<span class="min-w-0 flex-1 truncate">Selected, but not loaded</span>
				{#if canSelect}
					<Button variant="ghost" size="sm" class="h-6 px-2 text-xs" disabled={ctl.busy || entry.archived} onclick={() => entry && ctl.selectOnMachine(entry.uuid)}>Retry</Button>
				{/if}
			</div>
			<div class="mt-1 truncate text-xs text-muted-foreground" title="See the machine status for the reason.">The machine could not load it. See the machine status.</div>
		{:else if canSelect}
			<Button class="h-9 w-full" disabled={ctl.busy || entry.archived} onclick={() => entry && ctl.selectOnMachine(entry.uuid)}>Use on machine</Button>
			<div class="mt-1 truncate text-xs text-muted-foreground">
				{entry.archived ? 'Archived entries cannot be used.' : `Builds use the ${noun} that is in use.`}
			</div>
		{:else}
			<div class="flex h-9 items-center px-1 text-sm text-muted-foreground">Not in use on the machine</div>
		{/if}
	</div>

	<div class="min-h-0 flex-1 overflow-y-auto">
		{#if !entry || !version}
			<div class="p-4 text-sm text-muted-foreground">
				{#if !ctl.listsLoaded || ctl.busy}
					Loading…
				{:else if ctl.openEntryUUID === ''}
					{ctl.entries.length === 0 ? 'There are no entries yet.' : 'Choose an entry above.'}
				{:else}
					The entry could not be loaded.
				{/if}
			</div>
		{:else}
			<div class="flex flex-col gap-3 border-b p-3">
				{#if entry.archived || !canEdit}
					<div class="flex flex-wrap items-center gap-1.5">
						{#if entry.archived}
							<Badge variant="secondary" class="text-[10px]">Archived</Badge>
						{/if}
						{#if !canEdit}
							<Badge variant="outline" class="text-[10px]">Read only</Badge>
						{/if}
					</div>
				{/if}
				{#if entry.description}
					<p class="text-sm whitespace-pre-line">{entry.description}</p>
				{:else}
					<p class="text-sm italic text-muted-foreground">No description</p>
				{/if}
				<dl class="grid grid-cols-[64px_1fr] gap-x-2 gap-y-1 text-sm">
					<dt class="text-muted-foreground">Version</dt>
					<dd class="min-w-0">
						{#if currentVersion}
							<span class="font-semibold">{currentVersion.versionnumber}</span>
							{#if currentVersion.name}
								<span class="text-muted-foreground">· {currentVersion.name}</span>
							{/if}
						{:else if version.iscurrent && version.versionnumber > 0}
							<span class="font-semibold">{version.versionnumber}</span>
							{#if version.name}
								<span class="text-muted-foreground">· {version.name}</span>
							{/if}
						{:else}
							<span class="text-muted-foreground">Not stored yet</span>
						{/if}
					</dd>
					{#if currentVersion}
						<dt class="text-muted-foreground">Saved</dt>
						<dd class="min-w-0">{formatDate(currentVersion.timestamp)} by {currentVersion.username || 'unknown user'}</dd>
					{/if}
					<dt class="text-muted-foreground">Group</dt>
					<dd class="min-w-0 truncate">{ctl.groupName(entry.groupuuid)}</dd>
					<dt class="text-muted-foreground">Schema</dt>
					<dd class="min-w-0">v{currentVersion?.schemaversion ?? version.schemaversion}</dd>
				</dl>
				{#if version.iscurrent && version.migrated}
					<div class="flex items-start gap-1.5 text-xs text-muted-foreground">
						<Info class="mt-0.5 size-3.5 shrink-0" />
						<span>
							Written with schema v{version.sourceschemaversion ?? version.schemaversion}, shown migrated to v{version.runtimeschemaversion}.
							It is stored in the new schema with the next save.
						</span>
					</div>
				{/if}
			</div>

			<div class="flex flex-wrap gap-1.5 p-3">
				{#if canEdit}
					<Button variant="outline" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={duplicate}><Copy class="size-3.5" /> Duplicate</Button>
					<Button variant="outline" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={editDetails}><Pencil class="size-3.5" /> Edit details</Button>
				{/if}
				<Button variant="outline" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={exportCurrent}><Download class="size-3.5" /> Export</Button>
				{#if canEdit && ctl.openSummary}
					<Button variant="ghost" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={toggleArchived}>
						{#if entry.archived}
							<ArchiveRestore class="size-3.5" /> Unarchive
						{:else}
							<Archive class="size-3.5" /> Archive
						{/if}
					</Button>
				{/if}
			</div>
		{/if}
	</div>

	{#if editor?.dirty}
		<div class="shrink-0 border-t p-3">
			<div class="flex flex-col gap-2 rounded-md border border-amber-300 bg-amber-50 p-2.5 dark:border-amber-800 dark:bg-amber-950/40">
				<div class="flex items-baseline justify-between gap-2">
					<span class="text-sm font-semibold text-amber-800 dark:text-amber-300">Unsaved changes</span>
					<span class="min-w-0 truncate text-xs text-muted-foreground" title={editor.changeSummary}>{editor.changeSummary}</span>
				</div>
				<Input
					class="h-8 bg-background text-sm"
					placeholder="Version name (optional)"
					aria-label="Version name"
					maxlength={256}
					value={editor.commitName}
					oninput={(e: Event) => { editor.commitName = (e.currentTarget as HTMLInputElement).value; }}
				/>
				{#if editor.commitBlockers.length > 0}
					<span class="text-xs text-red-700 dark:text-red-400">Cannot save: {editor.commitBlockers.join(', ')}</span>
				{/if}
				<div class="flex gap-1.5">
					<Button size="sm" class="h-8" disabled={ctl.busy || !editable || editor.commitBlockers.length > 0} onclick={() => ctl.commit()}>Save version</Button>
					<Button variant="ghost" size="sm" class="h-8" disabled={ctl.busy} onclick={() => ctl.discard()}>Discard</Button>
				</div>
			</div>
		</div>
	{/if}
</div>
