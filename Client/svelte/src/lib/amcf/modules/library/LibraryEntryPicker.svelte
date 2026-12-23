<script lang="ts">
	import { Popover } from 'bits-ui';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import ChevronDown from '@lucide/svelte/icons/chevron-down';
	import Search from '@lucide/svelte/icons/search';
	import Plus from '@lucide/svelte/icons/plus';
	import Upload from '@lucide/svelte/icons/upload';
	import Settings2 from '@lucide/svelte/icons/settings-2';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryEntrySummary } from './libraryTypes';
	import { isUngrouped, sortGroups } from './libraryApi';

	let {
		ctl,
		canEdit,
		label,
		noun,
		onnew,
		onimport,
		onmanage,
	}: {
		ctl: LibraryController;
		canEdit: boolean;
		label: string;
		noun: string;
		onnew: () => void;
		onimport: () => void;
		onmanage: () => void;
	} = $props();

	interface Section {
		key: string;
		name: string;
		entries: LibraryEntrySummary[];
	}

	let open = $state(false);
	let search = $state('');
	let activeIndex = $state(0);

	let openName = $derived(ctl.openSummary?.name ?? ctl.editor?.data.entry.name ?? '');
	let openGroupUUID = $derived(ctl.openSummary?.groupuuid ?? ctl.editor?.data.entry.groupuuid ?? '');
	let openArchived = $derived(ctl.openSummary?.archived ?? ctl.editor?.data.entry.archived ?? false);

	// Archived entries are only listed in the Manage dialog.
	let sections: Section[] = $derived.by(() => {
		const term = search.trim().toLowerCase();
		const entries = ctl.entries
			.filter((entry) => !entry.archived)
			.filter((entry) => term === '' || entry.name.toLowerCase().includes(term) || (entry.description ?? '').toLowerCase().includes(term))
			.sort((a, b) => a.name.localeCompare(b.name));
		const known = new Set(ctl.groups.map((group) => group.uuid));
		const result: Section[] = sortGroups(ctl.groups).map((group) => ({
			key: group.uuid,
			name: group.name,
			entries: entries.filter((entry) => entry.groupuuid === group.uuid),
		}));
		result.push({
			key: '',
			name: 'Ungrouped',
			entries: entries.filter((entry) => isUngrouped(entry.groupuuid) || !known.has(entry.groupuuid)),
		});
		return result.filter((section) => section.entries.length > 0);
	});

	let flat = $derived(sections.flatMap((section) => section.entries));

	function indexOf(entry: LibraryEntrySummary): number {
		return flat.indexOf(entry);
	}

	function onOpenChange(next: boolean) {
		if (!next) return;
		search = '';
		const current = flat.findIndex((entry) => entry.uuid === ctl.openEntryUUID);
		activeIndex = current >= 0 ? current : 0;
	}

	function choose(entry: LibraryEntrySummary | undefined) {
		if (!entry) return;
		open = false;
		ctl.openEntry(entry.uuid);
	}

	function footerAction(action: () => void) {
		open = false;
		action();
	}

	function scrollActiveIntoView() {
		const element = document.getElementById(`library-picker-option-${activeIndex}`);
		element?.scrollIntoView({ block: 'nearest' });
	}

	function onSearchKeydown(event: KeyboardEvent) {
		if (flat.length === 0) return;
		if (event.key === 'ArrowDown') {
			event.preventDefault();
			activeIndex = (activeIndex + 1) % flat.length;
			scrollActiveIntoView();
		} else if (event.key === 'ArrowUp') {
			event.preventDefault();
			activeIndex = (activeIndex - 1 + flat.length) % flat.length;
			scrollActiveIntoView();
		} else if (event.key === 'Enter') {
			event.preventDefault();
			choose(flat[Math.min(activeIndex, flat.length - 1)]);
		}
	}

	function focusOnMount(node: HTMLElement) {
		node.focus();
	}

	function onSearchInput() {
		activeIndex = 0;
	}
</script>

<div class="flex flex-col gap-1">
	<span class="text-[11px] font-semibold uppercase tracking-wider text-muted-foreground">{label}</span>
	<Popover.Root bind:open {onOpenChange}>
		<Popover.Trigger
			class="flex h-10 w-full items-center gap-2 rounded-md border bg-background px-3 text-left shadow-xs transition-colors hover:bg-muted/60 focus-visible:outline-none focus-visible:ring-[3px] focus-visible:ring-ring/50 disabled:opacity-50"
			disabled={!ctl.listsLoaded}
		>
			<span class={['min-w-0 flex-1 truncate text-sm font-semibold', openArchived && 'text-muted-foreground line-through']}>
				{openName || (ctl.listsLoaded ? 'Choose…' : 'Loading…')}
			</span>
			{#if openName}
				<Badge variant="secondary" class="max-w-28 truncate text-[10px]">{ctl.groupName(openGroupUUID)}</Badge>
			{/if}
			<ChevronDown class="size-4 shrink-0 text-muted-foreground" />
		</Popover.Trigger>
		<Popover.Portal>
			<Popover.Content
				side="bottom"
				align="start"
				sideOffset={4}
				class="z-50 flex max-h-[min(70vh,560px)] w-[340px] flex-col overflow-hidden rounded-lg border bg-popover text-popover-foreground shadow-lg outline-none"
				onOpenAutoFocus={(event: Event) => event.preventDefault()}
			>
				<div class="border-b p-2">
					<div class="relative">
						<Search class="pointer-events-none absolute left-2 top-1/2 size-4 -translate-y-1/2 text-muted-foreground" />
						<input
							{@attach focusOnMount}
							bind:value={search}
							type="search"
							class="h-8 w-full rounded-md border border-input bg-transparent pl-8 pr-2 text-sm outline-none focus-visible:ring-[3px] focus-visible:ring-ring/50"
							placeholder="Search…"
							aria-label="Search entries"
							autocomplete="off"
							oninput={onSearchInput}
							onkeydown={onSearchKeydown}
						/>
					</div>
				</div>

				<div class="min-h-0 flex-1 overflow-y-auto">
					{#if flat.length === 0}
						<div class="p-4 text-sm text-muted-foreground">
							{search.trim() === '' ? 'No entries yet.' : 'No entries match the search.'}
						</div>
					{:else}
						{#each sections as section (section.key)}
							<div class="sticky top-0 z-10 border-t bg-muted px-3 py-1 text-[10.5px] font-bold uppercase tracking-wider text-muted-foreground first:border-t-0">
								{section.name}
							</div>
							{#each section.entries as entry (entry.uuid)}
								{@const index = indexOf(entry)}
								{@const isOpen = entry.uuid === ctl.openEntryUUID}
								<button
									type="button"
									id="library-picker-option-{index}"
									class={[
										'flex w-full items-center gap-2 px-3 py-1.5 text-left text-sm text-foreground',
										index === activeIndex ? 'bg-info/15' : 'hover:bg-muted/70',
										isOpen && 'font-semibold',
									]}
									aria-current={isOpen ? 'true' : undefined}
									onmouseenter={() => { activeIndex = index; }}
									onclick={() => choose(entry)}
								>
									<span class="min-w-0 flex-1 truncate">{entry.name}</span>
									{#if entry.uuid === ctl.loadedEntryUUID}
										<Badge variant="outline" class="border-success/40 bg-success/10 text-[10px] text-success">In use</Badge>
									{/if}
								</button>
							{/each}
						{/each}
					{/if}
				</div>

				<div class="flex flex-wrap gap-1.5 border-t bg-muted/30 p-2">
					{#if canEdit}
						<Button variant="outline" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={() => footerAction(onnew)}>
							<Plus class="size-3.5" /> New {noun}
						</Button>
						<Button variant="outline" size="sm" class="h-7 gap-1 text-xs" disabled={ctl.busy} onclick={() => footerAction(onimport)}>
							<Upload class="size-3.5" /> Import
						</Button>
					{/if}
					<span class="flex-1"></span>
					<Button variant="ghost" size="sm" class="h-7 gap-1 text-xs" onclick={() => footerAction(onmanage)}>
						<Settings2 class="size-3.5" /> Manage…
					</Button>
				</div>
			</Popover.Content>
		</Popover.Portal>
	</Popover.Root>
</div>
