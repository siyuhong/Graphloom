const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");

function deferred() {
  let resolve;
  const promise = new Promise((done) => (resolve = done));
  return { promise, resolve };
}

function renderer(overrides = {}) {
  const parsed = [];
  const rendered = [];
  const mermaid = {
    registerExternalDiagrams: async () => {},
    initialize() {},
    detectType: () => "flowchart",
    parse: async (code) => parsed.push(code),
    render: async (id) => {
      rendered.push(id);
      return { svg: '<svg xmlns="http://www.w3.org/2000/svg"></svg>' };
    },
    ...overrides,
  };
  return {
    parsed,
    rendered,
    ...loadSource("src/taskpane/utils/mermaidRenderer.js", {
      mermaid: { __esModule: true, default: mermaid },
      "@mermaid-js/mermaid-zenuml": { __esModule: true, default: {} },
      "./diagramUtils": {
        normalizeSvgSize: (svg) => ({ svg, geometry: { width: 120, height: 60 } }),
      },
      "./svgSanitizer": { stripForeignObjects: (svg) => ({ svg, replaced: 0, failed: false }) },
      "./wordSvgStyles": { normalizeWordSvgStyles: (svg) => svg },
    }),
  };
}

test("queued previews skip obsolete parsing and rendering without superseding exports", async () => {
  const entered = deferred();
  const release = deferred();
  const calls = [];
  const r = renderer({
    render: async (id) => {
      calls.push(id);
      if (id === "running") {
        entered.resolve();
        await release.promise;
      }
      return { svg: "<svg></svg>" };
    },
  });
  const first = r.renderMermaidSvg("running", "running", {}, { preview: true });
  await entered.promise;
  const results = Promise.allSettled([
    first,
    r.renderMermaidSvg("old-preview", "obsolete", {}, { preview: true }),
    r.renderMermaidSvg("export", "export", {}),
    r.renderMermaidSvg("latest-preview", "latest", {}, { preview: true }),
  ]);
  release.resolve();
  const settled = await results;
  assert.deepEqual(calls, ["running", "export", "latest-preview"]);
  assert.equal(
    r.parsed.some((code) => code.startsWith("obsolete")),
    false
  );
  assert.equal(settled[0].reason.name, "AbortError");
  assert.equal(settled[1].reason.name, "AbortError");
  assert.equal(settled[2].status, "fulfilled");
  assert.equal(settled[3].status, "fulfilled");
});

test("aborting during parsing prevents obsolete rendering and leaves the queue usable", async () => {
  const entered = deferred();
  const release = deferred();
  const r = renderer({
    parse: async (code) => {
      if (code.startsWith("old")) {
        entered.resolve();
        await release.promise;
      }
    },
  });
  const controller = new AbortController();
  const old = r.renderMermaidSvg("old", "old", {}, { signal: controller.signal });
  const rejected = assert.rejects(old, { name: "AbortError" });
  await entered.promise;
  controller.abort();
  release.resolve();
  await rejected;
  await r.renderMermaidSvg("new", "new", {});
  assert.deepEqual(r.rendered, ["new"]);
});

test("stale validation is skipped and parser failures cannot poison later previews", async () => {
  const calls = [];
  const r = renderer({
    parse: async (code) => {
      calls.push(code);
      if (code === "invalid") throw new Error("syntax error");
    },
  });
  const results = await Promise.allSettled([
    r.validateMermaidCode("obsolete", { latest: true }),
    r.validateMermaidCode("invalid", { latest: true }),
    r.renderMermaidSvg("valid", "valid", {}),
  ]);
  assert.equal(results[0].reason.name, "AbortError");
  assert.match(results[1].reason.message, /syntax error/);
  assert.equal(results[2].status, "fulfilled");
  assert.equal(calls.includes("obsolete"), false);
  assert.deepEqual(r.rendered, ["valid"]);
});

test("unmounted previews never initialize Mermaid or render even without a replacement", async () => {
  let initialized = false;
  const r = renderer({ initialize: () => (initialized = true) });
  const controller = new AbortController();
  const result = r.renderMermaidSvg("closed", "closed", {}, { signal: controller.signal });
  controller.abort();
  await assert.rejects(result, { name: "AbortError" });
  assert.equal(initialized, false);
  assert.deepEqual(r.parsed, []);
  assert.deepEqual(r.rendered, []);
});
