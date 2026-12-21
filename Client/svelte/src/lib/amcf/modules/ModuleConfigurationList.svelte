<script lang="ts">
	import * as Table from '$lib/components/ui/table/index.js';
	import { ScrollArea } from '$lib/components/ui/scroll-area/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';

	import { useModuleTick } from '$lib/amcf/poll.svelte';

	let { module, app }: { module: any; app: any } = $props();
	const poll = useModuleTick(() => module);

	let visible = $derived.by(() => { poll.v; return module.visible !== false; });
	let entries = $derived.by(() => { poll.v; return [...(module.entries || [])]; });
	let entrybuttons = $derived.by(() => { poll.v; return module.entrybuttons || []; });
	let runtimeSchemaVersion = $derived.by(() => { poll.v; return Number(module.runtimeSchemaVersion) || 0; });

	// Linear history, newest first.
	let rows = $derived([...entries].sort((a, b) => (Number(b.configurationVersion) || 0) - (Number(a.configurationVersion) || 0)));

	let versionByUUID = $derived.by(() => {
		const result: Record<string, any> = {};
		for (const config of entries) {
			if (config.configurationUUID) result[config.configurationUUID] = config;
		}
		return result;
	});

	function schemaOf (config: any): number {
		return Number(config.schemaVersion) || 0;
	}

	function isNewerSchema (config: any): boolean {
		return runtimeSchemaVersion > 0 && schemaOf(config) > runtimeSchemaVersion;
	}

	function versionLabel (uuid: string): string {
		const config = versionByUUID[uuid];
		return config ? `v${config.configurationVersion}` : 'an unknown version';
	}

	function formatDate (ts: string): string {
		if (!ts) return '';
		try {
			const d = new Date(ts.replace(' UTC', 'Z').replace('Z UTC', 'Z'));
			if (Number.isNaN(d.getTime())) return ts;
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
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[80px] text-center">Version</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider">Name</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[140px]">Saved</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[100px]">User</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[70px] text-center">Schema</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider">Actions</Table.Head>
					</Table.Row>
				</Table.Header>
				<Table.Body>
					{#if rows.length === 0}
						<Table.Row>
							<Table.Cell colspan={6} class="text-center py-8 text-muted-foreground text-sm">
								{module.loadingtext || 'No configurations available.'}
							</Table.Cell>
						</Table.Row>
					{:else}
						{#each rows as config, idx (config.configurationUUID || `row-${idx}`)}
							{@const newer = isNewerSchema(config)}
							<Table.Row class={['transition-colors', config.configurationActive ? 'bg-muted/50 hover:bg-muted/70' : 'hover:bg-muted/50']}>
								<Table.Cell class={['text-sm text-center py-1.5 tabular-nums font-semibold', newer && 'text-muted-foreground']}>
									{config.configurationVersion}
								</Table.Cell>
								<Table.Cell class="text-sm py-1.5 max-w-[420px]">
									<div class="flex items-center gap-1.5 min-w-0">
										<span class={['truncate font-medium', newer && 'text-muted-foreground']} title={config.configurationName}>{config.configurationName}</span>
										{#if config.configurationActive}
											<Badge variant="outline" class="border-info/40 bg-info/10 text-[10px] text-info">Current</Badge>
										{/if}
										{#if config.configurationApplied}
											<Badge variant="outline" class="border-success/40 bg-success/10 text-[10px] text-success" title="The runtime parameters were last applied from this version">Applied</Badge>
										{/if}
									</div>
									{#if config.restoredFromUUID || newer}
										<div class="text-xs text-muted-foreground">
											{#if config.restoredFromUUID}
												restored from {versionLabel(config.restoredFromUUID)}
											{/if}
											{#if config.restoredFromUUID && newer}
												·
											{/if}
											{#if newer}
												<span class="italic">Written by newer software</span>
											{/if}
										</div>
									{/if}
								</Table.Cell>
								<Table.Cell class="text-xs text-muted-foreground py-1.5">{formatDate(config.configurationTimestamp)}</Table.Cell>
								<Table.Cell class={['text-sm py-1.5', newer && 'text-muted-foreground']}>{config.userName}</Table.Cell>
								<Table.Cell class="text-xs text-muted-foreground text-center py-1.5 tabular-nums">
									{schemaOf(config) > 0 ? `v${schemaOf(config)}` : ''}
								</Table.Cell>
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
						{/each}
					{/if}
				</Table.Body>
			</Table.Root>
		</ScrollArea>
	</div>
{/if}
