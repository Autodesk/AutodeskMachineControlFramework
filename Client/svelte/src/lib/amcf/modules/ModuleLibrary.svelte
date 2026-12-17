<script lang="ts">
	import { untrack } from 'svelte';
	import { useModuleTick } from '$lib/amcf/poll.svelte';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Switch } from '$lib/components/ui/switch/index.js';
	import { Label } from '$lib/components/ui/label/index.js';
	import Plus from '@lucide/svelte/icons/plus';
	import FolderPlus from '@lucide/svelte/icons/folder-plus';
	import Upload from '@lucide/svelte/icons/upload';
	import LibraryEntryList from './library/LibraryEntryList.svelte';
	import LibraryEntryDetail from './library/LibraryEntryDetail.svelte';
	import LibraryFormDialog from './library/LibraryFormDialog.svelte';
	import { LibraryController } from './library/libraryController.svelte';

	let { module, app }: { module: any; app: any } = $props();
	const poll = useModuleTick(() => module);

	const ctl = new LibraryController(() => app, () => module);

	let visible = $derived.by(() => { poll.v; return module.visible !== false; });
	let kind = $derived.by(() => { poll.v; return String(module.kind ?? ''); });
	let headID = $derived.by(() => { poll.v; return Number(module.libraryheadid); });
	let caption = $derived.by(() => { poll.v; return String(module.caption ?? ''); });
	let canEdit = $derived.by(() => { poll.v; return module.canedit === true; });
	let canRelease = $derived.by(() => { poll.v; return module.canrelease === true; });
	let canSelect = $derived.by(() => { poll.v; return module.canselect === true; });

	let title = $derived(ctl.kindInfo?.name || caption || kind);
	let loaded = $derived(ctl.kindInfo?.loaded ?? null);

	let formDialog: LibraryFormDialog | undefined = $state();
	let importInput: HTMLInputElement | undefined = $state();

	// The head id changes with every change of the library (entries, groups, heads, releases, selection, loaded entry).
	$effect(() => {
		kind;
		headID;
		ctl.showArchived;
		untrack(() => ctl.refresh());
	});

	function newEntry() {
		formDialog?.show({
			title: 'New entry',
			submitLabel: 'Create',
			fields: { description: true, group: true },
			submit: (values) => ctl.createEntry(values),
		});
	}

	function newGroup() {
		formDialog?.show({
			title: 'New group',
			submitLabel: 'Create',
			fields: { sortorder: true },
			submit: (values) => ctl.createGroup(values),
		});
	}

	function importFile(file: File | undefined) {
		if (file) ctl.importEntry(file);
		if (importInput) importInput.value = '';
	}

	function migrateAll() {
		if (!confirm('Create a version for this software\'s schema for every entry that only has versions of older schemas?')) return;
		ctl.migrateAll();
	}
</script>

{#if visible}
	<div class="w-full flex flex-col gap-2" style="min-height: 500px; height: 70vh;">
		<div class="flex flex-wrap items-center gap-2">
			<h2 class="text-base font-semibold">{title}</h2>
			{#if ctl.runtimeSchemaVersion > 0}
				<Badge variant="outline">schema v{ctl.runtimeSchemaVersion}</Badge>
			{/if}
			<span class="text-xs text-muted-foreground">
				{#if loaded}
					Loaded: {loaded.entryname} · version {loaded.versionnumber}
				{:else}
					Nothing loaded
				{/if}
			</span>
			{#if loaded?.migratedinmemory}
				<span class="text-xs text-amber-700 dark:text-amber-400">(migrated in memory from schema v{loaded.schemaversion})</span>
			{/if}

			<span class="flex-1"></span>

			<div class="flex items-center gap-1.5">
				<Switch id="library-show-archived-{module.uuid}" bind:checked={ctl.showArchived} />
				<Label for="library-show-archived-{module.uuid}" class="text-sm">Show archived</Label>
			</div>
			{#if canEdit}
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={newEntry}><Plus class="size-4" /> New entry</Button>
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={newGroup}><FolderPlus class="size-4" /> New group</Button>
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={() => importInput?.click()}><Upload class="size-4" /> Import</Button>
				<input
					bind:this={importInput}
					type="file"
					accept=".xml,application/xml,text/xml"
					class="hidden"
					onchange={(e) => importFile(e.currentTarget.files?.[0])}
				/>
				<Button variant="ghost" size="sm" disabled={ctl.busy} onclick={migrateAll}>Migrate all</Button>
			{/if}
		</div>

		{#if ctl.message}
			<div
				class={[
					'rounded border px-3 py-1.5 text-xs',
					ctl.messageIsError ? 'border-red-500/40 text-red-700 dark:text-red-300' : 'border-input text-muted-foreground',
				]}
			>
				{ctl.message}
			</div>
		{/if}

		<div class="flex-1 min-h-0 grid grid-cols-[minmax(220px,1fr)_2fr] gap-2">
			<div class="min-h-0 border rounded-md overflow-hidden">
				<LibraryEntryList {ctl} {canEdit} />
			</div>
			<div class="min-h-0 border rounded-md overflow-hidden">
				<LibraryEntryDetail {ctl} {canEdit} {canRelease} {canSelect} />
			</div>
		</div>
	</div>

	<LibraryFormDialog bind:this={formDialog} groups={ctl.groups} />
{/if}
