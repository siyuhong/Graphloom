/* global window, document */

import { nativeRequest, subscribeNativeSelection } from "./nativeBridge";

// The native layer owns event handling, polling and retries for every host.
// Read on startup and pane re-entry to recover notifications missed while hidden.
export function observeSelectedImage(onChange, isPaused = () => false) {
  let disposed = false;
  let inProgress = false;
  let pending = false;
  let revision = 0;
  const page = typeof document === "undefined" ? null : document;
  const unavailable = () => isPaused() || page?.hidden;

  const check = async () => {
    if (disposed || unavailable()) return;
    if (inProgress) {
      pending = true;
      return;
    }
    inProgress = true;
    pending = false;
    const startedAtRevision = revision;
    try {
      const image = await nativeRequest("getSelectedImage");
      // A notification supersedes an older in-flight read. Never put the previous
      // picture's source back into the editor when switching images quickly.
      if (!disposed && !pending && !unavailable() && startedAtRevision === revision) {
        onChange(image);
      }
    } catch {
      // Busy dialogs and inactive windows must not discard the current draft.
    } finally {
      inProgress = false;
      if (!disposed && pending) check();
    }
  };

  const unsubscribe = subscribeNativeSelection((image) => {
    revision += 1;
    if (!disposed && !unavailable()) onChange(image);
  });
  const visibilityChanged = () => {
    revision += 1;
    if (!page.hidden) check();
  };
  window.addEventListener("focus", check);
  page?.addEventListener("visibilitychange", visibilityChanged);
  check();

  return () => {
    disposed = true;
    unsubscribe();
    window.removeEventListener("focus", check);
    page?.removeEventListener("visibilitychange", visibilityChanged);
  };
}
