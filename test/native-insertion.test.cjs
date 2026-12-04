const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");
const geometry = loadSource("src/taskpane/utils/diagramUtils.js");
const sizing = loadSource("src/taskpane/utils/diagramSizing.js", {
  "./diagramUtils": geometry,
});
const svg = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 120 60"></svg>';
const target = { token: "captured-document", provider: "native-com" };
const source = "flowchart TD\nA[中文😀] --> B";

function editor(request) {
  return loadSource("src/taskpane/taskpane.js", {
    "./hosts/nativeBridge": { nativeRequest: request },
    "./utils/diagramUtils": geometry,
    "./utils/diagramSizing": sizing,
    "./utils/svgSanitizer": { prepareSvgForRasterization: (value) => value },
  });
}

function canvas(t, fail = false) {
  const previous = {
    document: global.document,
    Image: global.Image,
    FileReader: global.FileReader,
  };
  t.after(() => Object.assign(global, previous));
  global.document = {
    createElement: () => ({
      getContext: () => ({ fillRect() {}, drawImage() {} }),
      toBlob: (callback) => callback(fail ? null : new Blob(["png"])),
    }),
  };
  global.Image = class {
    set src(value) {
      queueMicrotask(() => this.onload());
    }
  };
  global.FileReader = class {
    readAsDataURL() {
      this.result = "data:image/png;base64,cG5n";
      this.onload();
    }
  };
}

test("native insertion captures once and carries the same target through rendering", async (t) => {
  canvas(t);
  const calls = [];
  const selected = { id: "old-picture", code: source };
  const inserted = { id: "new-picture", code: source, provider: "native-com" };
  const pane = editor(async (method, params) => {
    calls.push({ method, params });
    if (method === "captureTarget") return target;
    if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
    if (method === "insertImage") return inserted;
  });
  assert.deepEqual(await pane.insertDiagram(svg, source, { expectedImage: selected }), inserted);
  assert.deepEqual(
    calls.map((call) => call.method),
    ["captureTarget", "getPageDimensions", "insertImage", "releaseTarget"]
  );
  assert.deepEqual(calls[0].params.expected, selected);
  for (const call of calls.slice(1)) assert.deepEqual(call.params.target, target);
  assert.equal(calls[2].params.code, source);
  assert.equal(calls[2].params.width / calls[2].params.height, 2);
});

test("failed rendering releases the native target without writing", async (t) => {
  canvas(t, true);
  const methods = [];
  const pane = editor(async (method) => {
    methods.push(method);
    if (method === "captureTarget") return target;
    if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
  });
  await assert.rejects(pane.insertDiagram(svg, source), /Canvas export/);
  assert.deepEqual(methods, ["captureTarget", "getPageDimensions", "releaseTarget"]);
});

test("an uncertain native write is not retried or masked by cleanup errors", async (t) => {
  canvas(t);
  const methods = [];
  const pane = editor(async (method) => {
    methods.push(method);
    if (method === "captureTarget") return target;
    if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
    if (method === "insertImage") throw new Error("Check the document before inserting again.");
    if (method === "releaseTarget") throw new Error("The pane has closed.");
  });
  await assert.rejects(pane.insertDiagram(svg, source), /Check the document/);
  assert.equal(methods.filter((method) => method === "insertImage").length, 1);
  assert.equal(methods.at(-1), "releaseTarget");
});

test("invalid input and unsupported formats never capture a document target", async () => {
  const calls = [];
  const pane = editor(async (method) => calls.push(method));
  await assert.rejects(pane.insertDiagram("", source), /Invalid SVG/);
  await assert.rejects(pane.insertDiagram(svg, source, { format: "svg" }), /PNG/);
  assert.deepEqual(calls, []);
});
