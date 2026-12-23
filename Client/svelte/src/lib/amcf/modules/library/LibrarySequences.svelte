<script lang="ts">
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import PanelLeftClose from '@lucide/svelte/icons/panel-left-close';
	import PanelLeftOpen from '@lucide/svelte/icons/panel-left-open';
	import Undo2 from '@lucide/svelte/icons/undo-2';
	import WorkflowEditor from '../workflow/WorkflowEditor.svelte';
	import { undo } from '../workflow/workflowStore';
	import type { BindingReference } from '../workflow/workflowTypes';
	import type { LibraryController } from './libraryController.svelte';
	import type { EntryEditor, SlotEditor } from './libraryEditor.svelte';
	import type { LibraryParameter } from './libraryTypes';

	let { ctl, editor, readonly }: { ctl: LibraryController; editor: EntryEditor; readonly: boolean } = $props();

	const VALIDATION_DEBOUNCE_MS = 600;
	const PALETTE_STORAGE_PREFIX = 'amcf.library.palettehidden.';

	let activeName = $state('');
	let paletteHidden = $state(readPaletteHidden());
	let validationTimer: ReturnType<typeof setTimeout> | undefined;

	let active: SlotEditor | undefined = $derived(editor.slots.find((slot) => slot.name === activeName) ?? editor.slots[0]);
	let catalog = $derived(active ? (editor.data.catalogs[active.info.statemachine] ?? []) : []);
	let editorReadonly = $derived(readonly || ctl.busy);
	let warningCount = $derived(active ? active.issues.length - active.errorCount : 0);

	// The step editor offers the references with their current value, followed by the custom parameters of the entry.
	let references: BindingReference[] = $derived.by(() => {
		const slot = active;
		if (!slot) return [];
		const bound = slot.references.map((reference) => {
			const value = referenceValueOf(slot, reference.name);
			return value === undefined ? reference : { name: reference.name, description: `${reference.description} (${value})` };
		});
		const boundNames = new Set(bound.map((reference) => reference.name));
		const custom = Object.entries(editor.customValues)
			.filter(([name]) => !boundNames.has(name))
			.map(([name, value]) => ({ name, description: `Custom parameter (${value})` }));
		return [...bound, ...custom];
	});

	$effect(() => () => clearTimeout(validationTimer));

	// Custom parameter names decide which references are valid, so slots with issues or edits are validated again.
	$effect(() => {
		void editor.customNamesKey;
		const timer = setTimeout(() => {
			for (const slot of editor.slots) {
				if (slot.hasSequence && (slot.dirty || slot.issues.length > 0)) ctl.validateSlot(slot);
			}
		}, VALIDATION_DEBOUNCE_MS);
		return () => clearTimeout(timer);
	});

	function paletteStorageKey(): string {
		return PALETTE_STORAGE_PREFIX + (ctl.userLogin || 'default');
	}

	function readPaletteHidden(): boolean {
		try {
			return localStorage.getItem(paletteStorageKey()) === '1';
		} catch {
			return false;
		}
	}

	function togglePalette() {
		paletteHidden = !paletteHidden;
		try {
			localStorage.setItem(paletteStorageKey(), paletteHidden ? '1' : '0');
		} catch {
			// Storage can be unavailable (private mode); the state then lasts for this page only.
		}
	}

	// References are parameters of the slot's binding group in the slot's state machine.
	function parameterOf(slot: SlotEditor, name: string): LibraryParameter | undefined {
		const group = slot.workflow.sequence.bindinggroup;
		return editor.data.parameters.find(
			(parameter) => parameter.statemachine === slot.info.statemachine && parameter.group === group && parameter.parameter === name,
		);
	}

	function referenceValueOf(slot: SlotEditor, name: string): string | undefined {
		const parameter = parameterOf(slot, name);
		if (!parameter) return undefined;
		const value = editor.values[parameter.path] ?? parameter.value;
		if (parameter.type === 'enum') {
			const option = (parameter.options ?? []).find((item) => item.value === value);
			if (option) return option.caption || option.value;
		}
		return value;
	}

	function referenceValue(name: string): string | undefined {
		return active ? referenceValueOf(active, name) : undefined;
	}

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

	async function loadDefault(slot: SlotEditor, ask: boolean) {
		if (ask) {
			const confirmed = await ctl.confirm({
				title: 'Reset to default?',
				message: `Replace the ${slot.name} sequence with the factory default? Nothing is stored until you save a version.`,
				confirmLabel: 'Reset',
			});
			if (!confirmed) return;
		}
		clearTimeout(validationTimer);
		ctl.loadDefaultSequence(slot);
	}

	async function revert(slot: SlotEditor) {
		if (slot.dirty) {
			const confirmed = await ctl.confirm({
				title: 'Revert sequence?',
				message: `Discard the changes of the ${slot.name} sequence?`,
				confirmLabel: 'Revert',
				destructive: true,
			});
			if (!confirmed) return;
		}
		clearTimeout(validationTimer);
		slot.revert();
	}

	function undoStep(slot: SlotEditor) {
		undo(slot.workflow);
		scheduleValidation();
	}
</script>

<div class="flex h-full min-h-0 flex-col">
	{#if editor.slots.length === 0}
		<div class="p-4 text-sm text-muted-foreground">This kind has no operation sequence slots.</div>
	{:else}
		<div class="flex flex-wrap items-center gap-2 border-b px-3 py-2">
			<div class="inline-flex overflow-hidden rounded-md border" role="tablist" aria-label="Sequence slots">
				{#each editor.slots as slot (slot.name)}
					{@const selected = slot === active}
					<button
						type="button"
						role="tab"
						aria-selected={selected}
						class={[
							'flex h-8 items-center gap-1.5 border-r px-3 text-sm last:border-r-0 transition-colors',
							selected ? 'bg-foreground font-semibold text-background' : 'bg-background text-foreground hover:bg-muted',
						]}
						title={slot.info.statemachine}
						onclick={() => { activeName = slot.name; }}
					>
						{slot.name}
						{#if slot.dirty}
							<span class="size-2 rounded-full bg-amber-500" title="Unsaved changes"></span>
						{/if}
						{#if slot.info.required && !slot.hasSequence}
							<span class="rounded-full border border-red-300 bg-red-50 px-1.5 text-[10px] font-semibold leading-4 text-red-700 dark:border-red-800 dark:bg-red-950 dark:text-red-300">Missing</span>
						{/if}
					</button>
				{/each}
			</div>

			{#if active?.hasSequence}
				{#if active.errorCount > 0}
					<Badge variant="outline" class="border-red-300 bg-red-50 text-[11px] text-red-700 dark:border-red-800 dark:bg-red-950 dark:text-red-300">
						{active.errorCount} {active.errorCount === 1 ? 'error' : 'errors'}
					</Badge>
				{:else if warningCount > 0}
					<Badge variant="outline" class="border-amber-300 bg-amber-50 text-[11px] text-amber-800 dark:border-amber-800 dark:bg-amber-950 dark:text-amber-300">
						{warningCount} {warningCount === 1 ? 'warning' : 'warnings'}
					</Badge>
				{:else}
					<Badge variant="outline" class="border-success/40 bg-success/10 text-[11px] text-success">Valid</Badge>
				{/if}
			{/if}
			{#if readonly}
				<span class="text-xs text-muted-foreground">read only</span>
			{/if}

			<span class="flex-1"></span>

			{#if active}
				{@const slot = active}
				<Button variant="outline" size="sm" class="h-7 text-xs" disabled={ctl.busy || !slot.hasSequence} onclick={validateNow}>Validate</Button>
				{#if !readonly}
					{#if slot.info.hasdefault}
						<Button variant="outline" size="sm" class="h-7 text-xs" disabled={ctl.busy} onclick={() => loadDefault(slot, true)}>Reset to default</Button>
					{/if}
					<Button variant="ghost" size="sm" class="h-7 text-xs" disabled={ctl.busy || !slot.dirty} onclick={() => revert(slot)}>Revert</Button>
					<Button
						variant="ghost"
						size="sm"
						class="h-7 gap-1 text-xs"
						disabled={ctl.busy || slot.workflow.undoStack.length === 0}
						onclick={() => undoStep(slot)}
					>
						<Undo2 class="size-3.5" /> Undo
					</Button>
				{/if}
				{#if slot.hasSequence}
					<Button variant="ghost" size="sm" class="h-7 gap-1 text-xs" aria-pressed={!paletteHidden} onclick={togglePalette}>
						{#if paletteHidden}
							<PanelLeftOpen class="size-3.5" />
						{:else}
							<PanelLeftClose class="size-3.5" />
						{/if}
						Operations
					</Button>
				{/if}
			{/if}
		</div>

		{#if active}
			{#if active.sequenceError}
				<div class="border-b border-red-500/30 bg-red-50 px-3 py-1.5 text-xs text-red-700 dark:bg-red-950/40 dark:text-red-300">
					The stored sequence could not be read: {active.sequenceError}
				</div>
			{/if}

			{#if active.hasSequence}
				<div class="relative min-h-0 flex-1">
					<div class="absolute inset-0 p-2">
						{#key active}
							<WorkflowEditor
								bind:state={active.workflow}
								{catalog}
								readonly={editorReadonly}
								issues={active.issues}
								{references}
								{iconURL}
								{referenceValue}
								showToolbar={false}
								showPalette={!paletteHidden}
								paletteFilterable
								onchange={scheduleValidation}
							/>
						{/key}
					</div>
				</div>
			{:else}
				{@const slot = active}
				<div class="m-3 flex flex-1 flex-col items-center justify-center gap-3 rounded-md border border-dashed p-8 text-center">
					<div class="text-sm text-muted-foreground">
						This entry has no sequence for <span class="font-medium">{slot.name}</span>{slot.info.required ? ' (required)' : ''}.
					</div>
					{#if !readonly && slot.info.hasdefault}
						<Button size="sm" disabled={ctl.busy} onclick={() => loadDefault(slot, false)}>Start from default</Button>
					{/if}
				</div>
			{/if}
		{/if}
	{/if}
</div>
