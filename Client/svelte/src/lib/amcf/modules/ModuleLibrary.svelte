<script lang="ts">
	import { untrack } from 'svelte';
	import { useModuleTick } from '$lib/amcf/poll.svelte';
	import LibraryEntryDetail from './library/LibraryEntryDetail.svelte';
	import LibraryEditorTabs from './library/LibraryEditorTabs.svelte';
	import LibraryManageDialog from './library/LibraryManageDialog.svelte';
	import LibraryFormDialog from './library/LibraryFormDialog.svelte';
	import LibraryConfirmDialog from './library/LibraryConfirmDialog.svelte';
	import { LibraryController } from './library/libraryController.svelte';
	import type { LibraryConfirmRequest, LibraryFormRequest } from './library/libraryTypes';

	let { module, app }: { module: any; app: any } = $props();
	const poll = useModuleTick(() => module);

	const ctl = new LibraryController(() => app, () => module);

	let visible = $derived.by(() => { poll.v; return module.visible !== false; });
	let kind = $derived.by(() => { poll.v; return String(module.kind ?? ''); });
	let headID = $derived.by(() => { poll.v; return Number(module.libraryheadid); });
	let caption = $derived.by(() => { poll.v; return String(module.caption ?? ''); });
	let canEdit = $derived.by(() => { poll.v; return module.canedit === true; });
	let canSelect = $derived.by(() => { poll.v; return module.canselect === true; });

	let title = $derived(ctl.kindInfo?.name || caption || kind);
	// "Materials" -> "material": used in button captions like "New material".
	let noun = $derived.by(() => {
		const word = (ctl.kindInfo?.name || caption || 'entry').trim().toLowerCase();
		return word.length > 3 && word.endsWith('s') && !word.endsWith('ss') ? word.slice(0, -1) : word;
	});

	let formDialog: LibraryFormDialog | undefined = $state();
	let confirmDialog: LibraryConfirmDialog | undefined = $state();
	let manageDialog: LibraryManageDialog | undefined = $state();
	let importInput: HTMLInputElement | undefined = $state();

	ctl.confirmHandler = (request: LibraryConfirmRequest) => confirmDialog ? confirmDialog.ask(request) : Promise.resolve(confirm(request.message));

	// The head id changes with every change of the library (entries, groups, versions, selection, loaded entry).
	$effect(() => {
		kind;
		headID;
		untrack(() => ctl.refresh());
	});

	function showForm(request: LibraryFormRequest) {
		formDialog?.show(request);
	}

	function newEntry() {
		showForm({
			title: `New ${noun}`,
			submitLabel: 'Create',
			fields: { description: true, group: true },
			submit: (values) => ctl.createEntry(values),
		});
	}

	function newGroup() {
		showForm({
			title: 'New group',
			submitLabel: 'Create',
			fields: { sortorder: true },
			submit: (values) => ctl.createGroup(values),
		});
	}

	function importFile(file: File | undefined) {
		if (file) ctl.importEntry(file);
		if (importInput) importInput.value = '';
	}
</script>

{#if visible}
	<!-- Fills the page (or the tab) it is placed in; the panes scroll inside. When stacked with other
	     modules it keeps a usable minimum height. -->
	<div class="flex min-h-[560px] w-full flex-1 gap-2">
		<aside class="flex w-[290px] shrink-0 flex-col overflow-hidden rounded-md border bg-card">
			<LibraryEntryDetail
				{ctl}
				{canEdit}
				{canSelect}
				label={title}
				{noun}
				{showForm}
				onnew={newEntry}
				onimport={() => importInput?.click()}
				onmanage={() => manageDialog?.show()}
			/>
		</aside>
		<section class="flex min-w-0 flex-1 flex-col overflow-hidden rounded-md border bg-card">
			<LibraryEditorTabs {ctl} {canEdit} />
		</section>
	</div>

	{#if canEdit}
		<input
			bind:this={importInput}
			type="file"
			accept=".xml,application/xml,text/xml"
			class="hidden"
			onchange={(e) => importFile(e.currentTarget.files?.[0])}
		/>
	{/if}

	<LibraryManageDialog
		bind:this={manageDialog}
		{ctl}
		{canEdit}
		{title}
		{noun}
		onnew={newEntry}
		onimport={() => importInput?.click()}
		onnewgroup={newGroup}
	/>
	<LibraryFormDialog bind:this={formDialog} groups={ctl.groups} />
	<LibraryConfirmDialog bind:this={confirmDialog} />
{/if}
