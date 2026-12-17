<script lang="ts">
	import * as Table from '$lib/components/ui/table/index.js';
	import { ScrollArea } from '$lib/components/ui/scroll-area/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Checkbox } from '$lib/components/ui/checkbox/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import Check from '@lucide/svelte/icons/check';
	import Upload from '@lucide/svelte/icons/upload';
	import Trash2 from '@lucide/svelte/icons/trash-2';

	import { useModuleTick } from '$lib/amcf/poll.svelte';

	let { module, app }: { module: any; app: any } = $props();
	const poll = useModuleTick(() => module);

	let visible = $derived.by(() => { poll.v; return module.visible !== false; });
	let entries = $derived.by(() => { poll.v; return [...(module.entries || [])]; });
	let entrybuttons = $derived.by(() => { poll.v; return module.entrybuttons || []; });
	let runtimeSchemaVersion = $derived.by(() => { poll.v; return Number(module.runtimeSchemaVersion) || 0; });

	const MAX_INDENT = 8;

	interface ListRow {
		key: string;
		heading?: string;
		config?: any;
		depth: number;
	}

	function schemaOf (config: any): number {
		return Number(config.schemaVersion) || 0;
	}

	let versionByUUID = $derived.by(() => {
		const result: Record<string, any> = {};
		for (const config of entries) {
			if (config.configurationUUID) result[config.configurationUUID] = config;
		}
		return result;
	});

	// Branches by schema version (this software's first), each ordered as a tree by parentUUID.
	// A single child continues at its parent's depth, so only forks are indented.
	let rows: ListRow[] = $derived.by(() => {
		if (!entries.some((config) => schemaOf(config) !== 0)) {
			return [...entries]
				.sort((a, b) => b.configurationVersion - a.configurationVersion)
				.map((config, idx) => ({ key: config.configurationUUID || `row-${idx}`, config, depth: 0 }));
		}

		const schemaVersions: number[] = [];
		for (const config of entries) {
			if (!schemaVersions.includes(schemaOf(config))) schemaVersions.push(schemaOf(config));
		}
		schemaVersions.sort((a, b) => (a === runtimeSchemaVersion ? -1 : b === runtimeSchemaVersion ? 1 : b - a));

		const byVersion = (a: any, b: any) => a.configurationVersion - b.configurationVersion;
		const result: ListRow[] = [];
		for (const schemaVersion of schemaVersions) {
			const branch = entries.filter((config) => schemaOf(config) === schemaVersion).sort(byVersion);
			const children: Record<string, any[]> = {};
			const roots: any[] = [];
			for (const config of branch) {
				const parent = config.parentUUID ? versionByUUID[config.parentUUID] : undefined;
				if (parent && parent !== config && schemaOf(parent) === schemaVersion) (children[parent.configurationUUID] ??= []).push(config);
				else roots.push(config);
			}

			result.push({
				key: `branch-${schemaVersion}`,
				heading: schemaVersion === runtimeSchemaVersion ? `Schema v${schemaVersion} · this software` : `Schema v${schemaVersion}`,
				depth: 0,
			});

			const visited: Record<string, boolean> = {};
			const stack = roots.slice().reverse().map((config) => ({ config, depth: 0 }));
			while (stack.length > 0) {
				const { config, depth } = stack.pop()!;
				const uuid = config.configurationUUID;
				if (visited[uuid]) continue;
				visited[uuid] = true;
				result.push({ key: uuid, config, depth });
				const kids = children[uuid] ?? [];
				const childDepth = kids.length > 1 ? depth + 1 : depth;
				for (let i = kids.length - 1; i >= 0; i--) stack.push({ config: kids[i], depth: childDepth });
			}
			// Versions caught in a parent cycle are not reachable from a root; list them anyway.
			for (const config of branch) {
				if (!visited[config.configurationUUID]) result.push({ key: config.configurationUUID, config, depth: 0 });
			}
		}
		return result;
	});

	function versionLabel (uuid: string): string {
		const config = versionByUUID[uuid];
		return config ? `v${config.configurationVersion}` : 'an unknown version';
	}

	function formatDate (ts: string): string {
		if (!ts) return '';
		try {
			const d = new Date(ts.replace(' UTC', 'Z').replace('Z UTC', 'Z'));
			return d.toLocaleString([], { dateStyle: 'short', timeStyle: 'short' });
		} catch { return ts; }
	}

	function getActions (item: any) {
		if (entrybuttons.length > 0) return entrybuttons;
		return [
			{ uuid: 'load',     caption: 'Load',       selectevent: 'loadconfiguration' },
			{ uuid: 'activate', caption: 'Set Active',  selectevent: 'setactiveconfiguration' },
			{ uuid: 'delete',   caption: 'Delete',      selectevent: 'deleteconfiguration' },
		];
	}

	function triggerAction (action: any, config: any) {
		if (action.selectevent && app) {
			const formvalues: Record<string, string> = {};
			if (module.selectionvalueuuid)
				formvalues[module.selectionvalueuuid] = config.configurationUUID;
			if (module.buttonvalueuuid)
				formvalues[module.buttonvalueuuid] = action.uuid;
			app.triggerUIEvent(action.selectevent, module.uuid, formvalues);
		}
	}
</script>

{#if visible}
	<!-- Fills the space its container gives it (a grid cell) and scrolls inside; in a
	     stacked page it takes its natural height, at most one screen. -->
	<div class="w-full flex-1 min-h-0 max-h-screen flex flex-col border rounded-md overflow-hidden">
		<ScrollArea class="flex-1 min-h-0">
			<Table.Root>
				<Table.Header class="sticky top-0 bg-muted z-10">
					<Table.Row>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[70px] text-center">Active</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[80px] text-center">Version</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider">Name</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[140px]">Upload Time</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[100px]">User</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider">Actions</Table.Head>
					</Table.Row>
				</Table.Header>
				<Table.Body>
					{#if entries.length === 0}
						<Table.Row>
							<Table.Cell colspan={6} class="text-center py-8 text-muted-foreground text-sm">
								{module.loadingtext || 'No configurations available.'}
							</Table.Cell>
						</Table.Row>
					{:else}
						{#each rows as row (row.key)}
							{#if row.heading !== undefined}
								<Table.Row class="bg-muted/40 hover:bg-muted/40">
									<Table.Cell colspan={6} class="py-1 text-xs font-semibold uppercase tracking-wider text-muted-foreground">
										{row.heading}
									</Table.Cell>
								</Table.Row>
							{:else}
							{@const config = row.config}
							<Table.Row class="hover:bg-muted/50 transition-colors">
								<Table.Cell class="text-center py-1.5">
									{#if config.configurationActive}
										<Check class="h-4 w-4 text-green-600 inline-block" />
									{/if}
								</Table.Cell>
								<Table.Cell class="text-sm text-center py-1.5 tabular-nums">{config.configurationVersion}</Table.Cell>
								<Table.Cell class="text-sm font-medium py-1.5 max-w-[360px]">
									<div class="flex items-center gap-1.5 min-w-0" style:padding-left="{Math.min(row.depth, MAX_INDENT) * 14}px">
										{#if row.depth > 0}
											<span class="-mt-1.5 inline-block h-3 w-2.5 shrink-0 rounded-bl-sm border-b border-l border-muted-foreground/50"></span>
										{/if}
										<span class="truncate" title={config.configurationName}>{config.configurationName}</span>
										{#if config.branchHead}
											<Badge variant="info" class="text-[10px]">Head</Badge>
										{/if}
										{#if config.restoredFromUUID}
											<Badge variant="outline" class="text-[10px]">restored from {versionLabel(config.restoredFromUUID)}</Badge>
										{/if}
										{#if config.elevatedFromUUID}
											<Badge variant="outline" class="text-[10px]">elevated from {versionLabel(config.elevatedFromUUID)}</Badge>
										{/if}
									</div>
								</Table.Cell>
								<Table.Cell class="text-xs text-muted-foreground py-1.5">{formatDate(config.configurationTimestamp)}</Table.Cell>
								<Table.Cell class="text-sm py-1.5">{config.userName}</Table.Cell>
								<Table.Cell class="py-1.5">
									<div class="flex gap-1">
										{#each getActions(config) as action (action.uuid)}
											<Button
												variant="outline"
												size="sm"
												class="h-7 text-xs"
												onclick={() => triggerAction(action, config)}
											>
												{action.caption}
											</Button>
										{/each}
									</div>
								</Table.Cell>
							</Table.Row>
							{/if}
						{/each}
					{/if}
				</Table.Body>
			</Table.Root>
		</ScrollArea>
	</div>
{/if}
