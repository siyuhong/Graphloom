#include <windows.h>
#include <WebView2.h>

int wmain() {
  LPWSTR version = nullptr;
  const auto hr = GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
  int comparison = -1;
  if (SUCCEEDED(hr) && version) CompareBrowserVersions(version, L"109.0.0.0", &comparison);
  CoTaskMemFree(version);
  return SUCCEEDED(hr) && comparison >= 0 ? 0 : 1;
}
