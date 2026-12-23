<script lang="ts">
	import { untrack } from 'svelte';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import ClipboardPaste from '@lucide/svelte/icons/clipboard-paste';
	import Copy from '@lucide/svelte/icons/copy';
	import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
	import Plus from '@lucide/svelte/icons/plus';
	import X from '@lucide/svelte/icons/x';
	import ArrowUp from '@lucide/svelte/icons/arrow-up';
	import ArrowDown from '@lucide/svelte/icons/arrow-down';

	import {
		type UUIDListDeclaration,
		resolveDeclaration, normalizeUUID, parseUUIDListJSON, uuidListToJSON, extractUUIDs, mergeUUIDs, validateUUIDList, NIL_UUID
	} from './uuidlist';

	let {
		entity,
		value,
		readonly = false,
		disabled = false,
		remotevalue = undefined,
		onchange
	}: {
		entity: any;
		value: string;
		readonly?: boolean;
		disabled?: boolean;
		/** Last saved value; defaults to entity.dataObject.remotevalue, which is not reactive on its own. */
		remotevalue?: string;
		onchange: (v: string) => void;
	} = $props();

	const decl: UUIDListDeclaration = $derived(resolveDeclaration(entity?.uuidlist));
	const editable = $derived(!readonly && !disabled);

	let items: string[] = $state([]);
	let seedError = $state('');
	// Last value seeded from or emitted to the parent; the list is only re-seeded when value moves away from it.
	let lastValue: string | null = null;

	let addText = $state('');
	let addError = $state('');
	let importNote = $state('');
	let importError = $state('');
	let pasteOpen = $state(false);
	let pasteText = $state('');
	let pasteError = $state('');

	function seed (v: string) {
		lastValue = v;
		try {
			items = parseUUIDListJSON(v);
			seedError = '';
		} catch (err) {
			items = [];
			seedError = err instanceof Error ? err.message : String(err);
		}
	}

	$effect.pre(() => {
		const v = String(value ?? '');
		if (v === lastValue) return;
		untrack(() => seed(v));
	});

	const validation = $derived.by(() => {
		if (seedError) return { valid: false, message: seedError, itemErrors: new Map<number, string>() };
		return validateUUIDList(items, decl);
	});

	const savedValue = $derived.by(() => {
		value;
		return remotevalue ?? entity?.dataObject?.remotevalue;
	});
	const isModified = $derived(savedValue !== undefined && savedValue !== null && String(value ?? '') !== String(savedValue));
	const canAdd = $derived(editable && items.length < decl.maxitems);
	const limitText = $derived(
		decl.maxitems >= 65536 ? (decl.minitems > 0 ? `at least ${decl.minitems}` : '') : `${decl.minitems}–${decl.maxitems}`
	);

	function emit (next: string[]) {
		items = next;
		seedError = '';
		const json = uuidListToJSON(next);
		if (json === lastValue) return;
		lastValue = json;
		onchange(json);
	}

	function addOne () {
		addError = '';
		importNote = '';
		const uuid = normalizeUUID(addText);
		if (uuid === null) {
			addError = 'Enter a UUID in the form xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx.';
			return;
		}
		if (uuid === NIL_UUID) {
			addError = 'The nil UUID cannot be added.';
			return;
		}
		if (items.includes(uuid)) {
			addError = 'This UUID is already in the list.';
			return;
		}
		if (!canAdd) {
			addError = `The list holds at most ${decl.maxitems} items.`;
			return;
		}
		emit(mergeUUIDs(items, [uuid], decl).items);
		addText = '';
	}

	function onAddKeydown (e: KeyboardEvent) {
		if (e.key === 'Enter') addOne();
	}

	function removeAt (i: number) {
		emit(items.filter((_, k) => k !== i));
	}

	function move (i: number, delta: number) {
		const j = i + delta;
		if (j < 0 || j >= items.length) return;
		const next = [...items];
		[next[i], next[j]] = [next[j], next[i]];
		emit(next);
	}

	function applyText (text: string): string {
		const found = extractUUIDs(text);
		if (found.length === 0) return 'no UUIDs found in the pasted text';
		const result = mergeUUIDs(items, found, decl);
		importError = '';
		importNote = `Added ${result.added} UUID${result.added === 1 ? '' : 's'}${result.skipped > 0 ? `, skipped ${result.skipped} (already listed, nil or over the limit)` : ''}.`;
		emit(result.items);
		return '';
	}

	async function onPaste () {
		importNote = '';
		importError = '';
		if (navigator.clipboard?.readText) {
			try {
				const text = await navigator.clipboard.readText();
				if (text.trim() !== '') {
					const error = applyText(text);
					if (error) importError = `Paste: ${error}`;
					return;
				}
			} catch {
				// Clipboard access denied or unavailable (e.g. plain http): fall back to manual pasting.
			}
		}
		pasteText = '';
		pasteError = '';
		pasteOpen = true;
	}

	function onPasteDialogApply () {
		const error = applyText(pasteText);
		if (error) {
			pasteError = error;
			return;
		}
		pasteOpen = false;
	}

	async function onCopy () {
		importError = '';
		try {
			await navigator.clipboard.writeText(items.join('\n'));
			importNote = `Copied ${items.length} UUID${items.length === 1 ? '' : 's'}.`;
		} catch {
			importError = 'Copy: the clipboard is not available in this browser context.';
		}
	}

	function onReset () {
		const remote = String(savedValue ?? '');
		seed(remote);
		addError = '';
		importNote = '';
		importError = '';
		onchange(remote);
	}
</script>

<div class={['flex flex-col gap-2', { 'opacity-60': disabled }]} aria-disabled={disabled}>
	<div class="flex flex-wrap items-center gap-1.5">
		{#if editable}
			<Button variant="outline" size="sm" onclick={onPaste} disabled={!canAdd}>
				<ClipboardPaste />
				Paste
			</Button>
		{/if}
		<Button variant="outline" size="sm" onclick={onCopy} disabled={items.length === 0 || disabled}>
			<Copy />
			Copy
		</Button>
		{#if editable}
			<Button variant="outline" size="sm" onclick={onReset} disabled={!isModified}>
				<RotateCcw />
				Reset
			</Button>
		{/if}
		<span class="ml-auto text-xs text-muted-foreground">
			{items.length} item{items.length === 1 ? '' : 's'}{limitText ? ` (${limitText})` : ''}{decl.ordered ? '' : ', sorted'}
		</span>
	</div>
	{#if importError}
		<p class="text-xs text-red-600">{importError}</p>
	{:else if importNote}
		<p class="text-xs text-muted-foreground">{importNote}</p>
	{/if}

	<div class="max-h-72 overflow-auto rounded-md border">
		<ul class="divide-y text-sm">
			{#each items as item, i (`${i}:${item}`)}
				{@const itemError = validation.itemErrors.get(i)}
				<li class={['flex items-center gap-2 px-2 py-1', { 'bg-red-50 dark:bg-red-950/40': itemError }]} title={itemError}>
					{#if decl.ordered}
						<span class="w-6 text-right text-xs tabular-nums text-muted-foreground">{i + 1}</span>
					{/if}
					<span class="flex-1 truncate font-mono text-xs">{item}</span>
					{#if editable}
						{#if decl.ordered}
							<Button variant="ghost" size="icon-sm" aria-label="Move item {i + 1} up" disabled={i === 0} onclick={() => move(i, -1)}>
								<ArrowUp />
							</Button>
							<Button variant="ghost" size="icon-sm" aria-label="Move item {i + 1} down" disabled={i === items.length - 1} onclick={() => move(i, 1)}>
								<ArrowDown />
							</Button>
						{/if}
						<Button variant="ghost" size="icon-sm" aria-label="Remove item {i + 1}" onclick={() => removeAt(i)}>
							<X />
						</Button>
					{/if}
				</li>
			{:else}
				<li class="px-2 py-3 text-center text-xs text-muted-foreground">No UUIDs</li>
			{/each}
		</ul>
	</div>

	{#if editable}
		<div class="flex items-center gap-1.5">
			<Input
				class="h-8 flex-1 font-mono text-xs"
				placeholder="xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"
				aria-label="UUID to add"
				value={addText}
				disabled={!canAdd}
				oninput={(e: Event) => { addText = (e.target as HTMLInputElement).value; addError = ''; }}
				onkeydown={onAddKeydown}
			/>
			<Button variant="outline" size="sm" onclick={addOne} disabled={!canAdd || addText.trim() === ''}>
				<Plus />
				Add
			</Button>
		</div>
		{#if addError}
			<p class="text-xs text-red-600">{addError}</p>
		{/if}
	{/if}

	{#if !validation.valid}
		<p class="text-xs text-red-600">{validation.message}</p>
	{/if}
</div>

<Dialog.Root bind:open={pasteOpen}>
	<Dialog.Content class="sm:max-w-lg">
		<Dialog.Header>
			<Dialog.Title>Paste UUIDs</Dialog.Title>
			<Dialog.Description>
				Paste text that contains UUIDs, for example one per line, CSV rows or a JSON array. New UUIDs are added to the list; ones already listed are skipped.
			</Dialog.Description>
		</Dialog.Header>
		<textarea
			class="flex min-h-[160px] w-full rounded-md border border-input bg-background px-3 py-2 font-mono text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
			aria-label="Text with UUIDs to paste"
			bind:value={pasteText}
		></textarea>
		{#if pasteError}
			<p class="text-xs text-red-600">{pasteError}</p>
		{/if}
		<Dialog.Footer>
			<Button variant="outline" onclick={() => (pasteOpen = false)}>Cancel</Button>
			<Button onclick={onPasteDialogApply} disabled={pasteText.trim() === ''}>Add UUIDs</Button>
		</Dialog.Footer>
	</Dialog.Content>
</Dialog.Root>
