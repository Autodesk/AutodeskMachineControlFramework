<script lang="ts">
	import * as Table from '$lib/components/ui/table/index.js';
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import { ScrollArea } from '$lib/components/ui/scroll-area/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import Image from '@lucide/svelte/icons/image';
	import Settings2 from '@lucide/svelte/icons/settings-2';

	import { useModuleTick } from '$lib/amcf/poll.svelte';
	import { paginate } from '$lib/amcf/paging';
	import ListPager from '$lib/amcf/ListPager.svelte';
	import { triggerSelectEvent, triggerButtonEvent } from '@core/modules/AMCModule_TableUtils.js';
	import { parseJSONObject } from './library/libraryApi';
	import type { ConfigurationSnapshot } from './library/libraryTypes';

	let { module, app }: { module: any; app: any } = $props();
	const poll = useModuleTick(() => module);

	let visible = $derived.by(() => { poll.v; return module.visible !== false; });
	let entries = $derived.by(() => { poll.v; return [...(module.entries || [])]; });
	let entrybuttons = $derived.by(() => { poll.v; return [...(module.entrybuttons || [])]; });
	let loaded = $derived.by(() => { poll.v; return module.loaded === true; });
	let entriesPerPage = $derived.by(() => { poll.v; return module.entriesperpage; });
	let pageNumber = $state(1);
	let listPage = $derived(paginate(entries, pageNumber, entriesPerPage));
	let detailItem: any = $state(null);

	const nullUUID = '00000000-0000-0000-0000-000000000000';

	function thumbnailURL (uuid: string): string {
		if (!uuid || uuid === nullUUID || !app) return '';
		return app.getImageURL(uuid);
	}

	function formatDate (ts: string): string {
		if (!ts) return '';
		try {
			const d = new Date(ts.replace(' UTC', 'Z').replace('Z UTC', 'Z'));
			return d.toLocaleString([], { dateStyle: 'short', timeStyle: 'short' });
		} catch { return ts; }
	}

	function formatDuration (seconds: number): string {
		if (!seconds || seconds <= 0) return '-';
		const h = Math.floor(seconds / 3600);
		const m = Math.floor((seconds % 3600) / 60);
		const s = Math.floor(seconds % 60);
		if (h > 0) return `${h}h ${m}m ${s}s`;
		if (m > 0) return `${m}m ${s}s`;
		return `${s}s`;
	}

	function statusVariant (status: string): 'success' | 'info' | 'destructive' | 'secondary' {
		const s = (status || '').toLowerCase();
		if (s === 'finished') return 'success';
		if (s === 'running' || s === 'inprocess') return 'info';
		if (s === 'failed' || s === 'error') return 'destructive';
		return 'secondary';
	}

	function selectExecution (exec: any) {
		triggerSelectEvent(app, module, exec.executionUUID);
	}

	function triggerButton (btn: any, exec: any) {
		triggerButtonEvent(app, module, btn, exec.executionUUID);
	}

	let snapshotExecution: any = $state(null);
	let snapshotLoading = $state(false);
	let snapshotError = $state('');
	let snapshotStored = $state(false);
	let snapshot: ConfigurationSnapshot | null = $state.raw(null);
	let overrides: [string, string][] = $state.raw([]);
	let snapshotRequest = 0;

	async function openSnapshot (exec: any) {
		const request = ++snapshotRequest;
		snapshotExecution = exec;
		snapshotLoading = true;
		snapshotError = '';
		snapshotStored = false;
		snapshot = null;
		overrides = [];
		try {
			const response = await app.axiosGetRequest(`/executions/configurationsnapshot?execution=${encodeURIComponent(exec.executionUUID)}`);
			if (request !== snapshotRequest) return;
			const snapshotText = String(response.data?.snapshot ?? '');
			const overridesText = String(response.data?.overrides ?? '');
			snapshotStored = snapshotText.trim() !== '';
			snapshot = parseJSONObject<ConfigurationSnapshot>(snapshotText);
			const overrideMap = parseJSONObject<Record<string, unknown>>(overridesText);
			overrides = overrideMap
				? Object.entries(overrideMap).map(([path, value]): [string, string] => [path, typeof value === 'string' ? value : JSON.stringify(value)])
				: [];
			if (snapshotStored && !snapshot) snapshotError = 'The stored configuration snapshot could not be read.';
			else if (overridesText.trim() !== '' && !overrideMap) snapshotError = 'The stored parameter overrides could not be read.';
		} catch (err: any) {
			if (request !== snapshotRequest) return;
			snapshotError = typeof err?.response?.data?.message === 'string'
				? err.response.data.message
				: (app?.extractErrorMessage ? app.extractErrorMessage(err) : String(err?.message ?? err));
		} finally {
			if (request === snapshotRequest) snapshotLoading = false;
		}
	}

	function closeSnapshot () {
		snapshotRequest++;
		snapshotExecution = null;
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
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[80px]"></Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider">Execution</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[140px]">Started</Table.Head>
						<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[100px]">Status</Table.Head>
						{#if entrybuttons.length > 0}
							<Table.Head class="text-xs font-semibold uppercase tracking-wider w-[140px]">Actions</Table.Head>
						{/if}
						<Table.Head class="w-[44px]"></Table.Head>
					</Table.Row>
				</Table.Header>
				<Table.Body>
					{#if entries.length === 0}
						<Table.Row>
							<Table.Cell colspan={entrybuttons.length > 0 ? 6 : 5} class="text-center py-8 text-muted-foreground text-sm">
								{loaded ? 'No executions available.' : (module.loadingtext || 'Loading…')}
							</Table.Cell>
						</Table.Row>
					{:else}
						{#each listPage.rows as exec, idx (exec.executionUUID || idx)}
							<Table.Row
								class="hover:bg-muted/50 transition-colors cursor-pointer"
								onclick={() => { detailItem = exec; }}
							>
								<Table.Cell class="py-1.5">
									{#if thumbnailURL(exec.executionThumbnail)}
										<img src={thumbnailURL(exec.executionThumbnail)} alt="" class="h-12 w-16 object-cover rounded border" />
									{:else}
										<div class="h-12 w-16 bg-muted rounded border flex items-center justify-center">
											<Image class="h-5 w-5 text-muted-foreground" />
										</div>
									{/if}
								</Table.Cell>
								<Table.Cell class="text-sm py-1.5">
									<div class="font-medium">{exec.executionName}</div>
									{#if exec.executionDescription}
										<div class="text-xs text-muted-foreground">{exec.executionDescription}</div>
									{/if}
								</Table.Cell>
								<Table.Cell class="text-xs text-muted-foreground py-1.5">{formatDate(exec.executionStartTimestamp)}</Table.Cell>
								<Table.Cell class="py-1.5">
									<Badge variant={statusVariant(exec.executionStatus)}>{exec.executionStatus || 'unknown'}</Badge>
								</Table.Cell>
								{#if entrybuttons.length > 0}
									<Table.Cell class="py-1.5">
										<div class="flex gap-1">
											{#each entrybuttons as btn (btn.uuid)}
												<Button
													variant="outline"
													size="sm"
													class="h-7 text-xs"
													onclick={(e: MouseEvent) => { e.stopPropagation(); triggerButton(btn, exec); }}
												>
													{btn.caption}
												</Button>
											{/each}
										</div>
									</Table.Cell>
								{/if}
								<Table.Cell class="py-1.5">
									<Button
										variant="ghost"
										size="icon"
										class="size-7"
										title="Configuration"
										aria-label="Configuration"
										onclick={(e: MouseEvent) => { e.stopPropagation(); openSnapshot(exec); }}
									>
										<Settings2 class="size-4" />
									</Button>
								</Table.Cell>
							</Table.Row>
						{/each}
					{/if}
				</Table.Body>
			</Table.Root>
		</ScrollArea>
		<ListPager {listPage} onPageChange={(page) => { pageNumber = page; }} />
	</div>

	<!-- Detail dialog -->
	<Dialog.Root open={!!detailItem} onOpenChange={(v) => { if (!v) detailItem = null; }}>
		<Dialog.Content class="sm:max-w-[500px]">
			<Dialog.Header>
				<Dialog.Title>{detailItem?.executionName || 'Execution Details'}</Dialog.Title>
				<Dialog.Description>Execution details and history</Dialog.Description>
			</Dialog.Header>
			{#if detailItem}
				<div class="grid grid-cols-[100px_1fr] gap-y-2 gap-x-4 text-sm mt-2">
					{#if thumbnailURL(detailItem.executionThumbnail)}
						<div class="col-span-2 flex justify-center mb-2">
							<img src={thumbnailURL(detailItem.executionThumbnail)} alt="" class="max-h-40 object-contain rounded border" />
						</div>
					{/if}
					<span class="text-muted-foreground">Name</span><span>{detailItem.executionName}</span>
					<span class="text-muted-foreground">Status</span><span><Badge variant={statusVariant(detailItem.executionStatus)}>{detailItem.executionStatus}</Badge></span>
					<span class="text-muted-foreground">Started</span><span>{formatDate(detailItem.executionStartTimestamp)}</span>
					{#if detailItem.executionEndTimestamp}
						<span class="text-muted-foreground">Ended</span><span>{formatDate(detailItem.executionEndTimestamp)}</span>
					{/if}
					<span class="text-muted-foreground">Duration</span><span>{formatDuration(detailItem.executionDuration)}</span>
					<span class="text-muted-foreground">Layers</span><span>{detailItem.executionLayerCount}</span>
					<span class="text-muted-foreground">UUID</span><span class="text-xs font-mono break-all">{detailItem.executionUUID}</span>
				</div>
			{/if}
			<Dialog.Footer class="mt-4">
				<Button variant="outline" onclick={() => { detailItem = null; }}>Close</Button>
			</Dialog.Footer>
		</Dialog.Content>
	</Dialog.Root>

	<!-- Configuration snapshot dialog -->
	<Dialog.Root open={!!snapshotExecution} onOpenChange={(v) => { if (!v) closeSnapshot(); }}>
		<Dialog.Content class="sm:max-w-[760px] max-h-[85vh] overflow-y-auto">
			<Dialog.Header>
				<Dialog.Title>Configuration · {snapshotExecution?.executionName || 'Execution'}</Dialog.Title>
				<Dialog.Description>Machine configurations and library versions used by this build</Dialog.Description>
			</Dialog.Header>

			<div class="flex flex-col gap-4 text-sm">
				{#if snapshotLoading}
					<div class="text-muted-foreground">Loading…</div>
				{:else}
					{#if snapshotError}
						<div class="rounded border border-red-500/40 px-3 py-1.5 text-xs text-red-700 dark:text-red-300">{snapshotError}</div>
					{/if}

					{#if !snapshotStored}
						<div class="text-muted-foreground">No configuration snapshot was stored for this build.</div>
					{:else if snapshot}
						{#if snapshot.timestamp}
							<div><span class="text-muted-foreground">Recorded:</span> {formatDate(snapshot.timestamp)}</div>
						{/if}

						<section class="flex flex-col gap-1">
							<h4 class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">Machine configurations</h4>
							{#if (snapshot.configurations ?? []).length === 0}
								<div class="text-xs italic text-muted-foreground">None</div>
							{:else}
								<div class="rounded-md border">
									<Table.Root>
										<Table.Header>
											<Table.Row>
												<Table.Head class="text-xs">Name</Table.Head>
												<Table.Head class="text-xs w-[100px]">Version</Table.Head>
												<Table.Head class="text-xs w-[90px]">Schema</Table.Head>
											</Table.Row>
										</Table.Header>
										<Table.Body>
											{#each snapshot.configurations ?? [] as configuration, idx (`${configuration.schematype}-${idx}`)}
												<Table.Row>
													<Table.Cell class="py-1.5">
														<div class="font-medium">{configuration.name || configuration.schematype}</div>
														<div class="text-xs text-muted-foreground">{configuration.schematype}</div>
													</Table.Cell>
													<Table.Cell class="py-1.5 tabular-nums">
														{configuration.versionuuid ? `version ${configuration.versionnumber ?? '?'}` : 'none'}
													</Table.Cell>
													<Table.Cell class="py-1.5 tabular-nums">
														{configuration.schemaversion !== undefined ? `v${configuration.schemaversion}` : ''}
													</Table.Cell>
												</Table.Row>
											{/each}
										</Table.Body>
									</Table.Root>
								</div>
							{/if}
						</section>

						<section class="flex flex-col gap-1">
							<h4 class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">Library entries</h4>
							{#if (snapshot.library ?? []).length === 0}
								<div class="text-xs italic text-muted-foreground">None</div>
							{:else}
								<div class="rounded-md border">
									<Table.Root>
										<Table.Header>
											<Table.Row>
												<Table.Head class="text-xs">Kind</Table.Head>
												<Table.Head class="text-xs">Entry</Table.Head>
												<Table.Head class="text-xs">Version</Table.Head>
												<Table.Head class="text-xs w-[90px]">Schema</Table.Head>
											</Table.Row>
										</Table.Header>
										<Table.Body>
											{#each snapshot.library ?? [] as item, idx (`${item.schematype}-${item.entryuuid}-${idx}`)}
												<Table.Row>
													<Table.Cell class="py-1.5 text-xs text-muted-foreground">{item.schematype}</Table.Cell>
													<Table.Cell class="py-1.5 font-medium">{item.entryname}</Table.Cell>
													<Table.Cell class="py-1.5">
														<span class="tabular-nums">{item.versionnumber}</span>
														{#if item.versionname}
															<span class="text-muted-foreground">'{item.versionname}'</span>
														{/if}
														{#if item.migratedinmemory}
															<Badge variant="outline" class="ml-1 text-[10px] text-amber-700 dark:text-amber-400">migrated in memory</Badge>
														{/if}
													</Table.Cell>
													<Table.Cell class="py-1.5 tabular-nums">v{item.schemaversion}</Table.Cell>
												</Table.Row>
											{/each}
										</Table.Body>
									</Table.Root>
								</div>
							{/if}
						</section>

						{@const capabilities = Object.entries(snapshot.capabilities ?? {})}
						{#if capabilities.length > 0}
							<section class="flex flex-col gap-1">
								<h4 class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">Capabilities</h4>
								<div class="grid grid-cols-[minmax(120px,auto)_1fr] gap-x-4 gap-y-0.5 text-xs">
									{#each capabilities as [key, value] (key)}
										<span class="font-mono text-muted-foreground break-all">{key}</span>
										<span class="break-all">{String(value)}</span>
									{/each}
								</div>
							</section>
						{/if}
					{/if}

					{#if overrides.length > 0}
						<section class="flex flex-col gap-1">
							<h4 class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">Parameter overrides</h4>
							<div class="grid grid-cols-[minmax(120px,auto)_1fr] gap-x-4 gap-y-0.5 text-xs">
								{#each overrides as [path, value] (path)}
									<span class="font-mono text-muted-foreground break-all">{path}</span>
									<span class="font-mono break-all">{value}</span>
								{/each}
							</div>
						</section>
					{:else if snapshotStored}
						<div class="text-xs text-muted-foreground">No parameter overrides.</div>
					{/if}
				{/if}
			</div>

			<Dialog.Footer class="mt-4">
				<Button variant="outline" onclick={closeSnapshot}>Close</Button>
			</Dialog.Footer>
		</Dialog.Content>
	</Dialog.Root>
{/if}
