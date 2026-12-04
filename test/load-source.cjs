const fs = require("node:fs");
const path = require("node:path");
const Module = require("node:module");
const babel = require("@babel/core");

module.exports = function loadSource(relativePath, imports = {}) {
  const filename = path.resolve(__dirname, "..", relativePath);
  const compiled = babel.transformSync(fs.readFileSync(filename, "utf8"), {
    filename,
    configFile: false,
    babelrc: false,
    presets: [["@babel/preset-env", { targets: { node: "current" } }]],
  });
  const loaded = new Module(filename, module);
  loaded.paths = Module._nodeModulePaths(path.dirname(filename));
  const defaultRequire = loaded.require.bind(loaded);
  loaded.require = (name) => (Object.hasOwn(imports, name) ? imports[name] : defaultRequire(name));
  loaded._compile(compiled.code, filename);
  return loaded.exports;
};
