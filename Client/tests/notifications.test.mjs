// Run with: cd Client/tests && npm test   (or from the repository root: node --test 'Client/tests/*.test.mjs')
//
// Framework notifications: app.notify shows toasts (at most three, the rest waits), merges duplicates,
// hides them after a severity dependent time unless hovered, and keeps a history of the session.
// Server client actions (shownotification, showhint, hidehint, showmessagedlg) and failed events or
// widget requests end up in the same notification center.

import { test, mock } from "node:test";
import assert from "node:assert/strict";

import { importCore } from "./support/coreLoader.mjs";

const AMCApplication = await importCore ("common/AMCApplication.js");

const WIDGET_UUID = "00000000-0000-4000-8000-000000000001";
const DIALOG_UUID = "00000000-0000-4000-8000-000000000002";

function createApp () {
	return new AMCApplication ("http://127.0.0.1:1/api", null);
}

function settle () {
	return new Promise ((resolve) => setImmediate (resolve));
}

test ("toasts hide after the severity duration, errors stay", (t) => {
	t.mock.timers.enable ({ apis: ["setTimeout", "Date"] });
	const app = createApp ();
	const center = app.Notifications;

	app.notify ({ severity: "success", message: "saved" });
	app.notify ({ severity: "error", message: "broken" });
	assert.equal (center.toasts.length, 2);

	t.mock.timers.tick (3999);
	assert.equal (center.toasts.length, 2);
	t.mock.timers.tick (1);
	assert.deepEqual (center.toasts.map ((toast) => toast.message), ["broken"]);

	t.mock.timers.tick (60000);
	assert.deepEqual (center.toasts.map ((toast) => toast.message), ["broken"]);
	assert.equal (center.history.length, 2, "dismissed toasts stay in the history");
});

test ("at most three toasts are visible, the others wait", () => {
	const app = createApp ();
	const center = app.Notifications;

	const ids = ["a", "b", "c", "d"].map ((message) => app.notify ({ severity: "error", message }));
	assert.deepEqual (center.toasts.map ((toast) => toast.message), ["a", "b", "c"]);

	app.dismissNotification (ids[0]);
	assert.deepEqual (center.toasts.map ((toast) => toast.message), ["b", "c", "d"]);
});

test ("duplicates merge into one toast with a counter and restart its timer", (t) => {
	t.mock.timers.enable ({ apis: ["setTimeout", "Date"] });
	const app = createApp ();
	const center = app.Notifications;

	const first = app.notify ({ severity: "info", title: "Hint", message: "same" });
	t.mock.timers.tick (4000);
	const second = app.notify ({ severity: "info", title: "Hint", message: "same" });

	assert.equal (second, first);
	assert.equal (center.toasts.length, 1);
	assert.equal (center.toasts[0].count, 2);
	assert.equal (center.history.length, 1);
	assert.equal (center.history[0].count, 2);

	t.mock.timers.tick (4999);
	assert.equal (center.toasts.length, 1, "timer restarted by the duplicate");
	t.mock.timers.tick (1);
	assert.equal (center.toasts.length, 0);
});

test ("hovering pauses the timer", (t) => {
	t.mock.timers.enable ({ apis: ["setTimeout", "Date"] });
	const app = createApp ();
	const center = app.Notifications;

	const id = app.notify ({ severity: "warning", message: "careful" });
	t.mock.timers.tick (3000);
	center.pause (id);
	t.mock.timers.tick (60000);
	assert.equal (center.toasts.length, 1);

	center.resume (id);
	t.mock.timers.tick (4999);
	assert.equal (center.toasts.length, 1);
	t.mock.timers.tick (1);
	assert.equal (center.toasts.length, 0);
});

test ("history keeps 50 entries, newest first, with an unread counter", () => {
	const app = createApp ();
	const center = app.Notifications;

	for (let index = 0; index < 55; index++)
		app.notify ({ severity: "error", message: "message " + index });

	assert.equal (center.history.length, 50);
	assert.equal (center.history[0].message, "message 54");
	assert.equal (center.unreadCount, 50);

	center.markAllRead ();
	assert.equal (center.unreadCount, 0);
	center.clearHistory ();
	assert.equal (center.history.length, 0);
});

test ("a toast action runs once and closes the toast", () => {
	const app = createApp ();
	const center = app.Notifications;
	let runs = 0;

	const id = app.notify ({ severity: "error", message: "failed", action: { caption: "Retry", callback: () => { runs++; } } });
	center.runAction (id);
	center.runAction (id);

	assert.equal (runs, 1);
	assert.equal (center.toasts.length, 0);
});

test ("showSnackBar maps the colour to a severity", () => {
	const app = createApp ();
	app.showSnackBar ("layer change failed", "error", 8000);
	app.showSnackBar ("plain", "secondary", 3000);

	assert.deepEqual (app.Notifications.toasts.map ((toast) => toast.severity), ["error", "info"]);
});

test ("shownotification, showhint and hidehint client actions", () => {
	const app = createApp ();
	const center = app.Notifications;

	app.executeClientActions ([
		{ action: "shownotification", severity: "warning", title: "Saved", message: "Applies at the next initialisation" },
		{ action: "showhint", hint: "Material loaded", timeout: 3000, color: "#112233", fontcolor: "red; background: url(x)" }
	]);

	assert.equal (center.toasts.length, 2);
	assert.deepEqual (
		{ severity: center.toasts[0].severity, title: center.toasts[0].title, source: center.toasts[0].source },
		{ severity: "warning", title: "Saved", source: "server" }
	);
	const hint = center.toasts[1];
	assert.equal (hint.severity, "info");
	assert.equal (hint.source, "hint");
	assert.equal (hint.message, "Material loaded");
	assert.equal (hint.duration, 3000);
	assert.equal (hint.color, "#112233");
	assert.equal (hint.fontColor, "", "invalid colours are dropped");

	app.executeClientActions ([{ action: "hidehint" }]);
	assert.deepEqual (center.toasts.map ((toast) => toast.source), ["server"]);
});

test ("showmessagedlg answers trigger the matching event", () => {
	const app = createApp ();
	const center = app.Notifications;
	const events = [];
	app.triggerUIEvent = (eventName, sender, values) => events.push ({ eventName, sender, values });

	app.executeClientActions ([{
		action: "showmessagedlg", dialoguuid: DIALOG_UUID, dialogtype: "yesnocancel",
		caption: "Overwrite the file?", title: "Confirm", yesevent: "onyes", noevent: "", cancelevent: "oncancel"
	}]);

	assert.equal (center.messageDialogs.length, 1);
	const dialog = center.messageDialogs[0];
	assert.deepEqual (dialog.buttons.map ((button) => button.caption), ["Yes", "No", "Cancel"]);

	app.answerMessageDialog (dialog.id, "no");
	assert.equal (center.messageDialogs.length, 0);
	assert.deepEqual (events, [], "no event without an event name");

	app.executeClientActions ([{ action: "showmessagedlg", dialoguuid: DIALOG_UUID, dialogtype: "ok", caption: "Done", title: "", yesevent: "onok" }]);
	app.answerMessageDialog (center.messageDialogs[0].id, "yes");
	assert.deepEqual (events, [{ eventName: "onok", sender: DIALOG_UUID, values: {} }]);
});

test ("a failed UI event becomes an error toast", async () => {
	const app = createApp ();
	let callbacks = 0;
	app.axiosPostRequest = () => Promise.resolve ({ data: { errorcode: 4711, errormessage: "Plugin exception" } });

	app.triggerUIEvent ("onstart", null, {}, () => { callbacks++; });
	await settle ();

	const toast = app.Notifications.toasts[0];
	assert.deepEqual (
		{ severity: toast.severity, title: toast.title, message: toast.message, source: toast.source },
		{ severity: "error", title: "Action failed", message: "Plugin exception", source: "onstart" }
	);
	assert.equal (callbacks, 1, "execution callback still runs");
});

test ("a failed widget request becomes an error toast unless the caller handles it", async () => {
	const app = createApp ();
	app.axiosPostRequest = () => Promise.reject (new Error ("server unavailable"));

	app.triggerWidgetRequest (WIDGET_UUID, "changelayer", {});
	await settle ();
	assert.equal (app.Notifications.toasts[0].message, "server unavailable");
	assert.equal (app.Notifications.toasts[0].source, "changelayer");

	const handled = mock.fn ();
	app.triggerWidgetRequest (WIDGET_UUID, "changelayer", {}, undefined, handled);
	await settle ();
	assert.equal (handled.mock.callCount (), 1);
	assert.equal (app.Notifications.toasts[0].count, 1, "no second toast");
});
