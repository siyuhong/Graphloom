const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");

function observe(t) {
  const previous = global.window;
  const previousDocument = global.document;
  const listeners = new Map();
  const requests = [];
  const images = [];
  let notification;
  let paused = false;
  global.document = {
    hidden: false,
    addEventListener: (name, callback) => listeners.set(name, callback),
    removeEventListener: (name) => listeners.delete(name),
  };
  global.window = {
    addEventListener: (name, callback) => listeners.set(name, callback),
    removeEventListener: (name) => listeners.delete(name),
    setInterval: () => assert.fail("Selection polling belongs to the native host"),
  };
  const { observeSelectedImage } = loadSource("src/taskpane/hosts/selectionObserver.js", {
    "./nativeBridge": {
      nativeRequest: (method) => {
        assert.equal(method, "getSelectedImage");
        return new Promise((resolve, reject) => requests.push({ resolve, reject }));
      },
      subscribeNativeSelection: (callback) => {
        notification = callback;
        return () => (notification = undefined);
      },
    },
  });
  const start = () =>
    observeSelectedImage(
      (image) => images.push(image),
      () => paused
    );
  let stop = start();
  t.after(() => {
    stop();
    global.window = previous;
    global.document = previousDocument;
  });
  return {
    images,
    requests,
    stop: () => stop(),
    restart: () => {
      stop();
      stop = start();
    },
    notify: (image) => notification?.(image),
    focus: () => listeners.get("focus")?.(),
    pause: (value) => (paused = value),
    hide: (value) => {
      global.document.hidden = value;
      listeners.get("visibilitychange")?.();
    },
    reply: async (index, image) => {
      requests[index].resolve(image);
      await Promise.resolve();
    },
  };
}

const picture = (id) => ({ id, code: `graph LR; ${id} --> End` });

test("a native selection updates the editor immediately without a second request", async (t) => {
  const o = observe(t);
  await o.reply(0, null);
  o.notify(picture("A"));
  o.notify(picture("B"));
  o.notify(null);
  assert.deepEqual(o.images, [null, picture("A"), picture("B"), null]);
  assert.equal(o.requests.length, 1);
});

test("an older request cannot overwrite a newer native selection or deselection", async (t) => {
  const o = observe(t);
  o.notify(picture("B"));
  await o.reply(0, picture("A"));
  assert.deepEqual(o.images, [picture("B")]);
  o.focus();
  o.notify(null);
  await o.reply(1, picture("B"));
  assert.deepEqual(o.images, [picture("B"), null]);
  o.focus();
  await o.reply(2, picture("C"));
  assert.deepEqual(o.images, [picture("B"), null, picture("C")]);
});

test("focus and visibility reads serialize and retry only the latest pending check", async (t) => {
  const o = observe(t);
  o.focus();
  o.hide(false);
  o.focus();
  assert.equal(o.requests.length, 1);
  await o.reply(0, picture("A"));
  assert.deepEqual(o.images, []);
  assert.equal(o.requests.length, 2);
  await o.reply(1, picture("B"));
  assert.deepEqual(o.images, [picture("B")]);
});

test("insertion restarts observation without replaying a stale selection", async (t) => {
  const o = observe(t);
  o.pause(true);
  o.notify(picture("A"));
  o.focus();
  assert.equal(o.requests.length, 1);
  o.pause(false);
  o.restart();
  await o.reply(0, picture("A"));
  assert.deepEqual(o.images, []);
  assert.equal(o.requests.length, 2);
  await o.reply(1, null);
  assert.deepEqual(o.images, [null]);
});

test("a failed read preserves the draft and a native recovery notification synchronizes it", async (t) => {
  const o = observe(t);
  o.requests[0].reject(new Error("Office is busy"));
  await Promise.resolve();
  assert.deepEqual(o.images, []);
  o.notify(picture("A"));
  assert.deepEqual(o.images, [picture("A")]);
  assert.equal(o.requests.length, 1);
});

test("unmount cancels subscriptions, focus checks and in-flight results", async (t) => {
  const o = observe(t);
  o.focus();
  o.stop();
  o.notify(picture("B"));
  o.focus();
  await o.reply(0, picture("A"));
  assert.equal(o.requests.length, 1);
  assert.deepEqual(o.images, []);
});

test("hidden panes stop reads and notifications, and refresh immediately on return", async (t) => {
  const o = observe(t);
  o.hide(true);
  o.notify(picture("hidden"));
  o.focus();
  await o.reply(0, picture("old"));
  assert.deepEqual(o.images, []);
  assert.equal(o.requests.length, 1);
  o.hide(false);
  assert.equal(o.requests.length, 2);
  await o.reply(1, picture("current"));
  assert.deepEqual(o.images, [picture("current")]);
});

test("external edits to the same picture arrive through native notifications", async (t) => {
  const o = observe(t);
  await o.reply(0, picture("A"));
  const edited = { ...picture("A"), code: "graph TD; Changed --> Source" };
  o.notify(edited);
  assert.deepEqual(o.images, [picture("A"), edited]);
  assert.equal(o.requests.length, 1);
});

test("a failed insertion can restart and reload the unchanged selected image", async (t) => {
  const o = observe(t);
  await o.reply(0, picture("A"));
  o.pause(true);
  o.notify(null);
  o.pause(false);
  o.restart();
  await o.reply(1, picture("A"));
  assert.deepEqual(o.images, [picture("A"), picture("A")]);
});
