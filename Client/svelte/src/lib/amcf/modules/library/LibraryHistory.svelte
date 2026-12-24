<script lang="ts">
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryVersionInfo } from './libraryTypes';
	import { formatDate } from './libraryApi';

	let { ctl, canEdit }: { ctl: LibraryController; canEdit: boolean } = $props();

	let versions = $derived([...(ctl.versions?.versions ?? [])].sort((a, b) => b.versionnumber - a.versionnumber));
	let currentUUID = $derived(ctl.versions?.currentuuid ?? '');
	let entryName = $derived(ctl.versions?.name ?? ctl.openSummary?.name ?? 'entry');
	let viewedUUID = $derived.by(() => {
		const version = ctl.editor?.data.version;
		return version && !version.iscurrent ? version.uuid : '';
	});
	let loaded = $derived(ctl.kindInfo?.loaded ?? null);
	let loadedVersionUUID = $derived(loaded && loaded.entryuuid === ctl.openEntryUUID ? loaded.versionuuid : '');

	let numberByUUID = $derived.by(() => {
		const result: Record<string, number> = {};
		for (const version of versions) result[version.uuid] = version.versionnumber;
		return result;
	});

	function restoredFrom(uuid: string): string {
		const number = numberByUUID[uuid];
		return number !== undefined ? `v${number}` : 'an unknown version';
	}

	function view(version: LibraryVersionInfo) {
		ctl.openEntry(ctl.openEntryUUID, version.uuid === currentUUID ? '' : version.uuid);
	}

	async function restore(version: LibraryVersionInfo) {
		const discard = ctl.editor?.dirty ? ' Your unsaved changes will be discarded.' : '';
		const confirmed = await ctl.confirm({
			title: `Restore version ${version.versionnumber}?`,
			message: `Saves the content of version ${version.versionnumber} as a new version on top. The history is kept.${discard}`,
			confirmLabel: 'Restore',
		});
		if (confirmed) ctl.restoreVersion(version);
	}
</script>

<div class="flex flex-col">
	{#if !ctl.versions}
		<div class="p-4 text-sm text-muted-foreground">Loading history…</div>
	{:else if versions.length === 0}
		<div class="p-4 text-sm text-muted-foreground">This entry has no stored versions yet.</div>
	{:else}
		{#each versions as version (version.uuid)}
			{@const isCurrent = version.uuid === currentUUID}
			{@const isViewed = version.uuid === viewedUUID}
			<div
				class={[
					'flex flex-wrap items-start gap-x-3 gap-y-1 border-b px-4 py-2.5',
					isViewed ? 'bg-info/10' : isCurrent && 'bg-muted/50',
					!version.readable && 'opacity-60',
				]}
			>
				<span class="w-10 shrink-0 font-mono text-sm font-bold tabular-nums">v{version.versionnumber}</span>
				<div class="min-w-0 flex-1">
					<div class="flex flex-wrap items-center gap-1.5">
						<span class="truncate text-sm font-medium">{version.name || `Version ${version.versionnumber}`}</span>
						{#if isCurrent}
							<Badge variant="outline" class="border-info/40 bg-info/10 text-[10px] text-info">Current</Badge>
						{/if}
						{#if version.uuid === loadedVersionUUID}
							<Badge variant="outline" class="border-success/40 bg-success/10 text-[10px] text-success">In use</Badge>
						{/if}
						{#if isViewed}
							<Badge variant="outline" class="text-[10px]">Viewing</Badge>
						{/if}
					</div>
					<div class="text-xs text-muted-foreground">
						{formatDate(version.timestamp)} · {version.username || 'unknown user'} · schema v{version.schemaversion}
						{#if version.restoredfromuuid}
							· restored from {restoredFrom(version.restoredfromuuid)}
						{/if}
					</div>
					{#if !version.readable}
						<div class="text-xs italic text-muted-foreground">Written by newer software</div>
					{/if}
				</div>
				<div class="flex flex-wrap gap-1">
					{#if version.readable}
						<Button variant="outline" size="sm" class="h-7 text-xs" disabled={ctl.busy || isViewed || (isCurrent && viewedUUID === '')} onclick={() => view(version)}>
							View
						</Button>
						{#if canEdit && !isCurrent}
							<Button variant="outline" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => restore(version)}>Restore</Button>
						{/if}
					{/if}
					<Button
						variant="ghost"
						size="sm"
						class="h-7 text-xs"
						disabled={ctl.busy}
						onclick={() => ctl.exportVersion(entryName, version.uuid, version.versionnumber)}
					>
						Export
					</Button>
				</div>
			</div>
		{/each}
	{/if}
</div>
