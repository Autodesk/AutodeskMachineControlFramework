<script lang="ts">
	import { untrack } from 'svelte';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import Upload from '@lucide/svelte/icons/upload';
	import History from '@lucide/svelte/icons/history';
	import Download from '@lucide/svelte/icons/download';
	import Undo2 from '@lucide/svelte/icons/undo-2';

	interface AssetVersion {
		uuid: string;
		version: number;
		name: string;
		active: boolean;
	}

	interface AssetInfo {
		uuid: string;
		filename: string;
		mimetype: string;
		size: number;
		sha256: string;
		origin: string;
		username: string;
		timestamp: string;
		active: boolean;
		versions: AssetVersion[];
	}

	const NIL_UUID = '00000000-0000-0000-0000-000000000000';

	let {
		app,
		entity,
		value,
		readonly = false,
		disabled = false,
		remotevalue = undefined,
		onchange
	}: {
		app: any;
		entity: any;
		value: string;
		readonly?: boolean;
		disabled?: boolean;
		/** Last saved value; defaults to entity.dataObject.remotevalue, which is not reactive on its own. */
		remotevalue?: string;
		onchange: (v: string) => void;
	} = $props();

	let assets: AssetInfo[] = $state([]);
	let loading = $state(false);
	let loadError = $state('');
	let actionError = $state('');
	let note = $state('');
	let uploading = $state(false);
	let uploadPercent = $state(0);
	let earlierOpen = $state(false);
	let fileInput = $state<HTMLInputElement | null>(null);
	let loadGeneration = 0;

	const schema = $derived(String(entity?.configschema ?? ''));
	const path = $derived(String(entity?.configpath ?? ''));
	const accept = $derived(String(entity?.asset?.accept ?? ''));
	const maxSize = $derived(Number(entity?.asset?.maxsize) || 0);
	const editable = $derived(!readonly && !disabled);

	const current = $derived(normalizeUuid(value));
	const hasFile = $derived(current !== NIL_UUID);
	const savedValue = $derived.by(() => {
		value;
		return remotevalue ?? entity?.dataObject?.remotevalue;
	});
	const pending = $derived(savedValue !== undefined && savedValue !== null && current !== normalizeUuid(savedValue));
	const currentAsset = $derived(hasFile ? (assets.find((a) => normalizeUuid(a.uuid) === current) ?? null) : null);
	const earlierAssets = $derived(assets.filter((a) => Array.isArray(a.versions) && a.versions.length > 0));

	const hint = $derived.by(() => {
		const parts = [`Accepted: ${accept.trim() ? acceptTokens(accept).join(', ') : 'any file'}`];
		if (maxSize > 0) parts.push(`max ${formatSize(maxSize, true)}`);
		return parts.join(' · ');
	});

	function normalizeUuid (v: unknown): string {
		const text = String(v ?? '').trim().toLowerCase();
		return text === '' ? NIL_UUID : text;
	}

	function formatSize (bytes: number, compact = false): string {
		if (!Number.isFinite(bytes) || bytes < 0) return '';
		if (bytes < 1024) return `${bytes} B`;
		const units = ['KB', 'MB', 'GB', 'TB'];
		let v = bytes / 1024;
		let u = 0;
		while (v >= 1024 && u < units.length - 1) {
			v /= 1024;
			u++;
		}
		const text = v.toFixed(1);
		return `${compact && text.endsWith('.0') ? text.slice(0, -2) : text} ${units[u]}`;
	}

	function shortHash (hash: string): string {
		return hash && hash.length > 12 ? `${hash.slice(0, 6)}…${hash.slice(-4)}` : hash || '';
	}

	function formatTimestamp (ts: string): string {
		if (!ts) return '';
		const date = new Date(ts);
		return Number.isNaN(date.getTime()) ? ts : date.toLocaleString();
	}

	function originText (origin: string): string {
		if (!origin || origin === 'upload') return 'Upload';
		if (origin === 'import') return 'Import';
		if (origin.startsWith('resource:')) return `Factory default: resource ${origin.slice('resource:'.length)}`;
		return origin;
	}

	function usedByText (asset: AssetInfo): string {
		const versions = [...(asset.versions ?? [])].sort((a, b) => a.version - b.version);
		if (versions.length === 0) return 'not used by any saved version';
		const list = versions.map((v) => `${v.version}${v.active ? ' (active)' : ''}`).join(', ');
		return `${versions.length === 1 ? 'version' : 'versions'} ${list}`;
	}

	function acceptTokens (text: string): string[] {
		return text.split(',').map((t) => t.trim()).filter((t) => t !== '');
	}

	function acceptsFile (file: File): boolean {
		const tokens = acceptTokens(accept);
		if (tokens.length === 0) return true;
		const name = file.name.toLowerCase();
		const mime = (file.type || '').toLowerCase();
		return tokens.some((token) => {
			const t = token.toLowerCase();
			if (t.startsWith('.')) return name.endsWith(t);
			if (t.endsWith('/*')) return mime.startsWith(t.slice(0, -1));
			return mime !== '' && mime === t;
		});
	}

	async function loadAssets (s: string, p: string) {
		const generation = ++loadGeneration;
		if (!s || !p || !app) {
			assets = [];
			return;
		}
		loading = true;
		loadError = '';
		try {
			const result = await app.retrieveMachineConfigurationAssets(s, p);
			if (generation !== loadGeneration) return;
			assets = Array.isArray(result?.assets) ? result.assets : [];
		} catch (err) {
			if (generation !== loadGeneration) return;
			loadError = app.extractErrorMessage(err);
		} finally {
			if (generation === loadGeneration) loading = false;
		}
	}

	$effect(() => {
		const s = schema;
		const p = path;
		untrack(() => loadAssets(s, p));
	});

	function onChooseFile () {
		actionError = '';
		note = '';
		fileInput?.click();
	}

	async function onFileSelected (e: Event) {
		const input = e.target as HTMLInputElement;
		const file = input.files?.[0];
		input.value = '';
		if (!file) return;

		if (!acceptsFile(file)) {
			actionError = `${file.name} is not an accepted file type (accepted: ${acceptTokens(accept).join(', ')}).`;
			return;
		}
		if (maxSize > 0 && file.size > maxSize) {
			actionError = `${file.name} is ${formatSize(file.size)}, but at most ${formatSize(maxSize, true)} are allowed.`;
			return;
		}
		if (file.size === 0) {
			actionError = `${file.name} is empty.`;
			return;
		}

		uploading = true;
		uploadPercent = 0;
		try {
			const result = await app.uploadMachineConfigurationAsset(file, schema, path, (loaded: number, total: number) => {
				uploadPercent = total > 0 ? Math.min(100, (loaded / total) * 100) : 0;
			});
			uploadPercent = 100;
			note = result?.deduplicated
				? `${file.name}: identical file already stored, the existing file is used.`
				: `${file.name} uploaded. It is saved with the form.`;
			onchange(normalizeUuid(result?.assetuuid));
			await loadAssets(schema, path);
		} catch (err) {
			actionError = app.extractErrorMessage(err);
		} finally {
			uploading = false;
		}
	}

	function onPickEarlier (asset: AssetInfo) {
		actionError = '';
		note = '';
		onchange(normalizeUuid(asset.uuid));
		earlierOpen = false;
	}

	function onRevert () {
		actionError = '';
		note = '';
		onchange(normalizeUuid(savedValue));
	}

	async function onDownload () {
		if (!hasFile) return;
		actionError = '';
		try {
			await app.downloadMachineConfigurationAsset(schema, current);
		} catch (err) {
			actionError = app.extractErrorMessage(err);
		}
	}
</script>

<div class={['flex flex-col gap-2', { 'opacity-60': disabled }]} aria-disabled={disabled}>
	<div class="rounded-md border px-3 py-2">
		{#if !hasFile}
			<p class="text-sm text-muted-foreground">No file assigned</p>
		{:else if currentAsset}
			<dl class="grid grid-cols-[140px_1fr] gap-x-2 gap-y-1 text-sm">
				<dt class="text-muted-foreground">File</dt>
				<dd class="break-all">{currentAsset.filename} <span class="text-muted-foreground">({formatSize(currentAsset.size)})</span></dd>
				<dt class="text-muted-foreground">SHA-256</dt>
				<dd class="font-mono text-xs leading-5" title={currentAsset.sha256}>{shortHash(currentAsset.sha256)}</dd>
				<dt class="text-muted-foreground">Uploaded</dt>
				<dd>{formatTimestamp(currentAsset.timestamp)}{currentAsset.username ? ` by ${currentAsset.username}` : ''}</dd>
				<dt class="text-muted-foreground">Origin</dt>
				<dd>{originText(currentAsset.origin)}</dd>
				<dt class="text-muted-foreground">Used by</dt>
				<dd>{usedByText(currentAsset)}</dd>
			</dl>
		{:else}
			<dl class="grid grid-cols-[140px_1fr] gap-x-2 gap-y-1 text-sm">
				<dt class="text-muted-foreground">File</dt>
				<dd>
					<span class="font-mono text-xs">{current}</span>
					<span class="text-muted-foreground">{loading ? '(loading…)' : '(details unavailable)'}</span>
				</dd>
			</dl>
		{/if}
		{#if pending}
			<div class="mt-2 flex items-center gap-2">
				<Badge variant="outline" class="border-amber-500 text-amber-700 dark:text-amber-400">Not saved yet</Badge>
				{#if editable}
					<Button variant="ghost" size="sm" class="h-7" onclick={onRevert}>
						<Undo2 />
						Revert
					</Button>
				{/if}
			</div>
		{/if}
	</div>

	{#if uploading}
		<div class="flex items-center gap-2">
			<div class="h-2 flex-1 overflow-hidden rounded-full bg-muted" role="progressbar" aria-label="Upload progress" aria-valuemin={0} aria-valuemax={100} aria-valuenow={Math.round(uploadPercent)}>
				<div class="h-full rounded-full bg-primary transition-all duration-150" style="width: {uploadPercent}%"></div>
			</div>
			<span class="w-10 text-right text-xs tabular-nums text-muted-foreground">{Math.round(uploadPercent)}%</span>
		</div>
	{/if}

	<div class="flex flex-wrap items-center gap-1.5">
		{#if editable}
			<Button variant="outline" size="sm" onclick={onChooseFile} disabled={uploading}>
				<Upload />
				Choose file…
			</Button>
			<input
				bind:this={fileInput}
				type="file"
				accept={accept || undefined}
				class="hidden"
				aria-label="Choose a file to upload"
				onchange={onFileSelected}
			/>
			<Button variant="outline" size="sm" onclick={() => (earlierOpen = true)} disabled={uploading || earlierAssets.length === 0}>
				<History />
				Earlier file…
			</Button>
		{/if}
		{#if hasFile && !disabled}
			<Button variant="outline" size="sm" onclick={onDownload}>
				<Download />
				Download
			</Button>
		{/if}
	</div>

	<p class="text-xs text-muted-foreground">{hint}</p>
	{#if actionError}
		<p class="text-xs text-red-600">{actionError}</p>
	{:else if note}
		<p class="text-xs text-muted-foreground">{note}</p>
	{/if}
	{#if loadError}
		<p class="text-xs text-red-600">{loadError}</p>
	{/if}
</div>

<Dialog.Root bind:open={earlierOpen}>
	<Dialog.Content class="sm:max-w-lg">
		<Dialog.Header>
			<Dialog.Title>Earlier files</Dialog.Title>
			<Dialog.Description>Files used by saved configuration versions. The choice is saved with the form.</Dialog.Description>
		</Dialog.Header>
		<div class="flex max-h-80 flex-col gap-1 overflow-auto">
			{#each earlierAssets as asset (asset.uuid)}
				{@const isCurrent = normalizeUuid(asset.uuid) === current}
				<button
					type="button"
					class="flex flex-col items-start gap-0.5 rounded-md border px-3 py-2 text-left text-sm transition-colors hover:bg-accent {isCurrent ? 'border-primary bg-accent/50' : ''}"
					onclick={() => onPickEarlier(asset)}
				>
					<span class="flex w-full items-center gap-2">
						<span class="break-all font-medium">{asset.filename}</span>
						<span class="text-xs text-muted-foreground">{formatSize(asset.size)}</span>
						<span class="ml-auto flex gap-1">
							{#if asset.active}
								<Badge variant="secondary">active</Badge>
							{/if}
							{#if isCurrent}
								<Badge variant="outline">selected</Badge>
							{/if}
						</span>
					</span>
					<span class="text-xs text-muted-foreground">Uploaded {formatTimestamp(asset.timestamp)} · {usedByText(asset)}</span>
				</button>
			{/each}
		</div>
		<Dialog.Footer>
			<Button variant="outline" onclick={() => (earlierOpen = false)}>Cancel</Button>
		</Dialog.Footer>
	</Dialog.Content>
</Dialog.Root>
