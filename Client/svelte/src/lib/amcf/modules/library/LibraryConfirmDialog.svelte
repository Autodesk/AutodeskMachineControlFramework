<script lang="ts">
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import type { LibraryConfirmRequest } from './libraryTypes';

	let open = $state(false);
	let request: LibraryConfirmRequest | null = $state.raw(null);
	let resolver: ((confirmed: boolean) => void) | null = null;

	function settle(confirmed: boolean) {
		const resolve = resolver;
		resolver = null;
		open = false;
		resolve?.(confirmed);
	}

	export function ask(confirmRequest: LibraryConfirmRequest): Promise<boolean> {
		resolver?.(false);
		request = confirmRequest;
		open = true;
		return new Promise<boolean>((resolve) => {
			resolver = resolve;
		});
	}
</script>

<Dialog.Root bind:open onOpenChange={(next: boolean) => { if (!next) settle(false); }}>
	<Dialog.Content class="sm:max-w-[420px]" showCloseButton={false}>
		{#if request}
			<Dialog.Header>
				<Dialog.Title>{request.title}</Dialog.Title>
				<Dialog.Description>{request.message}</Dialog.Description>
			</Dialog.Header>
			<Dialog.Footer>
				<Button variant="outline" onclick={() => settle(false)}>Cancel</Button>
				<Button variant={request.destructive ? 'destructive' : 'default'} onclick={() => settle(true)}>{request.confirmLabel}</Button>
			</Dialog.Footer>
		{/if}
	</Dialog.Content>
</Dialog.Root>
