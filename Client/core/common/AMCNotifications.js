/*++

Copyright (C) 2026 Autodesk Inc.

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
 * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
 * Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.
 * Neither the name of the Autodesk Inc. nor the
names of its contributors may be used to endorse or promote products
derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL AUTODESK INC. BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

 */

/**
 * @typedef {"success" | "info" | "warning" | "error"} NotificationSeverity
 * @typedef {{ caption: string, callback: () => void }} NotificationAction
 * @typedef {{ id: number, severity: NotificationSeverity, title: string, message: string, source: string, time: number,
 *             count: number, action: NotificationAction | null, color: string, fontColor: string, duration: number }} NotificationToast
 * @typedef {{ id: number, severity: NotificationSeverity, title: string, message: string, source: string, time: number,
 *             count: number, read: boolean }} NotificationHistoryEntry
 * @typedef {"yes" | "no" | "cancel"} MessageDialogAnswer
 * @typedef {"ok" | "okcancel" | "yesno" | "yesnocancel"} MessageDialogType
 * @typedef {{ answer: MessageDialogAnswer, caption: string }} MessageDialogButton
 * @typedef {{ id: number, dialogUUID: string, dialogType: MessageDialogType, title: string, caption: string,
 *             buttons: MessageDialogButton[], events: Record<MessageDialogAnswer, string> }} MessageDialogRequest
 * @typedef {{ remaining: number, startedAt: number, handle: ReturnType<typeof setTimeout> | null, paused: boolean }} ToastTimer
 */

/** @type {NotificationSeverity[]} */
export const NOTIFICATION_SEVERITIES = ["success", "info", "warning", "error"];

// Display time of a toast per severity. Errors stay until they are dismissed.
/** @type {Record<NotificationSeverity, number>} */
export const NOTIFICATION_DURATIONS_MS = { success: 4000, info: 5000, warning: 8000, error: 0 };

export const MAX_VISIBLE_TOASTS = 3;
export const NOTIFICATION_HISTORY_SIZE = 50;

// The answer of a message dialog button selects the server event: yes -> yesevent, no -> noevent, cancel -> cancelevent.
/** @type {Record<MessageDialogType, MessageDialogButton[]>} */
const MESSAGE_DIALOG_BUTTONS = {
	ok: [{ answer: "yes", caption: "OK" }],
	okcancel: [{ answer: "yes", caption: "OK" }, { answer: "cancel", caption: "Cancel" }],
	yesno: [{ answer: "yes", caption: "Yes" }, { answer: "no", caption: "No" }],
	yesnocancel: [{ answer: "yes", caption: "Yes" }, { answer: "no", caption: "No" }, { answer: "cancel", caption: "Cancel" }]
};

// Colours end up in inline styles, so anything but a plain #rrggbb value is dropped.
const NOTIFICATION_COLOR_PATTERN = /^#[0-9a-fA-F]{6}$/;

/** @param {unknown} value */
function toText (value)
{
	if ((value === undefined) || (value === null))
		return "";
	return String (value);
}

/** @param {unknown} value */
function toColor (value)
{
	const text = toText (value).trim ();
	return NOTIFICATION_COLOR_PATTERN.test (text) ? text : "";
}

/**
 * @param {any} value
 * @returns {NotificationAction | null}
 */
function toAction (value)
{
	if (!value || (typeof value !== "object"))
		return null;
	const caption = toText (value.caption ?? value.label).trim ();
	const callback = value.callback ?? value.run;
	if ((caption === "") || (typeof callback !== "function"))
		return null;
	return { caption, callback };
}

/*
 * Framework notifications of one browser session: the visible toasts, the toasts waiting for a free
 * place, the notification history behind the bell, and the message dialogs requested by the server.
 *
 * Frontends read toasts, history, unreadCount and messageDialogs and subscribe to changes. Every change
 * replaces these arrays and the entries that changed, so frontends can compare by identity.
 */
export default class AMCNotificationCenter {

	constructor ()
	{
		/** @type {NotificationToast[]} */
		this.toasts = [];
		/** @type {NotificationHistoryEntry[]} */
		this.history = [];
		this.unreadCount = 0;
		/** @type {MessageDialogRequest[]} */
		this.messageDialogs = [];

		/** @type {NotificationToast[]} */
		this._queue = [];
		// Timers of the visible toasts that hide themselves.
		/** @type {Map<number, ToastTimer>} */
		this._timers = new Map ();
		/** @type {Set<() => void>} */
		this._listeners = new Set ();
		this._nextID = 1;
	}

	/**
	 * @param {() => void} listener
	 * @returns {() => void} unsubscribe
	 */
	subscribe (listener)
	{
		if (typeof listener !== "function")
			return () => {};
		this._listeners.add (listener);
		return () => { this._listeners.delete (listener); };
	}

	// options: { severity, title, message, source, action: { caption, callback }, duration, color, fontColor }
	// Returns the id of the toast, or 0 if there is nothing to show.
	/**
	 * @param {any} options
	 * @returns {number}
	 */
	notify (options)
	{
		const spec = (options && (typeof options === "object")) ? options : { message: options };
		/** @type {NotificationSeverity} */
		const severity = NOTIFICATION_SEVERITIES.includes (spec.severity) ? spec.severity : "info";
		const title = toText (spec.title).trim ();
		const message = toText (spec.message).trim ();
		if ((title === "") && (message === ""))
			return 0;

		let duration = NOTIFICATION_DURATIONS_MS[severity];
		if ((severity !== "error") && Number.isFinite (spec.duration) && (spec.duration > 0))
			duration = spec.duration;

		const now = Date.now ();
		const action = toAction (spec.action);

		const duplicate = this._findDuplicate (severity, title, message);
		if (duplicate) {
			const merged = { ...duplicate, count: duplicate.count + 1, time: now };
			if (action)
				merged.action = action;
			this._replaceToast (merged);
			if (this._timers.has (merged.id))
				this._restartTimer (merged.id, merged.duration);
			this._addToHistory (merged);
			this._changed ();
			return merged.id;
		}

		/** @type {NotificationToast} */
		const toast = {
			id: this._nextID++,
			severity,
			title,
			message,
			source: toText (spec.source).trim (),
			time: now,
			count: 1,
			action,
			color: toColor (spec.color),
			fontColor: toColor (spec.fontColor),
			duration
		};

		this._addToHistory (toast);
		if (this.toasts.length < MAX_VISIBLE_TOASTS)
			this._show (toast);
		else
			this._queue.push (toast);

		this._changed ();
		return toast.id;
	}

	/** @param {number} id */
	dismiss (id)
	{
		if (this._remove ((toast) => toast.id === id))
			this._changed ();
	}

	/** @param {string} source */
	dismissSource (source)
	{
		const sourceText = toText (source);
		if (this._remove ((toast) => toast.source === sourceText))
			this._changed ();
	}

	// Stops the timer of a toast while the user looks at it (hover or keyboard focus).
	/** @param {number} id */
	pause (id)
	{
		const timer = this._timers.get (id);
		if (!timer || timer.paused)
			return;
		timer.paused = true;
		if (timer.handle !== null) {
			clearTimeout (timer.handle);
			timer.handle = null;
			timer.remaining = Math.max (0, timer.remaining - (Date.now () - timer.startedAt));
		}
	}

	/** @param {number} id */
	resume (id)
	{
		const timer = this._timers.get (id);
		if (!timer || !timer.paused)
			return;
		timer.paused = false;
		this._restartTimer (id, timer.remaining);
	}

	// Runs the action of a toast and closes it.
	/** @param {number} id */
	runAction (id)
	{
		const toast = this.toasts.find ((entry) => entry.id === id);
		if (!toast || !toast.action)
			return;
		this.dismiss (id);
		try {
			toast.action.callback ();
		}
		catch (err) {
			console.error ("[notifications] action of notification " + id + " failed:", err);
		}
	}

	markAllRead ()
	{
		if (this.unreadCount === 0)
			return;
		this.history = this.history.map ((entry) => entry.read ? entry : { ...entry, read: true });
		this.unreadCount = 0;
		this._changed ();
	}

	clearHistory ()
	{
		if (this.history.length === 0)
			return;
		this.history = [];
		this.unreadCount = 0;
		this._changed ();
	}

	// spec: { dialogUUID, dialogType, title, caption, events: { yes, no, cancel } }. Returns the dialog id.
	/**
	 * @param {any} spec
	 * @returns {number}
	 */
	showMessageDialog (spec)
	{
		/** @type {MessageDialogType} */
		const dialogType = Object.prototype.hasOwnProperty.call (MESSAGE_DIALOG_BUTTONS, spec.dialogType) ? spec.dialogType : "ok";
		const events = spec.events || {};
		/** @type {MessageDialogRequest} */
		const dialog = {
			id: this._nextID++,
			dialogUUID: toText (spec.dialogUUID),
			dialogType,
			title: toText (spec.title),
			caption: toText (spec.caption),
			buttons: MESSAGE_DIALOG_BUTTONS[dialogType],
			events: { yes: toText (events.yes), no: toText (events.no), cancel: toText (events.cancel) }
		};
		this.messageDialogs = [...this.messageDialogs, dialog];
		this._changed ();
		return dialog.id;
	}

	// Removes a message dialog and returns it, or null if it is not open anymore.
	/**
	 * @param {number} id
	 * @returns {MessageDialogRequest | null}
	 */
	closeMessageDialog (id)
	{
		const dialog = this.messageDialogs.find ((entry) => entry.id === id);
		if (!dialog)
			return null;
		this.messageDialogs = this.messageDialogs.filter ((entry) => entry.id !== id);
		this._changed ();
		return dialog;
	}

	clearMessageDialogs ()
	{
		if (this.messageDialogs.length === 0)
			return;
		this.messageDialogs = [];
		this._changed ();
	}

	/**
	 * @param {NotificationSeverity} severity
	 * @param {string} title
	 * @param {string} message
	 * @returns {NotificationToast | null}
	 */
	_findDuplicate (severity, title, message)
	{
		/** @param {NotificationToast} toast */
		const matches = (toast) => (toast.severity === severity) && (toast.title === title) && (toast.message === message);
		return this.toasts.find (matches) || this._queue.find (matches) || null;
	}

	/** @param {NotificationToast} toast */
	_replaceToast (toast)
	{
		/** @param {NotificationToast} entry */
		const replace = (entry) => (entry.id === toast.id) ? toast : entry;
		this.toasts = this.toasts.map (replace);
		this._queue = this._queue.map (replace);
	}

	/** @param {NotificationToast} toast */
	_show (toast)
	{
		this.toasts = [...this.toasts, toast];
		if (toast.duration > 0) {
			this._timers.set (toast.id, { remaining: toast.duration, startedAt: 0, handle: null, paused: false });
			this._restartTimer (toast.id, toast.duration);
		}
	}

	// A paused timer only takes over the new remaining time and starts when the toast is resumed.
	/**
	 * @param {number} id
	 * @param {number} remaining
	 */
	_restartTimer (id, remaining)
	{
		const timer = this._timers.get (id);
		if (!timer)
			return;
		if (timer.handle !== null) {
			clearTimeout (timer.handle);
			timer.handle = null;
		}
		timer.remaining = remaining;
		if (timer.paused)
			return;
		timer.startedAt = Date.now ();
		timer.handle = setTimeout (() => {
			timer.handle = null;
			this.dismiss (id);
		}, remaining);
	}

	// Removes the visible and waiting toasts that match and moves waiting toasts into the free places.
	/**
	 * @param {(toast: NotificationToast) => boolean} predicate
	 * @returns {boolean} whether a toast was removed
	 */
	_remove (predicate)
	{
		const visibleCount = this.toasts.length;
		const queuedCount = this._queue.length;

		for (const toast of this.toasts) {
			if (predicate (toast))
				this._stopTimer (toast.id);
		}
		this.toasts = this.toasts.filter ((toast) => !predicate (toast));
		this._queue = this._queue.filter ((toast) => !predicate (toast));

		let next;
		while ((this.toasts.length < MAX_VISIBLE_TOASTS) && (next = this._queue.shift ()))
			this._show (next);

		return (this.toasts.length !== visibleCount) || (this._queue.length !== queuedCount);
	}

	/** @param {number} id */
	_stopTimer (id)
	{
		const timer = this._timers.get (id);
		if (timer && (timer.handle !== null))
			clearTimeout (timer.handle);
		this._timers.delete (id);
	}

	/** @param {NotificationToast} toast */
	_addToHistory (toast)
	{
		/** @type {NotificationHistoryEntry} */
		const entry = {
			id: toast.id,
			severity: toast.severity,
			title: toast.title,
			message: toast.message,
			source: toast.source,
			time: toast.time,
			count: toast.count,
			read: false
		};
		const others = this.history.filter ((existing) => existing.id !== toast.id);
		this.history = [entry, ...others].slice (0, NOTIFICATION_HISTORY_SIZE);
		this.unreadCount = this.history.filter ((existing) => !existing.read).length;
	}

	_changed ()
	{
		for (const listener of [...this._listeners]) {
			try {
				listener ();
			}
			catch (err) {
				console.error ("[notifications] change listener failed:", err);
			}
		}
	}

}
