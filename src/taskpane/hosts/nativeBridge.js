/* global window, setTimeout, clearTimeout */

export const NATIVE_PROTOCOL = 1;
const REQUEST_TIMEOUT_MS = 30000;
const METHODS = new Set([
  "initialize",
  "saveDraft",
  "getSelectedImage",
  "captureTarget",
  "getPageDimensions",
  "insertImage",
  "releaseTarget",
]);

export function isNativeHost() {
  return (
    typeof window !== "undefined" &&
    window.__MERMAID_NATIVE__ === true &&
    typeof window.chrome?.webview?.postMessage === "function"
  );
}

// A timeout never retries a write: Office may have committed it already.
export function createNativeBridge(webview, timeoutMs = REQUEST_TIMEOUT_MS) {
  const pending = new Map();
  const selectionListeners = new Set();
  let sequence = 0;
  let disposed = false;
  const receive = ({ data }) => {
    if (disposed || data?.protocol !== NATIVE_PROTOCOL) return;
    if (data.event === "selectionChanged") {
      const image = data.result;
      if (image !== null && (typeof image?.id !== "string" || typeof image?.code !== "string")) {
        return;
      }
      for (const listener of selectionListeners) listener(image);
      return;
    }
    if (typeof data.id !== "string") return;
    const request = pending.get(data.id);
    if (!request) return;
    pending.delete(data.id);
    clearTimeout(request.timer);
    if (data.ok === true) request.resolve(data.result);
    else request.reject(new Error(data.error?.message || "The Office operation failed."));
  };
  webview.addEventListener("message", receive);

  return {
    subscribeSelectionChanged(listener) {
      if (!disposed) selectionListeners.add(listener);
      return () => selectionListeners.delete(listener);
    },
    request(method, params = {}) {
      if (disposed) return Promise.reject(new Error("The native connection has closed."));
      if (!METHODS.has(method)) return Promise.reject(new Error("Unknown native operation."));
      const id = `native-${++sequence}`;
      return new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
          pending.delete(id);
          reject(
            new Error(
              method === "insertImage"
                ? "Office did not confirm the update. Check the document before inserting again."
                : "Office did not respond. Close any Office dialog and try again."
            )
          );
        }, timeoutMs);
        pending.set(id, { resolve, reject, timer });
        try {
          webview.postMessage({ protocol: NATIVE_PROTOCOL, id, method, params });
        } catch (error) {
          clearTimeout(timer);
          pending.delete(id);
          reject(error);
        }
      });
    },
    dispose() {
      disposed = true;
      webview.removeEventListener("message", receive);
      for (const request of pending.values()) {
        clearTimeout(request.timer);
        request.reject(new Error("The native connection has closed."));
      }
      pending.clear();
      selectionListeners.clear();
    },
  };
}

let bridge;
function getNativeBridge() {
  if (!bridge) {
    bridge = createNativeBridge(window.chrome.webview);
    window.addEventListener("pagehide", () => bridge?.dispose(), { once: true });
  }
  return bridge;
}

export function nativeRequest(method, params) {
  if (!isNativeHost()) return Promise.reject(new Error("Native Office is unavailable."));
  return getNativeBridge().request(method, params);
}

export function subscribeNativeSelection(listener) {
  if (!isNativeHost()) return () => {};
  return getNativeBridge().subscribeSelectionChanged(listener);
}
