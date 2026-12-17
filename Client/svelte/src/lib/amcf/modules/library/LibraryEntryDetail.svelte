<script lang="ts">
	import * as Tabs from '$lib/components/ui/tabs/index.js';
	import * as Alert from '$lib/components/ui/alert/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Checkbox } from '$lib/components/ui/checkbox/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import Info from '@lucide/svelte/icons/info';
	import Eye from '@lucide/svelte/icons/eye';
	import LibraryFormDialog from './LibraryFormDialog.svelte';
	import LibraryParameterTable from './LibraryParameterTable.svelte';
	import LibrarySequences from './LibrarySequences.svelte';
	import LibraryHistoryTree from './LibraryHistoryTree.svelte';
	import type { LibraryController } from './libraryController.svelte';
	import { isUngrouped } from './libraryApi';

	let {
		ctl,
		canEdit,
		canRelease,
		canSelect,
	}: { ctl: LibraryController; canEdit: boolean; canRelease: boolean; canSelect: boolean } = $props();

	let tab = $state('settings');
	let formDialog: LibraryFormDialog | undefined = $state();

	let editor = $derived(ctl.editor);
	let version = $derived(editor?.data.version);
	let editable = $derived(canEdit && version?.ishead === true);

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

	let groupName = $derived.by(() => {
		if (!entry || isUngrouped(entry.groupuuid)) return 'Ungrouped';
		return ctl.groups.find((group) => group.uuid === entry.groupuuid)?.name ?? 'Ungrouped';
	});

	let settingsDirty = $derived(editor ? editor.parametersDirty || editor.customDirty || editor.requirementsDirty : false);
	let sequencesDirty = $derived(editor ? editor.dirtySlots.length > 0 : false);

	function duplicate() {
		if (!entry) return;
		const source = entry;
		formDialog?.show({
			title: 'Duplicate entry',
			description: `Creates a new entry from the current version of ${source.name}.`,
			submitLabel: 'Duplicate',
			fields: {},
			initial: { name: `${source.name} (copy)` },
			submit: (values) => ctl.duplicateEntry(source.uuid, values.name),
		});
	}

	function editDetails() {
		if (!entry) return;
		const source = entry;
		formDialog?.show({
			title: 'Edit details',
			submitLabel: 'Save',
			fields: { description: true, group: true, archived: true },
			initial: {
				name: source.name,
				description: source.description,
				groupuuid: isUngrouped(source.groupuuid) ? '' : source.groupuuid,
				archived: source.archived,
			},
			submit: (values) => ctl.updateEntry(source.uuid, values),
		});
	}

	function exportViewed() {
		if (!entry || !version) return;
		ctl.exportVersion(entry.name, version.uuid, version.versionnumber);
	}
</script>

<div class="flex h-full min-h-0 flex-col">
	{#if !editor || !entry || !version}
		<div class="flex flex-1 items-center justify-center p-8 text-sm text-muted-foreground">
			{#if ctl.openEntryUUID === ''}
				Select an entry on the left.
			{:else if ctl.busy}
				Loading…
			{:else}
				The entry could not be loaded.
			{/if}
		</div>
	{:else}
		<div class="flex flex-col gap-2 border-b p-3">
			<div class="flex flex-wrap items-start gap-2">
				<div class="min-w-0 flex-1">
					<div class="flex flex-wrap items-center gap-2">
						<h3 class={['truncate text-base font-semibold', entry.archived && 'text-muted-foreground line-through']}>{entry.name}</h3>
						{#if entry.archived}
							<Badge variant="secondary">Archived</Badge>
						{/if}
						{#if entry.uuid === ctl.selectedEntryUUID}
							<Badge variant="info">Selected</Badge>
						{/if}
					</div>
					{#if entry.description}
						<p class="text-sm text-muted-foreground">{entry.description}</p>
					{/if}
					<p class="text-xs text-muted-foreground">Group: {groupName}</p>
				</div>
				<div class="flex flex-wrap gap-1">
					{#if canSelect}
						<Button size="sm" disabled={ctl.busy || entry.archived} onclick={() => ctl.selectOnMachine(entry.uuid)}>Use on machine</Button>
					{/if}
					{#if canEdit}
						<Button variant="outline" size="sm" disabled={ctl.busy} onclick={duplicate}>Duplicate</Button>
						<Button variant="outline" size="sm" disabled={ctl.busy} onclick={editDetails}>Edit details</Button>
					{/if}
					<Button variant="outline" size="sm" disabled={ctl.busy} onclick={exportViewed}>Export</Button>
				</div>
			</div>

			<div class="flex flex-wrap items-center gap-1.5 text-sm">
				{#if version.uuid !== ''}
					<span class="font-medium">Version {version.versionnumber ?? '?'}</span>
					{#if version.name}
						<span class="text-muted-foreground">· {version.name}</span>
					{/if}
				{:else}
					<span class="font-medium">Not stored yet</span>
				{/if}
				<span class="text-muted-foreground">· schema v{version.schemaversion}</span>
				{#if version.released}
					<Badge variant="success" class="text-[10px]">Released</Badge>
				{:else}
					<Badge variant="outline" class="text-[10px]">Draft</Badge>
				{/if}
				{#if version.ishead && version.uuid !== ''}
					<Badge variant="info" class="text-[10px]">Head</Badge>
				{/if}
				{#if !canEdit}
					<span class="text-xs text-muted-foreground">· read only</span>
				{/if}
			</div>

			{#if version.migrated}
				<Alert.Root class="py-2">
					<Info />
					<Alert.Description>
						Migrated in memory from version {version.versionnumber ?? '?'} of schema v{version.sourceschemaversion ?? '?'} - commit to store it.
					</Alert.Description>
				</Alert.Root>
			{/if}
			{#if !version.ishead}
				<Alert.Root class="py-2">
					<Eye />
					<Alert.Description class="flex flex-wrap items-center gap-2">
						<span class="flex-1">Viewing an older version (read only).</span>
						<Button variant="outline" size="sm" class="h-7" disabled={ctl.busy} onclick={() => ctl.openEntry(entry.uuid)}>Back to current</Button>
					</Alert.Description>
				</Alert.Root>
			{/if}
		</div>

		<Tabs.Root bind:value={tab} class="flex min-h-0 flex-1 flex-col gap-0">
			<Tabs.List class="mx-3 mt-2">
				<Tabs.Trigger value="settings">
					Settings
					{#if settingsDirty}
						<span class="ml-1 size-2 rounded-full bg-amber-500" title="Changed"></span>
					{/if}
				</Tabs.Trigger>
				<Tabs.Trigger value="sequences">
					Sequences
					{#if sequencesDirty}
						<span class="ml-1 size-2 rounded-full bg-amber-500" title="Changed"></span>
					{/if}
				</Tabs.Trigger>
				<Tabs.Trigger value="history">History</Tabs.Trigger>
			</Tabs.List>
			<Tabs.Content value="settings" class="min-h-0 flex-1 overflow-auto">
				<LibraryParameterTable {editor} readonly={!editable} />
			</Tabs.Content>
			<Tabs.Content value="sequences" class="flex min-h-0 flex-1 flex-col overflow-auto">
				<LibrarySequences {ctl} {editor} readonly={!editable} />
			</Tabs.Content>
			<Tabs.Content value="history" class="min-h-0 flex-1 overflow-auto">
				<LibraryHistoryTree {ctl} {canEdit} {canRelease} />
			</Tabs.Content>
		</Tabs.Root>

		{#if editor.dirty}
			<div class="flex flex-wrap items-center gap-2 border-t bg-muted/40 p-2">
				<span class="text-xs font-medium text-amber-700 dark:text-amber-400">Unsaved changes</span>
				<Input
					class="h-8 max-w-64 flex-1 text-sm"
					placeholder="Changed at …"
					aria-label="Version name"
					value={editor.commitName}
					oninput={(e: Event) => { editor.commitName = (e.currentTarget as HTMLInputElement).value; }}
				/>
				{#if canRelease}
					<label class="flex items-center gap-1.5 text-sm">
						<Checkbox
							checked={editor.commitRelease}
							onCheckedChange={(checked: boolean) => { editor.commitRelease = checked; }}
						/>
						Release
					</label>
				{/if}
				<Button size="sm" disabled={ctl.busy || !editable || editor.commitBlockers.length > 0} onclick={() => ctl.commit(canRelease)}>Commit</Button>
				<Button variant="ghost" size="sm" disabled={ctl.busy} onclick={() => ctl.discard()}>Discard</Button>
				{#if editor.commitBlockers.length > 0}
					<span class="text-xs text-red-700 dark:text-red-400">Cannot commit: {editor.commitBlockers.join(', ')}</span>
				{/if}
			</div>
		{/if}
	{/if}
</div>

<LibraryFormDialog bind:this={formDialog} groups={ctl.groups} />
