<script lang="ts">
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Separator } from '$lib/components/ui/separator/index.js';
	import WorkflowEditor from '../workflow/WorkflowEditor.svelte';
	import type { LibraryController } from './libraryController.svelte';
	import type { EntryEditor, SlotEditor } from './libraryEditor.svelte';

	let { ctl, editor, readonly }: { ctl: LibraryController; editor: EntryEditor; readonly: boolean } = $props();

	const VALIDATION_DEBOUNCE_MS = 600;

	let activeName = $state('');
	let validationTimer: ReturnType<typeof setTimeout> | undefined;

	let active: SlotEditor | undefined = $derived(editor.slots.find((slot) => slot.name === activeName) ?? editor.slots[0]);
	let catalog = $derived(active ? (editor.data.catalogs[active.info.statemachine] ?? []) : []);
	let editorReadonly = $derived(readonly || ctl.busy);

	$effect(() => () => clearTimeout(validationTimer));

	function iconURL(icon: string): string {
		return ctl.api.imageURL(icon);
	}

	function scheduleValidation() {
		const slot = active;
		clearTimeout(validationTimer);
		if (slot) validationTimer = setTimeout(() => ctl.validateSlot(slot), VALIDATION_DEBOUNCE_MS);
	}

	function validateNow() {
		clearTimeout(validationTimer);
		if (active) ctl.validateSlot(active);
	}

	function loadDefault(slot: SlotEditor, ask: boolean) {
		if (ask && !confirm('Replace this sequence with the factory default? Nothing is stored until you commit.')) return;
		clearTimeout(validationTimer);
		ctl.loadDefaultSequence(slot);
	}

	function revert(slot: SlotEditor) {
		if (slot.dirty && !confirm('Discard the changes of this sequence?')) return;
		clearTimeout(validationTimer);
		slot.revert();
	}
</script>

{#snippet toolbar()}
	{#if active}
		{@const slot = active}
		<span class="text-sm font-medium">{slot.name}</span>
		<span class="text-xs text-muted-foreground">
			{slot.info.statemachine}
			{#if slot.dirty}
				· <span class="text-amber-700 dark:text-amber-400">changed</span>
			{/if}
			{#if readonly}
				· read only
			{/if}
		</span>

		<Separator orientation="vertical" class="h-5" />

		<Button variant="outline" size="sm" disabled={ctl.busy} onclick={validateNow}>Validate</Button>
		{#if !readonly}
			{#if slot.info.hasdefault}
				<Button variant="ghost" size="sm" disabled={ctl.busy} onclick={() => loadDefault(slot, true)}>Reset to default</Button>
			{/if}
			<Button variant="ghost" size="sm" disabled={ctl.busy || !slot.dirty} onclick={() => revert(slot)}>Revert</Button>
		{/if}

		{#if slot.errorCount > 0}
			<span class="text-xs text-red-700 dark:text-red-400">{slot.errorCount} {slot.errorCount === 1 ? 'error' : 'errors'}</span>
		{/if}
	{/if}
{/snippet}

<div class="flex h-full min-h-0 flex-col gap-2 p-2">
	{#if editor.slots.length === 0}
		<div class="text-sm text-muted-foreground">This kind has no operation sequence slots.</div>
	{:else}
		<div class="flex flex-wrap gap-1" role="tablist" aria-label="Sequence slots">
			{#each editor.slots as slot (slot.name)}
				<button
					type="button"
					role="tab"
					aria-selected={slot === active}
					class={[
						'flex flex-col items-start rounded-md border px-3 py-1.5 text-left transition-colors hover:bg-muted/50',
						slot === active && 'border-primary bg-accent text-accent-foreground',
					]}
					onclick={() => { activeName = slot.name; }}
				>
					<span class="flex items-center gap-1.5 text-sm font-medium">
						{#if slot.dirty}
							<span class="size-2 rounded-full bg-amber-500" title="Changed"></span>
						{/if}
						{slot.name}
						{#if slot.info.required}
							<Badge variant="outline" class="text-[10px]">required</Badge>
						{/if}
						{#if slot.errorCount > 0}
							<Badge variant="destructive" class="text-[10px]">{slot.errorCount}</Badge>
						{/if}
					</span>
					<span class="text-xs text-muted-foreground">{slot.info.statemachine}</span>
				</button>
			{/each}
		</div>

		{#if active}
			{#if active.sequenceError}
				<div class="rounded border border-red-500/40 px-3 py-1.5 text-xs text-red-700 dark:text-red-300">
					The stored sequence could not be read: {active.sequenceError}
				</div>
			{/if}

			{#if active.hasSequence}
				<div class="flex-1 min-h-[400px]">
					{#key active}
						<WorkflowEditor
							bind:state={active.workflow}
							{catalog}
							readonly={editorReadonly}
							issues={active.issues}
							references={active.references}
							{iconURL}
							{toolbar}
							onchange={scheduleValidation}
						/>
					{/key}
				</div>
			{:else}
				{@const slot = active}
				<div class="flex flex-1 flex-col items-center justify-center gap-3 rounded-md border border-dashed p-8 text-center">
					<div class="text-sm text-muted-foreground">
						This entry has no sequence for <span class="font-medium">{slot.name}</span>{slot.info.required ? ' (required)' : ''}.
					</div>
					{#if !readonly && slot.info.hasdefault}
						<Button size="sm" disabled={ctl.busy} onclick={() => loadDefault(slot, false)}>Start from default</Button>
					{/if}
					{#if slot.dirty}
						<Button variant="ghost" size="sm" onclick={() => revert(slot)}>Revert</Button>
					{/if}
				</div>
			{/if}
		{/if}
	{/if}
</div>
