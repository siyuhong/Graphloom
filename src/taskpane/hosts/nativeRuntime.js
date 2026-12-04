import { isNativeHost, nativeRequest, NATIVE_PROTOCOL } from "./nativeBridge";

export async function waitForNativeReady() {
  if (!isNativeHost()) {
    throw new Error("Open Mermaid Editor from the Insert tab in Word, Excel or PowerPoint.");
  }
  const info = await nativeRequest("initialize");
  if (
    info?.protocol !== NATIVE_PROTOCOL ||
    !["Word", "Excel", "PowerPoint"].includes(info?.host) ||
    !Array.isArray(info?.formats) ||
    !info.formats.includes("png")
  ) {
    throw new Error("Unsupported native Office host or protocol. Reinstall Mermaid Office.");
  }
  return info;
}
