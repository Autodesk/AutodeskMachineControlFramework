<script lang="ts">
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import * as Select from '$lib/components/ui/select/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { Input } from '$lib/components/ui/input/index.js';
	import { Label } from '$lib/components/ui/label/index.js';
	import { Switch } from '$lib/components/ui/switch/index.js';
	import type { LibraryFormRequest, LibraryFormValues, LibraryGroup } from './libraryTypes';

	let { groups = [] }: { groups?: LibraryGroup[] } = $props();

	const NO_GROUP = '-';

	const defaults: LibraryFormValues = { name: '', description: '', groupuuid: '', archived: false, sortorder: 0 };

	let open = $state(false);
	let request: LibraryFormRequest | null = $state.raw(null);
	let values: LibraryFormValues = $state({ ...defaults });
	let submitting = $state(false);

	let sortedGroups = $derived([...groups].sort((a, b) => a.sortorder - b.sortorder || a.name.localeCompare(b.name)));
	let groupLabel = $derived(groups.find((group) => group.uuid === values.groupuuid)?.name ?? 'Ungrouped');

	export function show(formRequest: LibraryFormRequest) {
		request = formRequest;
		values = { ...defaults, ...formRequest.initial };
		submitting = false;
		open = true;
	}

	async function submit(event: SubmitEvent) {
		event.preventDefault();
		if (!request || submitting || values.name.trim() === '') return;
		submitting = true;
		try {
			if (await request.submit($state.snapshot(values))) open = false;
		} finally {
			submitting = false;
		}
	}
</script>

<Dialog.Root bind:open>
	<Dialog.Content class="sm:max-w-[460px]">
		{#if request}
			<form class="flex flex-col gap-4" onsubmit={submit}>
				<Dialog.Header>
					<Dialog.Title>{request.title}</Dialog.Title>
					{#if request.description}
						<Dialog.Description>{request.description}</Dialog.Description>
					{/if}
				</Dialog.Header>

				<div class="grid grid-cols-[110px_1fr] items-center gap-x-3 gap-y-3">
					<Label for="library-form-name" class="text-sm text-muted-foreground">Name</Label>
					<Input id="library-form-name" class="h-8 text-sm" bind:value={values.name} required maxlength={256} />

					{#if request.fields.description}
						<Label for="library-form-description" class="text-sm text-muted-foreground self-start pt-2">Description</Label>
						<textarea
							id="library-form-description"
							class="min-h-16 rounded-md border border-input bg-transparent px-3 py-1.5 text-sm shadow-xs"
							bind:value={values.description}
						></textarea>
					{/if}

					{#if request.fields.group}
						<Label class="text-sm text-muted-foreground">Group</Label>
						<Select.Root
							type="single"
							value={values.groupuuid === '' ? NO_GROUP : values.groupuuid}
							onValueChange={(value: string) => { values.groupuuid = value === NO_GROUP ? '' : value; }}
						>
							<Select.Trigger class="h-8 w-full text-sm">{groupLabel}</Select.Trigger>
							<Select.Content>
								<Select.Item value={NO_GROUP}>Ungrouped</Select.Item>
								{#each sortedGroups as group (group.uuid)}
									<Select.Item value={group.uuid}>{group.name}</Select.Item>
								{/each}
							</Select.Content>
						</Select.Root>
					{/if}

					{#if request.fields.sortorder}
						<Label for="library-form-sortorder" class="text-sm text-muted-foreground">Sort order</Label>
						<Input id="library-form-sortorder" type="number" min={0} step={1} class="h-8 w-28 text-sm" bind:value={values.sortorder} />
					{/if}

					{#if request.fields.archived}
						<Label for="library-form-archived" class="text-sm text-muted-foreground">Archived</Label>
						<Switch id="library-form-archived" bind:checked={values.archived} />
					{/if}
				</div>

				<Dialog.Footer>
					<Button type="button" variant="outline" onclick={() => { open = false; }}>Cancel</Button>
					<Button type="submit" disabled={submitting || values.name.trim() === ''}>{request.submitLabel}</Button>
				</Dialog.Footer>
			</form>
		{/if}
	</Dialog.Content>
</Dialog.Root>
