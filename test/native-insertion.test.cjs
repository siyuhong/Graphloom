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

function editor(request, prepareSvgForExport = (value) => value) {
  return loadSource("src/taskpane/taskpane.js", {
    "./hosts/nativeBridge": { nativeRequest: request },
    "./utils/diagramUtils": geometry,
    "./utils/diagramSizing": sizing,
    "./utils/svgSanitizer": { prepareSvgForExport },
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
  assert.equal(calls[2].params.format, "png");
  assert.equal(calls[2].params.pngBase64, "cG5n");
  assert.equal(calls[2].params.svg, undefined);
  assert.equal(calls[2].params.width / calls[2].params.height, 2);
});

test("SVG insertion preserves vectors and Unicode without creating a canvas", async (t) => {
  const previous = global.document;
  t.after(() => {
    global.document = previous;
  });
  global.document = {
    createElement() {
      throw new Error("SVG must not use a canvas");
    },
  };
  const vector = svg.replace("</svg>", "<text>中文😀</text></svg>");
  const calls = [];
  const selected = { id: "old-picture", code: source };
  const inserted = { id: "new-picture", code: source, provider: "native-com" };
  const pane = editor(
    async (method, params) => {
      calls.push({ method, params });
      if (method === "captureTarget") return target;
      if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
      if (method === "insertImage") return inserted;
    },
    (value, size) => {
      assert.equal(value, vector);
      assert.deepEqual(size, { width: 120, height: 60 });
      return value.replace("<svg ", '<svg width="120" height="60" ');
    }
  );
  assert.deepEqual(
    await pane.insertDiagram(vector, source, {
      format: "svg",
      scale: 2,
      expectedImage: selected,
    }),
    inserted
  );
  assert.deepEqual(
    calls.map(({ method }) => method),
    ["captureTarget", "getPageDimensions", "insertImage", "releaseTarget"]
  );
  assert.deepEqual(calls[0].params.expected, selected);
  for (const call of calls.slice(1)) assert.deepEqual(call.params.target, target);
  const image = calls[2].params;
  assert.equal(image.format, "svg");
  assert.equal(image.code, source);
  assert.match(image.svg, /<text>中文😀<\/text>/);
  assert.match(image.svg, /width="120" height="60"/);
  assert.equal(image.pngBase64, undefined);
  assert.equal(image.width, 180);
  assert.equal(image.height, 90);
});

test("invalid SVG XML releases the captured target without inserting", async () => {
  const methods = [];
  const pane = editor(
    async (method) => {
      methods.push(method);
      if (method === "captureTarget") return target;
      if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
    },
    () => {
      throw new Error("Invalid SVG XML");
    }
  );
  await assert.rejects(pane.insertDiagram(svg, source, { format: "svg" }), /Invalid SVG XML/);
  assert.deepEqual(methods, ["captureTarget", "getPageDimensions", "releaseTarget"]);
});

test("a failed SVG write is not retried as PNG and releases its target", async () => {
  const methods = [];
  const pane = editor(async (method) => {
    methods.push(method);
    if (method === "captureTarget") return target;
    if (method === "getPageDimensions") return sizing.DEFAULT_PAGE_DIMENSIONS;
    if (method === "insertImage") throw new Error("Office could not insert the SVG.");
  });
  await assert.rejects(
    pane.insertDiagram(svg, source, { format: "svg" }),
    /could not insert the SVG/
  );
  assert.deepEqual(methods, ["captureTarget", "getPageDimensions", "insertImage", "releaseTarget"]);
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
  await assert.rejects(
    pane.insertDiagram(svg, source, { format: "jpeg" }),
    /Unsupported image format/
  );
  await assert.rejects(pane.insertDiagram(svg, source, { format: "" }), /Unsupported image format/);
  assert.deepEqual(calls, []);
});
