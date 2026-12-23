<script lang="ts">
	import * as Dialog from '$lib/components/ui/dialog/index.js';
	import { Button } from '$lib/components/ui/button/index.js';
	import { useNotifications, type MessageDialogAnswer } from '$lib/amcf/notifications.svelte';

	let { app }: { app: any } = $props();
	const notifications = useNotifications(() => app);

	// Message dialogs of the server (ShowMessageDlg), shown one at a time.
	let dialog = $derived(notifications.messageDialog);
	// The default button is the first one (OK / Yes); it is placed last, on the right.
	let buttons = $derived(dialog ? [...dialog.buttons].reverse() : []);
	// Closing with Escape or the close button counts as Cancel, or as OK for a plain message.
	// A yes/no question has to be answered with one of its buttons.
	let dismissAnswer = $derived.by((): MessageDialogAnswer | null => {
		if (!dialog) return null;
		if (dialog.buttons.some((button) => button.answer === 'cancel')) return 'cancel';
		if (dialog.dialogType === 'ok') return 'yes';
		return null;
	});

	function answer(value: MessageDialogAnswer) {
		if (dialog) app.answerMessageDialog(dialog.id, value);
	}

	function onOpenChange(open: boolean) {
		if (!open && dismissAnswer) answer(dismissAnswer);
	}
</script>

<Dialog.Root open={dialog !== null} {onOpenChange}>
	<Dialog.Content
		class="sm:max-w-[440px]"
		showCloseButton={dismissAnswer !== null}
		escapeKeydownBehavior={dismissAnswer !== null ? 'close' : 'ignore'}
		interactOutsideBehavior="ignore"
	>
		{#if dialog}
			<Dialog.Header>
				<Dialog.Title>{dialog.title || 'Message'}</Dialog.Title>
				{#if dialog.caption}
					<Dialog.Description class="whitespace-pre-line break-words">{dialog.caption}</Dialog.Description>
				{/if}
			</Dialog.Header>
			<Dialog.Footer>
				{#each buttons as button (button.answer)}
					<Button variant={button.answer === 'yes' ? 'default' : 'outline'} onclick={() => answer(button.answer)}>
						{button.caption}
					</Button>
				{/each}
			</Dialog.Footer>
		{/if}
	</Dialog.Content>
</Dialog.Root>
