/* global window */

const DARK_COLOR_SCHEME = "(prefers-color-scheme: dark)";

export function isSystemDark() {
  return typeof window !== "undefined" && !!window.matchMedia?.(DARK_COLOR_SCHEME).matches;
}

export function subscribeSystemThemeChange(handler) {
  const media = typeof window !== "undefined" && window.matchMedia?.(DARK_COLOR_SCHEME);
  if (!media) return () => {};
  media.addEventListener("change", handler);
  return () => media.removeEventListener("change", handler);
}
