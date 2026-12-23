<script lang="ts">
	import * as DropdownMenu from '$lib/components/ui/dropdown-menu/index.js';
	import Bell from '@lucide/svelte/icons/bell';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import NotificationIcon from '$lib/amcf/NotificationIcon.svelte';
	import { useNotifications } from '$lib/amcf/notifications.svelte';

	let { app }: { app: any } = $props();
	const notifications = useNotifications(() => app);

	let unread = $derived(notifications.unreadCount);
	let history = $derived(notifications.history);

	const timeFormat = new Intl.DateTimeFormat([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });

	// Whatever was listed while the menu was open counts as read.
	function onOpenChange() {
		notifications.center()?.markAllRead();
	}

	function clearHistory(event: Event) {
		event.preventDefault();
		notifications.center()?.clearHistory();
	}
</script>

<DropdownMenu.Root {onOpenChange}>
	<DropdownMenu.Trigger>
		{#snippet child({ props })}
			<button
				{...props}
				class="relative p-2 hover:bg-toolbar-foreground/10 rounded"
				aria-label={unread > 0 ? `Notifications, ${unread} unread` : 'Notifications'}
				title="Notifications"
			>
				<Bell class="h-4 w-4" />
				{#if unread > 0}
					<span
						class="absolute top-0.5 right-0.5 min-w-4 h-4 px-1 rounded-full bg-destructive text-white text-[10px] font-semibold leading-4 text-center tabular-nums"
						aria-hidden="true"
					>
						{unread > 99 ? '99+' : unread}
					</span>
				{/if}
			</button>
		{/snippet}
	</DropdownMenu.Trigger>
	<DropdownMenu.Content align="end" class="w-[380px] max-w-[calc(100vw-1rem)] p-0">
		<div class="flex items-center gap-2 border-b px-3 py-1.5">
			<span class="flex-1 text-sm font-semibold">Notifications</span>
			<DropdownMenu.Item class="h-7 px-2 text-xs" disabled={history.length === 0} onSelect={clearHistory}>
				<Trash2 class="h-3.5 w-3.5" /> Clear
			</DropdownMenu.Item>
		</div>
		<div class="max-h-[60vh] overflow-y-auto">
			{#each history as entry (entry.id)}
				<div class="flex items-start gap-2.5 border-b px-3 py-2 last:border-b-0">
					<NotificationIcon severity={entry.severity} class="mt-0.5 h-4 w-4 shrink-0" />
					<div class="min-w-0 flex-1">
						<div class="flex items-baseline gap-2">
							<span class="flex-1 text-sm font-medium break-words">{entry.title || entry.message}</span>
							{#if entry.count > 1}
								<span class="shrink-0 text-xs text-muted-foreground tabular-nums">×{entry.count}</span>
							{/if}
						</div>
						{#if entry.title && entry.message}
							<div class="text-xs text-muted-foreground break-words whitespace-pre-line">{entry.message}</div>
						{/if}
						<div class="text-[11px] text-muted-foreground">
							{#if entry.source}{entry.source} · {/if}{timeFormat.format(entry.time)}
						</div>
					</div>
				</div>
			{:else}
				<div class="px-3 py-6 text-center text-sm text-muted-foreground">No notifications in this session.</div>
			{/each}
		</div>
	</DropdownMenu.Content>
</DropdownMenu.Root>
