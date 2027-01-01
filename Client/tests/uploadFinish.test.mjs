// Run with: cd Client/tests && npm test   (or from the repository root: node --test 'Client/tests/*.test.mjs')
//
// /upload/finish makes the server hash the whole stream (twice: SHA-256 and blockwise SHA-256), so its
// duration grows with the file size. On slow hardware a large file takes longer than the default 10 s
// request timeout: the client aborted the request, swallowed the error and the upload widget stayed at
// 100 % forever, although the server had stored and validated the file. The finish request therefore
// runs without a timeout (like the chunk POSTs), and any failed upload request is reported to the
// upload state so the frontend can show it.

import { test } from "node:test";
import assert from "node:assert/strict";

import { importCore } from "./support/coreLoader.mjs";

const AMCApplication = await importCore ("common/AMCApplication.js");
const AMCUpload = await importCore ("common/AMCImplementation_Upload.js");
const AMCUploadState = await importCore ("common/AMCImplementation_UploadState.js");

const ITEM_UUID = "00000000-0000-4000-8000-000000000001";
const STREAM_UUID = "00000000-0000-4000-8000-000000000002";
const CONTEXT_UUID = "00000000-0000-4000-8000-000000000003";

// Node has Blob and File but no FileReader; AMCUpload only uses readAsArrayBuffer + onload.
globalThis.FileReader = class {
	readAsArrayBuffer (blob) {
		blob.arrayBuffer ().then ((buffer) => { this.result = buffer; this.onload (); });
	}
};

// File reads and checksum calculation may take any number of event loop turns.
// Wait for the upload to report its outcome, including an unexpected one.
function observeUpload (state) {
	const { promise, resolve } = Promise.withResolvers ();
	const callbacks = { complete: 0, error: 0, done: promise };
	state._onComplete = () => { callbacks.complete++; resolve (); };
	state._onError = () => { callbacks.error++; resolve (); };
	return callbacks;
}

// finish: how the /upload/finish request ends ("resolve" or "reject").
function createUpload (finish) {
	const app = new AMCApplication ("http://127.0.0.1:1/api", null);
	app.API.authToken = "1".repeat (64);

	const requests = { posts: [], events: [] };
	app.axiosPostRequest = (url, data, config) => {
		requests.posts.push ({ url, data, config });
		if (url === "/upload/")
			return Promise.resolve ({ data: { streamuuid: STREAM_UUID } });
		if (url.endsWith ("/finish")) {
			if (finish === "reject")
				return Promise.reject (new Error ("timeout of 10000ms exceeded"));
			return Promise.resolve ({ data: { contextuuid: CONTEXT_UUID } });
		}
		return Promise.reject (new Error ("unexpected POST " + url));
	};
	app.axiosPostFormData = () => Promise.resolve ({ data: {} });
	app.triggerUIEvent = (eventName, sender, values) => requests.events.push ({ eventName, sender, values });

	const state = new AMCUploadState (ITEM_UUID);
	state.setChosenFile (new File ([new Uint8Array (1024)], "part.mp4", { type: "video/mp4" }));
	state.generateUploadID ();

	return { app, state, requests, callbacks: observeUpload (state) };
}

for (const [label, start] of [
	["image", (app, state) => app.performImageUpload (state, "onsuccess", "onfailure")],
	["build", (app, state) => app.performJobUpload (state, "onsuccess", "onfailure")],
]) {
	test (`${label} upload: the finish request has no timeout`, { timeout: 5000 }, async () => {
		const { app, state, requests, callbacks } = createUpload ("resolve");
		start (app, state);
		await callbacks.done;

		const finish = requests.posts.find ((post) => post.url.endsWith ("/finish"));
		assert.ok (finish, "finish request sent");
		assert.equal (finish.config?.timeout, 0);
		assert.equal (callbacks.complete, 1);
		assert.equal (callbacks.error, 0);
		assert.deepEqual (requests.events.map ((event) => event.eventName), ["onsuccess"]);
	});

	test (`${label} upload: a failed finish request is reported to the upload state`, { timeout: 5000 }, async () => {
		const { app, state, requests, callbacks } = createUpload ("reject");
		start (app, state);
		await callbacks.done;

		assert.equal (callbacks.error, 1);
		assert.equal (callbacks.complete, 0);
		assert.deepEqual (requests.events, []);
		assert.equal (state.getUploadID (), 0, "upload no longer active");
	});
}

// A finish request of an upload that a newer upload in the same widget has replaced (the user picked or
// dropped another file meanwhile) must not end the newer upload when it fails.
for (const [label, start] of [
	["image", (app, state) => app.performImageUpload (state, "onsuccess", "onfailure")],
	["build", (app, state) => app.performJobUpload (state, "onsuccess", "onfailure")],
]) {
	test (`${label} upload: a failed finish of a replaced upload leaves the newer upload alone`, { timeout: 5000 }, async (t) => {
		const { app, state, requests } = createUpload ("resolve");

		const failUpload = t.mock.method (AMCUpload.prototype, "failUpload");
		const pendingFinishes = [];
		app.axiosPostRequest = (url, data, config) => {
			requests.posts.push ({ url, data, config });
			if (url === "/upload/")
				return Promise.resolve ({ data: { streamuuid: STREAM_UUID } });
			if (url.endsWith ("/finish"))
				return new Promise ((resolve, reject) => pendingFinishes.push ({ resolve, reject }));
			return Promise.reject (new Error ("unexpected POST " + url));
		};

		start (app, state);
		await t.waitFor (() => assert.equal (pendingFinishes.length, 1, "first finish request pending"));

		state.setChosenFile (new File ([new Uint8Array (1024)], "second.mp4", { type: "video/mp4" }));
		const secondUploadID = state.generateUploadID ();
		const second = observeUpload (state);
		start (app, state);
		await t.waitFor (() => assert.equal (pendingFinishes.length, 2, "second finish request pending"));

		const failure = new Error ("checksum mismatch");
		pendingFinishes[0].reject (failure);
		// The replaced upload must process the rejection without touching the newer state.
		await t.waitFor (() => assert.equal (failUpload.mock.callCount (), 1));
		assert.equal (failUpload.mock.calls[0].arguments[0], failure);
		assert.equal (second.error, 0, "newer upload not failed");
		assert.equal (state.getUploadID (), secondUploadID, "newer upload still active");

		pendingFinishes[1].resolve ({ data: { contextuuid: CONTEXT_UUID } });
		await second.done;
		assert.equal (second.complete, 1);
		assert.equal (second.error, 0);
		assert.deepEqual (requests.events.map ((event) => event.eventName), ["onsuccess"]);
	});
}
