<script lang="ts">
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import GitBranch from '@lucide/svelte/icons/git-branch';
	import type { LibraryController } from './libraryController.svelte';
	import type { LibraryVersionInfo } from './libraryTypes';
	import { formatDate } from './libraryApi';

	let { ctl, canEdit, canRelease }: { ctl: LibraryController; canEdit: boolean; canRelease: boolean } = $props();

	interface BranchView {
		schemaVersion: number;
		isRuntime: boolean;
		headUUID: string;
		releasedUUID: string;
		roots: LibraryVersionInfo[];
	}

	let tree = $derived.by(() => {
		const data = ctl.versions;
		const versions = data?.versions ?? [];
		const branchInfos = data?.branches ?? [];
		const runtime = Number(data?.runtimeschemaversion ?? ctl.runtimeSchemaVersion) || 0;

		const byUUID: Record<string, LibraryVersionInfo> = {};
		for (const version of versions) byUUID[version.uuid] = version;

		const schemaVersions: number[] = [];
		for (const schemaVersion of [...branchInfos.map((branch) => branch.schemaversion), ...versions.map((version) => version.schemaversion)]) {
			if (!schemaVersions.includes(schemaVersion)) schemaVersions.push(schemaVersion);
		}
		schemaVersions.sort((a, b) => (a === runtime ? -1 : b === runtime ? 1 : b - a));

		// Roots are versions without a parent in the same branch (first versions, or elevated from another schema).
		const children: Record<string, LibraryVersionInfo[]> = {};
		const roots: Record<number, LibraryVersionInfo[]> = {};
		for (const version of versions) {
			const parent = version.parentuuid ? byUUID[version.parentuuid] : undefined;
			if (parent && parent.schemaversion === version.schemaversion) (children[parent.uuid] ??= []).push(version);
			else (roots[version.schemaversion] ??= []).push(version);
		}
		const byNumber = (a: LibraryVersionInfo, b: LibraryVersionInfo) => a.versionnumber - b.versionnumber;
		for (const list of Object.values(children)) list.sort(byNumber);
		for (const list of Object.values(roots)) list.sort(byNumber);

		const branches: BranchView[] = schemaVersions.map((schemaVersion) => {
			const info = branchInfos.find((branch) => branch.schemaversion === schemaVersion);
			return {
				schemaVersion,
				isRuntime: schemaVersion === runtime,
				headUUID: info?.headuuid ?? '',
				releasedUUID: info?.releaseduuid ?? '',
				roots: roots[schemaVersion] ?? [],
			};
		});

		return { branches, children, byUUID };
	});

	let entryName = $derived(ctl.versions?.name ?? ctl.openSummary?.name ?? 'entry');
	let viewedUUID = $derived(ctl.editor?.data.version.uuid ?? '');
	let runtimeHeadUUID = $derived(tree.branches.find((branch) => branch.isRuntime)?.headUUID ?? '');

	function numberOf(uuid: string): string {
		const version = tree.byUUID[uuid];
		return version ? `v${version.versionnumber}` : 'an unknown version';
	}

	function view(version: LibraryVersionInfo) {
		ctl.openEntry(ctl.openEntryUUID, version.uuid === runtimeHeadUUID ? '' : version.uuid);
	}

	function restore(version: LibraryVersionInfo) {
		const discard = ctl.editor?.dirty ? ' Your unsaved changes will be discarded.' : '';
		if (!confirm(`Restore v${version.versionnumber} as a new version of this software's branch?${discard}`)) return;
		ctl.restoreVersion(version.uuid);
	}

	function makeHead(version: LibraryVersionInfo) {
		if (ctl.editor?.dirty && !confirm(`Make v${version.versionnumber} the current version? Your unsaved changes will be discarded.`)) return;
		ctl.switchHead(version.uuid);
	}
</script>

{#snippet node(version: LibraryVersionInfo, branch: BranchView, nested: boolean)}
	{@const isHead = version.uuid === branch.headUUID}
	{@const isReleased = version.uuid === branch.releasedUUID}
	{@const kids = tree.children[version.uuid] ?? []}
	<div class={['relative', nested && 'before:absolute before:-left-3 before:top-4 before:w-3 before:border-t before:border-border']}>
		<div
			class={[
				'flex flex-wrap items-start gap-x-3 gap-y-1 rounded-md px-2 py-1.5',
				version.uuid === viewedUUID ? 'bg-accent text-accent-foreground' : 'hover:bg-muted/50',
			]}
		>
			<div class="min-w-0 flex-1">
				<div class="flex flex-wrap items-center gap-1.5">
					<span class="font-mono text-sm font-semibold tabular-nums">v{version.versionnumber}</span>
					{#if version.name}
						<span class="truncate text-sm">{version.name}</span>
					{/if}
					{#if isHead}
						<Badge variant="info" class="text-[10px]">Head</Badge>
					{/if}
					{#if isReleased}
						<Badge variant="success" class="text-[10px]">Released</Badge>
					{/if}
					{#if version.restoredfromuuid}
						<Badge variant="outline" class="text-[10px]">restored from {numberOf(version.restoredfromuuid)}</Badge>
					{/if}
					{#if version.elevatedfromuuid}
						{@const source = tree.byUUID[version.elevatedfromuuid]}
						<Badge variant="outline" class="text-[10px]">
							elevated from {numberOf(version.elevatedfromuuid)}{source ? ` (schema v${source.schemaversion})` : ''}
						</Badge>
					{/if}
				</div>
				<div class="text-xs text-muted-foreground">
					{version.username || 'unknown user'} · {formatDate(version.timestamp)}
				</div>
			</div>
			<div class="flex flex-wrap gap-1">
				<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy || version.uuid === viewedUUID} onclick={() => view(version)}>View</Button>
				{#if canEdit && !(branch.isRuntime && isHead)}
					<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => restore(version)}>Restore</Button>
				{/if}
				{#if canEdit && branch.isRuntime && !isHead}
					<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => makeHead(version)}>Make head</Button>
				{/if}
				{#if canRelease && branch.isRuntime && !isReleased}
					<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => ctl.releaseVersion(version.uuid)}>Release</Button>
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
		{#if kids.length === 1}
			<!-- A single child continues the line at the same level; only forks are indented. -->
			{@render node(kids[0], branch, nested)}
		{:else if kids.length > 1}
			<div class="ml-4 border-l border-border pl-3">
				{#each kids as child (child.uuid)}
					{@render node(child, branch, true)}
				{/each}
			</div>
		{/if}
	</div>
{/snippet}

<div class="flex flex-col gap-4 p-2">
	{#if !ctl.versions}
		<div class="text-sm text-muted-foreground">Loading history…</div>
	{:else if tree.branches.length === 0}
		<div class="text-sm text-muted-foreground">This entry has no stored versions yet.</div>
	{:else}
		{#each tree.branches as branch (branch.schemaVersion)}
			<section class="rounded-md border">
				<div class="flex items-center gap-2 bg-muted px-3 py-1.5">
					<GitBranch class="size-4 text-muted-foreground" />
					<span class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">
						Schema v{branch.schemaVersion}{branch.isRuntime ? ' · this software' : ''}
					</span>
				</div>
				<div class="p-1">
					{#if branch.roots.length === 0}
						<div class="px-2 py-1.5 text-xs italic text-muted-foreground">No versions on this branch yet</div>
					{/if}
					{#each branch.roots as root (root.uuid)}
						{@render node(root, branch, false)}
					{/each}
				</div>
			</section>
		{/each}
	{/if}
</div>
