const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");
const { createNativeBridge } = loadSource("src/taskpane/hosts/nativeBridge.js");

function connection(timeout = 1000) {
  let listener;
  const sent = [];
  const bridge = createNativeBridge(
    {
      addEventListener: (_, handler) => (listener = handler),
      removeEventListener: () => (listener = undefined),
      postMessage: (message) => sent.push(message),
    },
    timeout
  );
  return {
    bridge,
    sent,
    notify: (result, extra = {}) =>
      listener?.({ data: { protocol: 1, event: "selectionChanged", result, ...extra } }),
    reply: (index, result) =>
      listener?.({ data: { protocol: 1, id: sent[index].id, ok: true, result } }),
    fail: (index) =>
      listener?.({
        data: { protocol: 1, id: sent[index].id, ok: false, error: { message: "closed" } },
      }),
  };
}
test("correlates out-of-order replies without mixing documents", async () => {
  const c = connection();
  const a = c.bridge.request("captureTarget", { expected: null });
  const b = c.bridge.request("getSelectedImage");
  c.reply(1, { id: "picture-b" });
  c.reply(0, { token: "target-a" });
  assert.deepEqual(await a, { token: "target-a" });
  assert.deepEqual(await b, { id: "picture-b" });
  c.bridge.dispose();
});
test("a timed-out write is never resent", async () => {
  const c = connection(10);
  await assert.rejects(c.bridge.request("insertImage"), /Check the document/);
  c.reply(0, { id: "already-committed" });
  assert.equal(c.sent.length, 1);
  c.bridge.dispose();
});
test("host errors and pane disposal reject outstanding requests", async () => {
  const c = connection();
  const failure = assert.rejects(c.bridge.request("captureTarget"), /closed/);
  c.fail(0);
  await failure;
  const disposed = assert.rejects(c.bridge.request("getSelectedImage"), /closed/);
  c.bridge.dispose();
  await disposed;
  await assert.rejects(c.bridge.request("initialize"), /closed/);
});
test("does not expose arbitrary automation methods", async () => {
  const c = connection();
  await assert.rejects(c.bridge.request("executeCom"), /Unknown/);
  assert.equal(c.sent.length, 0);
  c.bridge.dispose();
});

test("selection notifications arrive without polling or consuming a pending reply", async () => {
  const c = connection();
  const images = [];
  c.bridge.subscribeSelectionChanged((image) => images.push(image));
  const request = c.bridge.request("getSelectedImage");
  const image = { id: "picture-b", code: "graph LR; B --> C" };
  c.notify(image);
  c.notify(null);
  assert.deepEqual(images, [image, null]);
  assert.equal(c.sent.length, 1);
  c.reply(0, { id: "picture-a" });
  assert.deepEqual(await request, { id: "picture-a" });
  c.bridge.dispose();
});

test("selection subscriptions validate messages and stop after unsubscribe or disposal", () => {
  const c = connection();
  const images = [];
  const unsubscribe = c.bridge.subscribeSelectionChanged((image) => images.push(image));
  c.notify(undefined);
  c.notify({ id: "picture", code: 42 });
  c.notify(null, { protocol: 2 });
  c.notify(null, { event: "unrelated" });
  assert.deepEqual(images, []);
  c.notify(null);
  unsubscribe();
  c.notify(null);
  assert.deepEqual(images, [null]);
  c.bridge.subscribeSelectionChanged((image) => images.push(image));
  c.bridge.dispose();
  c.notify(null);
  assert.deepEqual(images, [null]);
});
