<script lang="ts">
	import * as Table from '$lib/components/ui/table/index.js';
	import * as Select from '$lib/components/ui/select/index.js';
	import { Badge } from '$lib/components/ui/badge/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import { Switch } from '$lib/components/ui/switch/index.js';
	import ChevronDown from '@lucide/svelte/icons/chevron-down';
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import RotateCcw from '@lucide/svelte/icons/rotate-ccw';
	import Plus from '@lucide/svelte/icons/plus';
	import X from '@lucide/svelte/icons/x';
	import type { EditableRow, EntryEditor } from './libraryEditor.svelte';
	import type { LibraryEnumOption, LibraryParameter } from './libraryTypes';
	import { isValidJSON } from './libraryApi';

	let { editor, readonly }: { editor: EntryEditor; readonly: boolean } = $props();

	interface Section {
		name: string;
		parameters: LibraryParameter[];
	}

	let sections: Section[] = $derived.by(() => {
		const result: Section[] = [];
		for (const parameter of editor.data.parameters) {
			const name = parameter.path.includes('/') ? parameter.path.split('/')[0] : 'General';
			let section = result.find((item) => item.name === name);
			if (!section) {
				section = { name, parameters: [] };
				result.push(section);
			}
			section.parameters.push(parameter);
		}
		return result;
	});

	let collapsed: Record<string, boolean> = $state({});

	function parameterLabel(parameter: LibraryParameter): string {
		const segments = parameter.path.split('/');
		return segments.length > 1 ? segments.slice(1).join(' / ') : parameter.path;
	}

	function valueOf(parameter: LibraryParameter): string {
		return editor.values[parameter.path] ?? parameter.value;
	}

	function isTrue(value: string): boolean {
		const lower = value.trim().toLowerCase();
		return lower === '1' || lower === 'true' || lower === 'yes' || lower === 'on';
	}

	// Keeps the notation of the stored value ('1'/'0' or 'true'/'false').
	function boolText(parameter: LibraryParameter, checked: boolean): string {
		const sample = (parameter.value || parameter.default).trim();
		if (sample === '0' || sample === '1') return checked ? '1' : '0';
		return checked ? 'true' : 'false';
	}

	function enumOptions(parameter: LibraryParameter): LibraryEnumOption[] {
		const value = valueOf(parameter);
		const options = (parameter.options ?? []).filter((option) => option.status !== 'retired' || option.value === value);
		if (value !== '' && !options.some((option) => option.value === value)) {
			options.push({ value, caption: value, status: 'retired' });
		}
		return options;
	}

	function enumCaption(parameter: LibraryParameter, value: string): string {
		const option = (parameter.options ?? []).find((item) => item.value === value);
		return option ? option.caption || option.value : value;
	}

	function defaultText(parameter: LibraryParameter): string {
		if (parameter.type === 'enum') return enumCaption(parameter, parameter.default);
		return parameter.default;
	}
</script>

{#snippet valueEditor(parameter: LibraryParameter)}
	{@const value = valueOf(parameter)}
	{#if parameter.type === 'bool'}
		<Switch
			checked={isTrue(value)}
			disabled={readonly}
			onCheckedChange={(checked: boolean) => editor.setValue(parameter.path, boolText(parameter, checked))}
		/>
	{:else if parameter.type === 'enum'}
		{@const current = (parameter.options ?? []).find((option) => option.value === value)}
		<Select.Root type="single" {value} disabled={readonly} onValueChange={(next: string) => editor.setValue(parameter.path, next)}>
			<Select.Trigger class="h-8 w-full max-w-72 text-sm">
				<span class="flex items-center gap-2 truncate">
					{value === '' ? 'Select…' : enumCaption(parameter, value)}
					{#if current && current.status !== 'active'}
						<Badge variant="outline" class="text-[10px] text-amber-700 dark:text-amber-400">{current.status}</Badge>
					{/if}
				</span>
			</Select.Trigger>
			<Select.Content>
				{#each enumOptions(parameter) as option (option.value)}
					<Select.Item value={option.value}>
						{option.caption || option.value}
						{#if option.status !== 'active'}
							<Badge variant="outline" class="ml-2 text-[10px] text-amber-700 dark:text-amber-400">{option.status}</Badge>
						{/if}
					</Select.Item>
				{/each}
			</Select.Content>
		</Select.Root>
	{:else if parameter.type === 'integer' || parameter.type === 'double'}
		{@const invalid = editor.invalidNumbers.includes(parameter.path)}
		<Input
			class="h-8 w-full max-w-48 text-sm tabular-nums"
			inputmode={parameter.type === 'integer' ? 'numeric' : 'decimal'}
			{value}
			disabled={readonly}
			aria-invalid={invalid}
			oninput={(e: Event) => editor.setValue(parameter.path, (e.currentTarget as HTMLInputElement).value)}
		/>
		{#if invalid}
			<div class="mt-0.5 text-xs text-red-700 dark:text-red-400">
				{parameter.type === 'integer' ? 'Enter a whole number' : 'Enter a number'}
			</div>
		{/if}
	{:else if parameter.type === 'string' || parameter.type === 'uuid'}
		<Input
			class={['h-8 w-full text-sm', parameter.type === 'uuid' && 'font-mono text-xs']}
			{value}
			disabled={readonly}
			oninput={(e: Event) => editor.setValue(parameter.path, (e.currentTarget as HTMLInputElement).value)}
		/>
	{:else if parameter.type === 'scalarfunction' || parameter.type === 'uuidlist'}
		<textarea
			class="min-h-16 w-full rounded-md border border-input bg-transparent px-2 py-1 font-mono text-xs shadow-xs disabled:opacity-50"
			{value}
			disabled={readonly}
			spellcheck="false"
			oninput={(e) => editor.setValue(parameter.path, e.currentTarget.value)}
		></textarea>
		{#if !isValidJSON(value)}
			<div class="mt-0.5 text-xs text-amber-700 dark:text-amber-400">This is not valid JSON</div>
		{/if}
	{:else}
		<span class="font-mono text-xs break-all text-muted-foreground">{value}</span>
	{/if}
{/snippet}

{#snippet keyValueTable(
	title: string,
	keyLabel: string,
	hint: string,
	list: 'custom' | 'requirements',
	rows: EditableRow[],
	errors: Record<number, string>,
	dirty: boolean,
)}
	<div class="rounded-md border">
		<div class="flex items-center gap-2 bg-muted px-3 py-1.5">
			<span class="text-xs font-semibold uppercase tracking-wider text-muted-foreground">{title}</span>
			{#if dirty}
				<span class="size-2 rounded-full bg-amber-500" title="Changed"></span>
			{/if}
			<span class="flex-1"></span>
			{#if !readonly}
				<Button
					variant="ghost"
					size="sm"
					class="h-7 gap-1 text-xs"
					onclick={() => (list === 'custom' ? editor.addCustom() : editor.addRequirement())}
				>
					<Plus class="size-3.5" /> Add
				</Button>
			{/if}
		</div>
		{#if rows.length === 0}
			<div class="px-3 py-2 text-xs italic text-muted-foreground">None</div>
		{:else}
			<Table.Root>
				<Table.Header>
					<Table.Row>
						<Table.Head class="text-xs w-[40%]">{keyLabel}</Table.Head>
						<Table.Head class="text-xs">Value</Table.Head>
						<Table.Head class="w-10"></Table.Head>
					</Table.Row>
				</Table.Header>
				<Table.Body>
					{#each rows as row (row.id)}
						<Table.Row>
							<Table.Cell class="py-1 align-top">
								<Input
									class="h-8 font-mono text-xs"
									value={row.key}
									disabled={readonly}
									aria-invalid={errors[row.id] !== undefined}
									title={hint}
									oninput={(e: Event) => editor.setRowField(list, row.id, 'key', (e.currentTarget as HTMLInputElement).value)}
								/>
								{#if errors[row.id]}
									<div class="mt-0.5 text-xs text-red-700 dark:text-red-400">{errors[row.id]}</div>
								{/if}
							</Table.Cell>
							<Table.Cell class="py-1 align-top">
								<Input
									class="h-8 text-sm"
									value={row.value}
									disabled={readonly}
									oninput={(e: Event) => editor.setRowField(list, row.id, 'value', (e.currentTarget as HTMLInputElement).value)}
								/>
							</Table.Cell>
							<Table.Cell class="py-1 align-top">
								{#if !readonly}
									<Button
										variant="ghost"
										size="icon"
										class="size-8"
										aria-label="Remove"
										onclick={() => (list === 'custom' ? editor.removeCustom(row.id) : editor.removeRequirement(row.id))}
									>
										<X class="size-4" />
									</Button>
								{/if}
							</Table.Cell>
						</Table.Row>
					{/each}
				</Table.Body>
			</Table.Root>
		{/if}
		{#if !readonly}
			<div class="px-3 pb-2 pt-1 text-xs text-muted-foreground">{hint}</div>
		{/if}
	</div>
{/snippet}

<div class="flex flex-col gap-3 p-2">
	{#if sections.length === 0}
		<div class="text-sm text-muted-foreground">This kind has no mapped parameters.</div>
	{/if}

	{#each sections as section (section.name)}
		{@const changedCount = section.parameters.filter((parameter) => editor.isChanged(parameter)).length}
		<div class="rounded-md border">
			<button
				type="button"
				class="flex w-full items-center gap-2 bg-muted px-3 py-1.5 text-left"
				aria-expanded={!collapsed[section.name]}
				onclick={() => { collapsed[section.name] = !collapsed[section.name]; }}
			>
				{#if collapsed[section.name]}
					<ChevronRight class="size-4 text-muted-foreground" />
				{:else}
					<ChevronDown class="size-4 text-muted-foreground" />
				{/if}
				<span class="flex-1 text-xs font-semibold uppercase tracking-wider text-muted-foreground">{section.name}</span>
				{#if changedCount > 0}
					<span class="text-xs text-amber-700 dark:text-amber-400">{changedCount} changed</span>
				{/if}
				<span class="text-xs text-muted-foreground tabular-nums">{section.parameters.length}</span>
			</button>

			{#if !collapsed[section.name]}
				<Table.Root>
					<Table.Header>
						<Table.Row>
							<Table.Head class="text-xs w-[34%]">Parameter</Table.Head>
							<Table.Head class="text-xs">Value</Table.Head>
							<Table.Head class="text-xs w-[18%]">Default</Table.Head>
							<Table.Head class="w-10"></Table.Head>
						</Table.Row>
					</Table.Header>
					<Table.Body>
						{#each section.parameters as parameter (parameter.path)}
							{@const changed = editor.isChanged(parameter)}
							<Table.Row>
								<Table.Cell class="py-1.5 align-top whitespace-normal">
									<div class="flex items-center gap-1.5">
										{#if changed}
											<button
												type="button"
												class="size-2 shrink-0 rounded-full bg-amber-500"
												title={`Changed (stored value: ${parameter.value}). Click to undo.`}
												aria-label="Undo change"
												disabled={readonly}
												onclick={() => editor.setValue(parameter.path, parameter.value)}
											></button>
										{/if}
										<span class="text-sm font-medium break-all" title={parameter.path}>{parameterLabel(parameter)}</span>
										{#if !parameter.present && !changed}
											<span class="text-[10px] text-muted-foreground" title="Not stored in this version; the default applies">(default)</span>
										{/if}
									</div>
									{#if parameter.description}
										<div class="text-xs text-muted-foreground">{parameter.description}</div>
									{/if}
								</Table.Cell>
								<Table.Cell class="py-1.5 align-top whitespace-normal">
									{@render valueEditor(parameter)}
								</Table.Cell>
								<Table.Cell class="py-1.5 align-top text-xs text-muted-foreground break-all whitespace-normal">
									{defaultText(parameter)}
								</Table.Cell>
								<Table.Cell class="py-1.5 align-top">
									{#if !readonly && valueOf(parameter) !== parameter.default}
										<Button
											variant="ghost"
											size="icon"
											class="size-7"
											title="Reset to default"
											aria-label="Reset to default"
											onclick={() => editor.setValue(parameter.path, parameter.default)}
										>
											<RotateCcw class="size-3.5" />
										</Button>
									{/if}
								</Table.Cell>
							</Table.Row>
						{/each}
					</Table.Body>
				</Table.Root>
			{/if}
		</div>
	{/each}

	{@render keyValueTable(
		'Custom parameters',
		'Name',
		'Names start with a letter or underscore and contain letters, digits and underscores (at most 128 characters).',
		'custom',
		editor.custom,
		editor.customErrors,
		editor.customDirty,
	)}

	{@render keyValueTable(
		'Requirements',
		'Key',
		'Keys contain letters, digits, dots, dashes and underscores.',
		'requirements',
		editor.requirements,
		editor.requirementErrors,
		editor.requirementsDirty,
	)}
</div>
