<script lang="ts">
	import CircleCheck from '@lucide/svelte/icons/circle-check';
	import Info from '@lucide/svelte/icons/info';
	import TriangleAlert from '@lucide/svelte/icons/triangle-alert';
	import CircleX from '@lucide/svelte/icons/circle-x';
	import type { NotificationSeverity } from '$lib/amcf/notifications.svelte';

	let { severity, class: className = '' }: { severity: NotificationSeverity; class?: string } = $props();

	const icons = {
		success: CircleCheck,
		info: Info,
		warning: TriangleAlert,
		error: CircleX
	};

	const colors = {
		success: 'text-emerald-600 dark:text-emerald-400',
		info: 'text-blue-600 dark:text-blue-400',
		warning: 'text-amber-600 dark:text-amber-400',
		error: 'text-red-600 dark:text-red-400'
	};

	let Icon = $derived(icons[severity] ?? Info);
</script>

<Icon class="{colors[severity] ?? colors.info} {className}" aria-hidden="true" />
