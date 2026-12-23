import { createSubscriber } from 'svelte/reactivity';

export type NotificationSeverity = 'success' | 'info' | 'warning' | 'error';

export interface NotificationAction {
	caption: string;
	callback: () => void;
}

export interface NotificationOptions {
	severity: NotificationSeverity;
	title?: string;
	message: string;
	source?: string;
	action?: NotificationAction;
}

export interface NotificationToast {
	id: number;
	severity: NotificationSeverity;
	title: string;
	message: string;
	source: string;
	time: number;
	count: number;
	action: NotificationAction | null;
	color: string;
	fontColor: string;
}

export interface NotificationHistoryEntry {
	id: number;
	severity: NotificationSeverity;
	title: string;
	message: string;
	source: string;
	time: number;
	count: number;
	read: boolean;
}

export type MessageDialogAnswer = 'yes' | 'no' | 'cancel';

export interface MessageDialogRequest {
	id: number;
	dialogUUID: string;
	dialogType: 'ok' | 'okcancel' | 'yesno' | 'yesnocancel';
	title: string;
	caption: string;
	buttons: { answer: MessageDialogAnswer; caption: string }[];
}

// Notification center of the core application (Client/core/common/AMCNotifications.js).
export interface NotificationCenter {
	toasts: NotificationToast[];
	history: NotificationHistoryEntry[];
	unreadCount: number;
	messageDialogs: MessageDialogRequest[];
	subscribe(listener: () => void): () => void;
	dismiss(id: number): void;
	pause(id: number): void;
	resume(id: number): void;
	runAction(id: number): void;
	markAllRead(): void;
	clearHistory(): void;
}

const subscribers = new WeakMap<NotificationCenter, () => void>();

function track(center: NotificationCenter) {
	let subscribe = subscribers.get(center);
	if (!subscribe) {
		subscribe = createSubscriber((update) => center.subscribe(update));
		subscribers.set(center, subscribe);
	}
	subscribe();
}

/*
 * Reactive view of the application's notifications. The core replaces the arrays and the changed
 * entries on every change, so reading them here re-renders exactly when something changed.
 */
export function useNotifications(getApp: () => any) {
	function center(): NotificationCenter | null {
		const notifications = getApp()?.Notifications as NotificationCenter | undefined;
		if (!notifications) return null;
		track(notifications);
		return notifications;
	}

	return {
		get toasts(): NotificationToast[] { return center()?.toasts ?? []; },
		get history(): NotificationHistoryEntry[] { return center()?.history ?? []; },
		get unreadCount(): number { return center()?.unreadCount ?? 0; },
		get messageDialog(): MessageDialogRequest | null { return center()?.messageDialogs[0] ?? null; },
		center
	};
}
