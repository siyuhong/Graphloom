#include "BrowserControl.h"
#include <wrl.h>
#include <shlobj.h>
#include <filesystem>

namespace mermaid {
using Microsoft::WRL::Callback;
std::wstring ModuleDirectory() {
  wchar_t path[32768]{};
  const auto length = GetModuleFileNameW(gModuleInstance, path, 32768);
  if (!length || length >= 32768) throw std::runtime_error("Could not locate the add-in files.");
  return std::filesystem::path(path).parent_path().wstring();
}
HRESULT BrowserControl::OnDraw(ATL_DRAWINFO& info) {
  RECT rect = *reinterpret_cast<const RECT*>(info.prcBounds);
  FillRect(info.hdcDraw, &rect, GetSysColorBrush(COLOR_WINDOW));
  InflateRect(&rect, -16, -16);
  SetTextColor(info.hdcDraw, GetSysColor(COLOR_WINDOWTEXT));
  SetBkMode(info.hdcDraw, TRANSPARENT);
  DrawTextW(info.hdcDraw, error_.c_str(), -1, &rect, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
  return S_OK;
}
void BrowserControl::ShowError(const std::string& error) {
  error_ = Wide(error);
  if (m_hWnd) InvalidateRect(nullptr, TRUE);
}
LRESULT BrowserControl::OnCreate(UINT, WPARAM, LPARAM, BOOL&) { Start(); return 0; }
LRESULT BrowserControl::OnDestroy(UINT, WPARAM, LPARAM, BOOL&) { Shutdown(); return 0; }
LRESULT BrowserControl::OnResize(UINT, WPARAM, LPARAM, BOOL&) {
  if (controller_) { RECT bounds{}; GetClientRect(&bounds); controller_->put_Bounds(bounds); }
  return 0;
}
LRESULT BrowserControl::OnFocus(UINT, WPARAM, LPARAM, BOOL&) {
  if (controller_) controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  return 0;
}
HRESULT BrowserControl::Bind(IDispatch* application, IDispatch* window) {
  try {
    if (disposed_) return E_UNEXPECTED;
    host_ = std::make_unique<OfficeHost>(application, window);
    Start();
    return S_OK;
  } catch (const std::exception& error) { ShowError(error.what()); return E_FAIL; }
}
void BrowserControl::Start() {
  if (started_ || disposed_ || !m_hWnd || !host_) return;
  started_ = true;
  try {
    const auto web = std::filesystem::path(ModuleDirectory()).parent_path() / L"web";
    if (!std::filesystem::is_regular_file(web / L"index.html"))
      throw std::runtime_error("The editor files are missing. Run the Mermaid Office installer to repair the installation.");
    PWSTR local = nullptr;
    Check(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local), "Could not locate the user profile");
    std::filesystem::path profile(local);
    CoTaskMemFree(local);
    profile /= L"MermaidOffice";
    profile /= L"WebView2";
    std::filesystem::create_directories(profile);
    // Keep the COM control (and DLL) alive until the asynchronous callbacks finish.
    CComPtr<BrowserControl> self(this);
    const auto hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [self](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
          if (self->disposed_) return S_OK;
          if (FAILED(result) || !environment) {
            self->ShowError("Microsoft Edge WebView2 Runtime could not start. Run the Mermaid Office installer to repair it.");
            return S_OK;
          }
          const auto hr = environment->CreateCoreWebView2Controller(self->m_hWnd,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
              [self](HRESULT status, ICoreWebView2Controller* controller) -> HRESULT {
                if (self->disposed_) { if (controller) controller->Close(); return S_OK; }
                try {
                  Check(status, "Could not open the Mermaid editor");
                  if (!controller) throw std::runtime_error("The editor window could not be created.");
                  self->controller_ = controller;
                  Check(controller->get_CoreWebView2(&self->webview_), "Could not connect to the editor");
                  self->Configure();
                } catch (const std::exception& error) { self->ShowError(error.what()); }
                return S_OK;
              }).Get());
          if (FAILED(hr)) self->ShowError("The editor window could not be created. Reopen the task pane.");
          return S_OK;
        }).Get());
    Check(hr, "WebView2 Runtime is missing. Run the Mermaid Office installer to install it");
  } catch (const std::exception& error) { ShowError(error.what()); }
}
void BrowserControl::Configure() {
  const auto web = std::filesystem::path(ModuleDirectory()).parent_path() / L"web";
  CComQIPtr<ICoreWebView2_3> content(webview_);
  if (!content) throw std::runtime_error("Please update Microsoft Edge WebView2 Runtime.");
  Check(content->SetVirtualHostNameToFolderMapping(L"mermaid.office.local", web.c_str(),
    COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS), "Could not load the local editor");
  CComPtr<ICoreWebView2Settings> settings;
  Check(webview_->get_Settings(&settings), "Could not configure the editor");
  settings->put_AreDefaultContextMenusEnabled(FALSE);
  settings->put_AreDevToolsEnabled(FALSE);
  settings->put_IsStatusBarEnabled(FALSE);
  settings->put_AreHostObjectsAllowed(FALSE);
  settings->put_IsWebMessageEnabled(TRUE);
  Check(webview_->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
    [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
      LPWSTR uri = nullptr;
      if (SUCCEEDED(args->get_Uri(&uri))) {
        args->put_Cancel(!uri || !IsTrustedPage(uri));
        CoTaskMemFree(uri);
      } else args->put_Cancel(TRUE);
      return S_OK;
    }).Get(), &navigationToken_), "Could not restrict editor navigation");
  webview_->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
    [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
      args->put_Cancel(TRUE); return S_OK;
    }).Get(), &frameToken_);
  webview_->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
    [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
      args->put_Handled(TRUE); return S_OK;
    }).Get(), &popupToken_);
  webview_->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
    [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
      args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY); return S_OK;
    }).Get(), &permissionToken_);
  CComPtr<BrowserControl> self(this);
  Check(webview_->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
    [self](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
      if (self->disposed_ || !self->host_) return S_OK;
      LPWSTR source = nullptr;
      if (FAILED(args->get_Source(&source))) return S_OK;
      const bool trusted = source && IsTrustedPage(source);
      CoTaskMemFree(source);
      if (!trusted) return S_OK;
      Json reply = {{"protocol", 1}, {"id", ""}, {"ok", false}};
      try {
        LPWSTR message = nullptr;
        Check(args->get_WebMessageAsJson(&message), "Invalid editor message");
        std::wstring raw = message ? message : L"";
        CoTaskMemFree(message);
        auto request = ParseRequest(Utf8(raw));
        reply["id"] = request["id"];
        reply["result"] = self->host_->Handle(request["method"], request["params"]);
        reply["ok"] = true;
      } catch (const std::exception& error) { reply["error"] = {{"message", error.what()}}; }
      if (self->webview_ && !self->disposed_) self->webview_->PostWebMessageAsJson(Wide(reply.dump()).c_str());
      return S_OK;
    }).Get(), &messageToken_), "Could not connect editor messages");
  // Only our own WebView2 control may enable native document operations.
  Check(webview_->AddScriptToExecuteOnDocumentCreated(
    L"Object.defineProperty(window,'__MERMAID_NATIVE__',{value:true,writable:false});", 
    Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
      [self](HRESULT hr, LPCWSTR) -> HRESULT {
        if (!self->disposed_ && self->webview_) {
          if (FAILED(hr)) self->ShowError("Could not initialize the editor connection.");
          else self->webview_->Navigate(L"https://mermaid.office.local/index.html");
        }
        return S_OK;
      }).Get()), "Could not initialize the editor");
  RECT bounds{};
  GetClientRect(&bounds);
  controller_->put_Bounds(bounds);
  controller_->put_IsVisible(TRUE);
}
HRESULT BrowserControl::Shutdown() {
  if (disposed_) return S_OK;
  disposed_ = true;
  if (webview_) {
    webview_->remove_WebMessageReceived(messageToken_);
    webview_->remove_NavigationStarting(navigationToken_);
    webview_->remove_FrameNavigationStarting(frameToken_);
    webview_->remove_NewWindowRequested(popupToken_);
    webview_->remove_PermissionRequested(permissionToken_);
  }
  if (controller_) controller_->Close();
  webview_.Release();
  controller_.Release();
  host_.reset();
  return S_OK;
}
} // namespace mermaid
