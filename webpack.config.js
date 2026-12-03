/* global module, process, require */

const { URL } = require("node:url");
const devCerts = require("office-addin-dev-certs");
const CopyWebpackPlugin = require("copy-webpack-plugin");
const HtmlWebpackPlugin = require("html-webpack-plugin");

const urlDev = "https://localhost:3000/";
// Keep the published identity stable; local debugging uses the ID in manifest.xml.
const productionAddinId = "02f3a67a-a958-43e1-8b70-f75f88aae4fb";

function getProductionUrl() {
  const value = process.env.ADDIN_BASE_URL;
  if (!value) {
    throw new Error("Set ADDIN_BASE_URL to your HTTPS site URL before running npm run build.");
  }

  const url = new URL(value);
  if (
    url.protocol !== "https:" ||
    url.username ||
    url.password ||
    url.search ||
    url.hash ||
    ["localhost", "127.0.0.1", "[::1]", "www.contoso.com", "contoso.com"].includes(url.hostname)
  ) {
    throw new Error(
      "ADDIN_BASE_URL must be a deployed HTTPS URL without credentials, query, or hash."
    );
  }

  url.pathname = `${url.pathname.replace(/\/+$/, "")}/`;
  return url;
}

async function getHttpsOptions() {
  const httpsOptions = await devCerts.getHttpsServerOptions();
  return { ca: httpsOptions.ca, key: httpsOptions.key, cert: httpsOptions.cert };
}

module.exports = async (env = {}, options = {}) => {
  const dev = options.mode === "development";
  const productionUrl = dev ? null : getProductionUrl();
  const config = {
    devtool: dev ? "source-map" : false,
    entry: {
      react: ["react", "react-dom"],
      taskpane: {
        import: ["./src/taskpane/index.jsx", "./src/taskpane/taskpane.html"],
        dependOn: "react",
      },
      commands: "./src/commands/commands.js",
    },
    output: {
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
        {
          test: /\.jsx?$/,
          use: {
            loader: "babel-loader",
          },
          exclude: /node_modules/,
        },
        {
          test: /\.html$/,
          exclude: /node_modules/,
          use: "html-loader",
        },
        {
          test: /\.(png|jpg|jpeg|ttf|woff|woff2|gif|ico)$/,
          type: "asset/resource",
          generator: {
            filename: "assets/[name][ext][query]",
          },
        },
      ],
    },
    plugins: [
      new HtmlWebpackPlugin({
        filename: "taskpane.html",
        template: "./src/taskpane/taskpane.html",
        chunks: ["taskpane", "react"],
      }),
      new CopyWebpackPlugin({
        patterns: [
          {
            from: "assets/*",
            to: "assets/[name][ext][query]",
          },
          {
            from: "public",
            to: ".",
          },
          {
            from: "manifest*.xml",
            to: "[name]" + "[ext]",
            transform(content) {
              if (dev) {
                return content;
              } else {
                return content
                  .toString()
                  .replace(/<Id>[^<]+<\/Id>/, `<Id>${productionAddinId}</Id>`)
                  .replaceAll("Mermaid Editor (Dev)", "Mermaid Editor")
                  .split(urlDev)
                  .join(productionUrl.href.replace(/&/g, "&amp;"))
                  .replace(
                    `<AppDomain>${new URL(urlDev).origin}</AppDomain>`,
                    `<AppDomain>${productionUrl.origin}</AppDomain>`
                  );
              }
            },
          },
        ],
      }),
      new HtmlWebpackPlugin({
        filename: "commands.html",
        template: "./src/commands/commands.html",
        chunks: ["commands"],
      }),
    ],
    devServer: {
      hot: true,
      headers: (req) => {
        const headers = { "Access-Control-Allow-Origin": "*" };
        // Office must be able to cache manifest icons to display them in the ribbon.
        const pathname = new URL(req.url, urlDev).pathname;
        if (!/^\/assets\/icon-\d+\.png$/.test(pathname)) {
          headers["Cache-Control"] = "no-store";
        }
        return headers;
      },
      server: {
        type: "https",
        options: env.WEBPACK_SERVE ? await getHttpsOptions() : undefined,
      },
      port: process.env.npm_package_config_dev_server_port || 3000,
    },
  };

  return config;
};
