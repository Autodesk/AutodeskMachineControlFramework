<script lang="ts">
	import X from '@lucide/svelte/icons/x';
	import NotificationIcon from '$lib/amcf/NotificationIcon.svelte';
	import { useNotifications, type NotificationToast } from '$lib/amcf/notifications.svelte';

	let { app }: { app: any } = $props();
	const notifications = useNotifications(() => app);

	const borders = {
		success: 'border-l-emerald-500',
		info: 'border-l-blue-500',
		warning: 'border-l-amber-500',
		error: 'border-l-red-500'
	};

	// Colours of server hints; the core only passes validated #rrggbb values.
	function customStyle(toast: NotificationToast): string {
		let style = '';
		if (toast.color) style += `background-color: ${toast.color}; border-color: ${toast.color};`;
		if (toast.fontColor) style += `color: ${toast.fontColor};`;
		return style;
	}

	function isAssertive(toast: NotificationToast): boolean {
		return toast.severity === 'warning' || toast.severity === 'error';
	}

	function pause(id: number) { notifications.center()?.pause(id); }
	function resume(id: number) { notifications.center()?.resume(id); }
	function dismiss(id: number) { notifications.center()?.dismiss(id); }
	function runAction(id: number) { notifications.center()?.runAction(id); }
</script>

<section
	data-amcf-toasts
	aria-label="Notifications"
	class="fixed bottom-10 right-4 z-[100] flex w-[360px] max-w-[calc(100vw-2rem)] flex-col gap-2 pointer-events-none"
>
	{#each notifications.toasts as toast (toast.id)}
		{@const custom = toast.color !== '' || toast.fontColor !== ''}
		<div
			role="group"
			class="pointer-events-auto animate-in slide-in-from-bottom-2 fade-in duration-200 flex items-start gap-3 rounded-md border border-l-4 bg-popover px-3 py-2.5 text-popover-foreground shadow-lg {borders[toast.severity]}"
			style={customStyle(toast)}
			onmouseenter={() => pause(toast.id)}
			onmouseleave={() => resume(toast.id)}
			onfocusin={() => pause(toast.id)}
			onfocusout={() => resume(toast.id)}
		>
			<NotificationIcon severity={toast.severity} class="mt-0.5 h-4 w-4 shrink-0" />
			<div
				class="min-w-0 flex-1"
				role={isAssertive(toast) ? 'alert' : 'status'}
				aria-live={isAssertive(toast) ? 'assertive' : 'polite'}
				aria-atomic="true"
			>
				{#if toast.title}
					<div class="text-sm font-semibold break-words">{toast.title}</div>
				{/if}
				{#if toast.message}
					<div class="text-sm break-words whitespace-pre-line {toast.title ? (custom ? 'opacity-80' : 'text-muted-foreground') : ''}">{toast.message}</div>
				{/if}
				{#if toast.source || toast.action}
					<div class="mt-1 flex items-center gap-2 text-[11px] {custom ? 'opacity-70' : 'text-muted-foreground'}">
						{#if toast.source}
							<span class="truncate">{toast.source}</span>
						{/if}
						{#if toast.action}
							<button
								type="button"
								class="font-semibold hover:underline {custom ? '' : 'text-primary'}"
								onclick={() => runAction(toast.id)}
							>
								{toast.action.caption}
							</button>
						{/if}
					</div>
				{/if}
			</div>
			{#if toast.count > 1}
				<span class="mt-0.5 shrink-0 text-xs font-semibold tabular-nums" aria-label="{toast.count} times">×{toast.count}</span>
			{/if}
			<button
				type="button"
				class="-mr-1 shrink-0 rounded p-1 opacity-60 transition-opacity hover:opacity-100"
				aria-label="Dismiss notification"
				onclick={() => dismiss(toast.id)}
			>
				<X class="h-4 w-4" />
			</button>
		</div>
	{/each}
</section>
