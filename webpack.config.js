/* global module, require, __dirname */

const path = require("node:path");
const HtmlWebpackPlugin = require("html-webpack-plugin");

module.exports = (env = {}, options = {}) => {
  const dev = options.mode === "development";
  return {
    devtool: dev ? "source-map" : false,
    entry: {
      react: ["react", "react-dom"],
      taskpane: {
        import: ["./src/taskpane/index.jsx"],
        dependOn: "react",
      },
    },
    output: {
      path: path.resolve(__dirname, "native/artifacts/web"),
      clean: true,
      filename: "[name].[contenthash:8].js",
      chunkFilename: "[id].[contenthash:8].js",
    },
    resolve: {
      extensions: [".js", ".jsx", ".html"],
      alias: {
        "@codemirror/state": require.resolve("@codemirror/state"),
        "@codemirror/view": require.resolve("@codemirror/view"),
        "@codemirror/language": require.resolve("@codemirror/language"),
        "@codemirror/autocomplete": require.resolve("@codemirror/autocomplete"),
      },
    },
    module: {
      rules: [
        { test: /\.jsx?$/, use: "babel-loader", exclude: /node_modules/ },
        { test: /\.html$/, use: "html-loader", exclude: /node_modules/ },
        {
          test: /\.(png|jpg|jpeg|ttf|woff|woff2|gif|ico)$/,
          type: "asset/resource",
          generator: { filename: "assets/[name][ext][query]" },
        },
      ],
    },
    plugins: [
      new HtmlWebpackPlugin({
        filename: "index.html",
        template: "./src/native/native.html",
        chunks: ["taskpane", "react"],
      }),
    ],
    // A local preview of the editor. Document operations require the COM host.
    devServer: {
      host: "127.0.0.1",
      port: 3000,
      hot: false,
      liveReload: false,
      client: false,
      headers: { "Cache-Control": "no-store" },
    },
  };
};
