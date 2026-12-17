<script lang="ts">
	import * as DropdownMenu from '$lib/components/ui/dropdown-menu/index.js';
	import { ScrollArea } from '$lib/components/ui/scroll-area/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import Search from '@lucide/svelte/icons/search';
	import Ellipsis from '@lucide/svelte/icons/ellipsis';
	import Pencil from '@lucide/svelte/icons/pencil';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import LibraryFormDialog from './LibraryFormDialog.svelte';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryEntrySummary, LibraryGroup } from './libraryTypes';
	import { isUngrouped, releaseState } from './libraryApi';

	let { ctl, canEdit }: { ctl: LibraryController; canEdit: boolean } = $props();

	let search = $state('');
	let groupDialog: LibraryFormDialog | undefined = $state();

	interface Section {
		key: string;
		group: LibraryGroup | null;
		entries: LibraryEntrySummary[];
	}

	let filtered = $derived.by(() => {
		const term = search.trim().toLowerCase();
		const entries = term === ''
			? ctl.entries
			: ctl.entries.filter((entry) => entry.name.toLowerCase().includes(term) || (entry.description ?? '').toLowerCase().includes(term));
		return [...entries].sort((a, b) => a.name.localeCompare(b.name));
	});

	let sections: Section[] = $derived.by(() => {
		const known = new Map(ctl.groups.map((group) => [group.uuid, group]));
		const sorted = [...ctl.groups].sort((a, b) => a.sortorder - b.sortorder || a.name.localeCompare(b.name));
		const result: Section[] = sorted.map((group) => ({
			key: group.uuid,
			group,
			entries: filtered.filter((entry) => entry.groupuuid === group.uuid),
		}));
		result.push({
			key: '',
			group: null,
			entries: filtered.filter((entry) => isUngrouped(entry.groupuuid) || !known.has(entry.groupuuid)),
		});
		// Empty groups stay visible (so they can be managed) unless a search is active.
		return result.filter((section) => section.entries.length > 0 || (section.group !== null && search.trim() === ''));
	});

	let loadedEntryUUID = $derived(ctl.kindInfo?.loaded?.entryuuid ?? '');

	function releaseVariant(release: string): 'success' | 'outline' | 'secondary' {
		if (release === 'Released') return 'success';
		if (release === 'Draft') return 'outline';
		return 'secondary';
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

	function deleteGroup(group: LibraryGroup) {
		if (!confirm(`Delete the group "${group.name}"? Its entries become ungrouped.`)) return;
		ctl.deleteGroup(group.uuid);
	}
</script>

<div class="flex flex-col min-h-0 h-full">
	<div class="p-2 border-b">
		<div class="relative">
			<Search class="absolute left-2 top-1/2 -translate-y-1/2 h-4 w-4 text-muted-foreground" />
			<Input class="h-8 pl-8 text-sm" placeholder="Search entries…" bind:value={search} />
		</div>
	</div>

	<ScrollArea class="flex-1 min-h-0">
		{#if !ctl.listsLoaded}
			<div class="p-4 text-sm text-muted-foreground">Loading…</div>
		{:else if sections.length === 0}
			<div class="p-4 text-sm text-muted-foreground">
				{search.trim() === '' ? 'No entries yet.' : 'No entries match the search.'}
			</div>
		{:else}
			{#each sections as section (section.key)}
				<div class="border-b last:border-b-0">
					<div class="sticky top-0 z-10 flex items-center gap-1 bg-muted px-2 py-1">
						<span class="flex-1 truncate text-xs font-semibold uppercase tracking-wider text-muted-foreground">
							{section.group ? section.group.name : 'Ungrouped'}
						</span>
						<span class="text-xs text-muted-foreground tabular-nums">{section.entries.length}</span>
						{#if canEdit && section.group}
							{@const group = section.group}
							<DropdownMenu.Root>
								<DropdownMenu.Trigger>
									{#snippet child({ props })}
										<Button {...props} variant="ghost" size="icon" class="size-6" aria-label="Group actions" disabled={ctl.busy}>
											<Ellipsis class="size-4" />
										</Button>
									{/snippet}
								</DropdownMenu.Trigger>
								<DropdownMenu.Content align="end" class="w-40">
									<DropdownMenu.Item onSelect={() => renameGroup(group)}>
										<Pencil class="size-4" /> Rename
									</DropdownMenu.Item>
									<DropdownMenu.Item onSelect={() => deleteGroup(group)}>
										<Trash2 class="size-4" /> Delete
									</DropdownMenu.Item>
								</DropdownMenu.Content>
							</DropdownMenu.Root>
						{/if}
					</div>

					{#if section.entries.length === 0}
						<div class="px-3 py-2 text-xs italic text-muted-foreground">No entries</div>
					{/if}

					{#each section.entries as entry (entry.uuid)}
						{@const release = releaseState(entry)}
						<button
							type="button"
							class={[
								'w-full text-left px-3 py-2 border-t first:border-t-0 transition-colors hover:bg-muted/50',
								entry.uuid === ctl.openEntryUUID && 'bg-accent text-accent-foreground',
							]}
							onclick={() => ctl.openEntry(entry.uuid)}
						>
							<div class={['text-sm font-medium truncate', entry.archived && 'text-muted-foreground line-through']}>{entry.name}</div>
							{#if entry.description}
								<div class="text-xs text-muted-foreground truncate">{entry.description}</div>
							{/if}
							<div class="mt-1 flex flex-wrap gap-1">
								{#if entry.uuid === ctl.selectedEntryUUID}
									<Badge variant="info" class="text-[10px]">Selected</Badge>
								{/if}
								{#if entry.uuid === loadedEntryUUID}
									<Badge variant="success" class="text-[10px]">Loaded</Badge>
								{/if}
								{#if entry.archived}
									<Badge variant="secondary" class="text-[10px]">Archived</Badge>
								{/if}
								<Badge variant={releaseVariant(release)} class="text-[10px]">{release}</Badge>
							</div>
						</button>
					{/each}
				</div>
			{/each}
		{/if}
	</ScrollArea>
</div>

<LibraryFormDialog bind:this={groupDialog} groups={ctl.groups} />
