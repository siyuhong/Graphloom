const test = require("node:test");
const assert = require("node:assert/strict");
const loadSource = require("./load-source.cjs");
const { reconcileSelectedImage } = loadSource("src/taskpane/hosts/imageSelection.js");

const image = (code, id = "picture-1") => ({ id, code });

test("repeated image notifications preserve the draft and its replacement baseline", () => {
  const original = image("graph TD\r\n A-->B");
  const loaded = reconcileSelectedImage(null, original, "draft");
  assert.equal(loaded.codeToLoad, "graph TD\n A-->B");
  const next = reconcileSelectedImage(loaded.loadedImage, original, "local changes");
  assert.equal(next.codeToLoad, undefined);
  assert.equal(next.conflict, null);
  assert.equal(next.activeImage.originalCode, original.code);
});

test("external source changes cannot advance the baseline of a dirty draft", () => {
  const original = image("graph TD\n A-->Original");
  const external = image("graph TD\n A-->External");
  const result = reconcileSelectedImage(original, external, "graph TD\n A-->Draft");
  assert.equal(result.codeToLoad, undefined);
  assert.equal(result.activeImage.originalCode, original.code);
  assert.deepEqual(result.conflict, external);
  const repeated = reconcileSelectedImage(result.loadedImage, external, "another local edit");
  assert.equal(repeated.activeImage.originalCode, original.code);
  assert.deepEqual(repeated.conflict, external);
});

test("clean drafts synchronize external edits while preserving exact metadata for writes", () => {
  const original = image("graph TD\r\n A-->Original");
  const external = image("graph TD\r\n A-->External");
  const result = reconcileSelectedImage(original, external, "graph TD\n A-->Original");
  assert.equal(result.codeToLoad, "graph TD\n A-->External");
  assert.equal(result.activeImage.originalCode, external.code);
  assert.equal(result.conflict, null);
});

test("reloading, resolving a conflict, and switching pictures establish the correct baseline", () => {
  const original = image("old");
  const external = image("external");
  for (const result of [
    reconcileSelectedImage(null, external, "draft"),
    reconcileSelectedImage(original, external, "external"),
    reconcileSelectedImage(original, image("external", "picture-2"), "draft"),
  ]) {
    assert.equal(result.codeToLoad, "external");
    assert.equal(result.activeImage.originalCode, "external");
    assert.equal(result.conflict, null);
  }
  const undone = reconcileSelectedImage(original, original, "draft");
  assert.equal(undone.codeToLoad, undefined);
  assert.equal(undone.conflict, null);
});
