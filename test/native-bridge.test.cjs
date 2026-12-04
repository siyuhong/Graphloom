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
