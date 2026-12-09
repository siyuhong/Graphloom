const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");
const { isNativeHost } = loadSource("src/taskpane/hosts/nativeBridge.js");

test("only the marked native WebView2 host enables document operations", (t) => {
  const previous = global.window;
  t.after(() => {
    global.window = previous;
  });
  global.window = undefined;
  assert.equal(isNativeHost(), false);
  global.window = { chrome: { webview: { postMessage() {} } } };
  assert.equal(isNativeHost(), false);
  global.window.__MERMAID_NATIVE__ = true;
  assert.equal(isNativeHost(), true);
  delete global.window.chrome;
  assert.equal(isNativeHost(), false);
});

function runtime(available, reply, calls) {
  return loadSource("src/taskpane/hosts/nativeRuntime.js", {
    "./nativeBridge": {
      NATIVE_PROTOCOL: 1,
      isNativeHost: () => available,
      nativeRequest: async (method) => {
        calls.push(method);
        return reply;
      },
    },
  });
}

test("browser preview never starts a document connection", async () => {
  const calls = [];
  await assert.rejects(runtime(false, null, calls).waitForNativeReady(), /Insert tab/);
  assert.deepEqual(calls, []);
});

test("Word, Excel and PowerPoint become ready after the native handshake", async () => {
  for (const host of ["Word", "Excel", "PowerPoint"]) {
    for (const formats of [["png"], ["png", "svg"]]) {
      const info = { protocol: 1, host, formats };
      const calls = [];
      assert.deepEqual(await runtime(true, info, calls).waitForNativeReady(), info);
      assert.deepEqual(calls, ["initialize"]);
    }
  }
});

test("incompatible native hosts cannot enable insertion", async () => {
  for (const info of [
    null,
    { protocol: 2, host: "Word", formats: ["png"] },
    { protocol: 1, host: "Outlook", formats: ["png"] },
    { protocol: 1, host: "Word" },
    { protocol: 1, host: "Word", formats: ["svg"] },
  ]) {
    await assert.rejects(runtime(true, info, []).waitForNativeReady(), /Unsupported/);
  }
});
