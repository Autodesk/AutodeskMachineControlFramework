<script lang="ts">
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import * as DropdownMenu from '$lib/components/ui/dropdown-menu/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import { Label } from '$lib/components/ui/label/index.js';
	import { Switch } from '$lib/components/ui/switch/index.js';
	import Search from '@lucide/svelte/icons/search';
	import Plus from '@lucide/svelte/icons/plus';
	import FolderPlus from '@lucide/svelte/icons/folder-plus';
	import Upload from '@lucide/svelte/icons/upload';
	import FolderInput from '@lucide/svelte/icons/folder-input';
	import LibraryFormDialog from './LibraryFormDialog.svelte';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryEntrySummary, LibraryGroup } from './libraryTypes';
	import { isUngrouped, sortGroups } from './libraryApi';

	let {
		ctl,
		canEdit,
		title,
		noun,
		onnew,
		onimport,
		onnewgroup,
	}: {
		ctl: LibraryController;
		canEdit: boolean;
		title: string;
		noun: string;
		onnew: () => void;
		onimport: () => void;
		onnewgroup: () => void;
	} = $props();

	interface Section {
		key: string;
		group: LibraryGroup | null;
		entries: LibraryEntrySummary[];
		// All entries of the group, archived and filtered ones included.
		total: number;
	}

	const switchId = $props.id();

	let open = $state(false);
	let search = $state('');
	let showArchived = $state(false);
	let groupDialog: LibraryFormDialog | undefined = $state();

	export function show() {
		search = '';
		open = true;
	}

	let sortedGroups = $derived(sortGroups(ctl.groups));

	let matching = $derived.by(() => {
		const term = search.trim().toLowerCase();
		return ctl.entries
			.filter((entry) => term === '' || entry.name.toLowerCase().includes(term) || (entry.description ?? '').toLowerCase().includes(term))
			.sort((a, b) => a.name.localeCompare(b.name));
	});

	let sections: Section[] = $derived.by(() => {
		const known = new Set(ctl.groups.map((group) => group.uuid));
		const inGroup = (entry: LibraryEntrySummary, group: LibraryGroup | null) =>
			group ? entry.groupuuid === group.uuid : isUngrouped(entry.groupuuid) || !known.has(entry.groupuuid);
		const searching = search.trim() !== '';
		const result: Section[] = [...sortedGroups, null].map((group) => ({
			key: group?.uuid ?? '',
			group,
			entries: matching.filter((entry) => !entry.archived && inGroup(entry, group)),
			total: ctl.entries.filter((entry) => inGroup(entry, group)).length,
		}));
		// Empty groups stay visible so that they can be renamed or deleted, unless a search is active.
		return result.filter((section) => section.entries.length > 0 || (section.group !== null && !searching));
	});

	let archived = $derived(matching.filter((entry) => entry.archived));

	function openEntry(entry: LibraryEntrySummary) {
		open = false;
		ctl.openEntry(entry.uuid);
	}

	function renameGroup(group: LibraryGroup) {
		groupDialog?.show({
			title: 'Rename group',
			submitLabel: 'Save',
			fields: { sortorder: true },
			initial: { name: group.name, sortorder: group.sortorder },
			submit: (values) => ctl.updateGroup(group.uuid, values),
		});
	}

	async function deleteGroup(group: LibraryGroup) {
		const confirmed = await ctl.confirm({
			title: 'Delete group?',
			message: `Delete the empty group "${group.name}"?`,
			confirmLabel: 'Delete',
			destructive: true,
		});
		if (confirmed) ctl.deleteGroup(group.uuid);
	}
</script>

{#snippet moveMenu(entry: LibraryEntrySummary)}
	<DropdownMenu.Root>
		<DropdownMenu.Trigger>
			{#snippet child({ props })}
				<Button {...props} variant="ghost" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy}>
					<FolderInput class="size-3.5" /> Move to…
				</Button>
			{/snippet}
		</DropdownMenu.Trigger>
		<DropdownMenu.Content align="end" class="w-48">
			{#each sortedGroups as group (group.uuid)}
				<DropdownMenu.Item disabled={entry.groupuuid === group.uuid} onSelect={() => ctl.moveEntry(entry, group.uuid)}>
					{group.name}
				</DropdownMenu.Item>
			{/each}
			<DropdownMenu.Separator />
			<DropdownMenu.Item disabled={isUngrouped(entry.groupuuid)} onSelect={() => ctl.moveEntry(entry, '')}>Ungrouped</DropdownMenu.Item>
		</DropdownMenu.Content>
	</DropdownMenu.Root>
{/snippet}

{#snippet entryRow(entry: LibraryEntrySummary)}
	<div class="flex items-center gap-2 border-t px-4 py-1.5 first:border-t-0">
		<button
			type="button"
			class={[
				'min-w-0 flex-1 truncate text-left text-sm hover:underline',
				entry.archived && 'text-muted-foreground line-through',
				entry.uuid === ctl.openEntryUUID && 'font-semibold',
			]}
			title="Open"
			onclick={() => openEntry(entry)}
		>
			{entry.name}
		</button>
		{#if entry.uuid === ctl.loadedEntryUUID}
			<Badge variant="outline" class="border-success/40 bg-success/10 text-[10px] text-success">In use</Badge>
		{/if}
		{#if canEdit}
			{#if entry.archived}
				<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => ctl.setArchived(entry, false)}>Unarchive</Button>
			{:else}
				{@render moveMenu(entry)}
			{/if}
		{/if}
	</div>
{/snippet}

<Dialog.Root bind:open>
	<Dialog.Content class="flex h-[min(80vh,680px)] flex-col gap-0 p-0 sm:max-w-[640px]">
		<Dialog.Header class="border-b px-5 py-4">
			<Dialog.Title>Manage {title}</Dialog.Title>
			<Dialog.Description>Groups, moving between groups and archived entries.</Dialog.Description>
		</Dialog.Header>

		<div class="flex items-center gap-3 border-b px-5 py-2">
			<div class="relative flex-1">
				<Search class="pointer-events-none absolute left-2 top-1/2 size-4 -translate-y-1/2 text-muted-foreground" />
				<Input class="h-8 pl-8 text-sm" placeholder="Search…" aria-label="Search entries" bind:value={search} />
			</div>
			<div class="flex items-center gap-1.5">
				<Switch id={switchId} bind:checked={showArchived} />
				<Label for={switchId} class="text-sm">Show archived</Label>
			</div>
		</div>

		<div class="min-h-0 flex-1 overflow-y-auto">
			{#if sections.length === 0 && (!showArchived || archived.length === 0)}
				<div class="p-5 text-sm text-muted-foreground">
					{search.trim() === '' ? 'No entries yet.' : 'No entries match the search.'}
				</div>
			{/if}

			{#each sections as section (section.key)}
				{@const group = section.group}
				<div class="sticky top-0 z-10 flex items-center gap-2 border-y bg-muted px-4 py-1">
					<span class="min-w-0 flex-1 truncate text-[11px] font-bold uppercase tracking-wider text-muted-foreground">
						{group ? group.name : 'Ungrouped'}
					</span>
					<span class="text-xs tabular-nums text-muted-foreground">{section.entries.length}</span>
					{#if canEdit && group}
						<Button variant="ghost" size="sm" class="h-6 px-2 text-xs" disabled={ctl.busy} onclick={() => renameGroup(group)}>Rename</Button>
						<Button
							variant="ghost"
							size="sm"
							class="h-6 px-2 text-xs"
							disabled={ctl.busy || section.total > 0}
							title={section.total > 0 ? 'Only empty groups can be deleted' : undefined}
							onclick={() => deleteGroup(group)}
						>
							Delete
						</Button>
					{/if}
				</div>
				{#if section.entries.length === 0}
					<div class="px-4 py-1.5 text-xs italic text-muted-foreground">
						{section.total > 0 ? 'Only archived entries' : 'Empty group'}
					</div>
				{/if}
				{#each section.entries as entry (entry.uuid)}
					{@render entryRow(entry)}
				{/each}
			{/each}

			{#if showArchived}
				<div class="sticky top-0 z-10 border-y bg-muted px-4 py-1 text-[11px] font-bold uppercase tracking-wider text-muted-foreground">
					Archived
				</div>
				{#if archived.length === 0}
					<div class="px-4 py-1.5 text-xs italic text-muted-foreground">No archived entries</div>
				{/if}
				{#each archived as entry (entry.uuid)}
					{@render entryRow(entry)}
				{/each}
			{/if}
		</div>

		<Dialog.Footer class="flex-row flex-wrap items-center gap-1.5 border-t px-5 py-3 sm:justify-start">
			{#if canEdit}
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={onnewgroup}>
					<FolderPlus class="size-4" /> New group
				</Button>
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={onnew}>
					<Plus class="size-4" /> New {noun}
				</Button>
				<Button variant="outline" size="sm" class="gap-1" disabled={ctl.busy} onclick={onimport}>
					<Upload class="size-4" /> Import
				</Button>
			{/if}
			<span class="flex-1"></span>
			<Button size="sm" onclick={() => { open = false; }}>Done</Button>
		</Dialog.Footer>
	</Dialog.Content>
</Dialog.Root>

<LibraryFormDialog bind:this={groupDialog} groups={ctl.groups} />
