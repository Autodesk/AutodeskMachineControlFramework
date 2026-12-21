<script lang="ts">
	import * as Tabs from '$lib/components/ui/tabs/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import Eye from '@lucide/svelte/icons/eye';
	import LibraryParameterTable from './LibraryParameterTable.svelte';
	import LibrarySequences from './LibrarySequences.svelte';
	import LibraryHistory from './LibraryHistory.svelte';
	import type { LibraryController } from './libraryController.svelte';

	let { ctl, canEdit }: { ctl: LibraryController; canEdit: boolean } = $props();

	let tab = $state('settings');

	let editor = $derived(ctl.editor);
	let version = $derived(editor?.data.version);
	let viewing = $derived(version !== undefined && !version.iscurrent);
	let editable = $derived(canEdit && version?.iscurrent === true);
	let settingsDirty = $derived(editor ? editor.parametersDirty || editor.customDirty : false);
	let sequencesDirty = $derived(editor ? editor.dirtySlots.length > 0 : false);
</script>

{#if !editor || !version}
	<div class="flex h-full items-center justify-center p-8 text-sm text-muted-foreground">
		{ctl.busy || !ctl.listsLoaded ? 'Loading…' : 'Nothing to show.'}
	</div>
{:else}
	<Tabs.Root bind:value={tab} class="flex h-full min-h-0 flex-col gap-0">
		<div class="shrink-0 border-b px-3 pt-2 pb-2">
			<Tabs.List>
				<Tabs.Trigger value="settings" class="px-4">
					Settings
					{#if settingsDirty}
						<span class="size-2 rounded-full bg-amber-500" title="Unsaved changes"></span>
					{/if}
				</Tabs.Trigger>
				<Tabs.Trigger value="sequences" class="px-4">
					Sequences
					{#if sequencesDirty}
						<span class="size-2 rounded-full bg-amber-500" title="Unsaved changes"></span>
					{/if}
				</Tabs.Trigger>
				<Tabs.Trigger value="history" class="px-4">History</Tabs.Trigger>
			</Tabs.List>
		</div>

		{#if viewing}
			<div class="flex h-9 shrink-0 items-center gap-2 border-b bg-info/10 px-3 text-sm">
				<Eye class="size-4 shrink-0 text-info" />
				<span class="min-w-0 truncate">
					Viewing version {version.versionnumber}{version.name ? ` · ${version.name}` : ''} (read only)
				</span>
				<span class="text-muted-foreground">·</span>
				<Button variant="link" size="sm" class="h-7 px-0" disabled={ctl.busy} onclick={() => ctl.openEntry(ctl.openEntryUUID)}>Back to current</Button>
			</div>
		{/if}

		<Tabs.Content value="settings" class="min-h-0 flex-1 overflow-y-auto">
			<LibraryParameterTable {editor} readonly={!editable} />
		</Tabs.Content>
		<Tabs.Content value="sequences" class="flex min-h-0 flex-1 flex-col">
			<LibrarySequences {ctl} {editor} readonly={!editable} />
		</Tabs.Content>
		<Tabs.Content value="history" class="min-h-0 flex-1 overflow-y-auto">
			<LibraryHistory {ctl} {canEdit} />
		</Tabs.Content>
	</Tabs.Root>
{/if}
