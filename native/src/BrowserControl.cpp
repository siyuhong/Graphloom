#include "BrowserControl.h"
#include <wrl.h>
#include <shlobj.h>
#include <filesystem>

namespace mermaid {
using Microsoft::WRL::Callback;
// A distinctive timer id: ATL's own timers use small ids.
constexpr UINT_PTR kSelectionTimer = 0x4D45;
constexpr UINT_PTR kSelectionDebounceTimer = 0x4D46;
constexpr UINT kSelectionIntervalMs = 200;
constexpr UINT kSelectionFallbackMs = 1500;
constexpr UINT kSelectionDebounceMs = 80;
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
  failed_ = true;
  error_ = Wide(error + "\n\nClick here to retry, or reopen Graphloom from the Insert tab.");
  if (controller_) controller_->put_IsVisible(FALSE);
  if (m_hWnd) InvalidateRect(nullptr, TRUE);
}
bool BrowserControl::IsEditorFocused() const {
  const auto focus = ::GetFocus();
  return focus && (focus == m_hWnd || ::IsChild(m_hWnd, focus));
}
LRESULT BrowserControl::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
  selectionEvents_.SetWindow(m_hWnd);
  UpdateSelectionTimer(IsWindowVisible());
  Start(); return 0;
}
LRESULT BrowserControl::OnDestroy(UINT, WPARAM, LPARAM, BOOL&) {
  KillTimer(kSelectionTimer);
  KillTimer(kSelectionDebounceTimer);
  Shutdown(); return 0;
}
LRESULT BrowserControl::OnResize(UINT, WPARAM, LPARAM, BOOL&) {
  if (controller_) { RECT bounds{}; GetClientRect(&bounds); controller_->put_Bounds(bounds); }
  return 0;
}
void BrowserControl::UpdateSelectionTimer(bool visible) {
  if (!m_hWnd) return;
  KillTimer(kSelectionTimer);
  if (!disposed_ && host_ && visible) {
    const auto interval = selectionEvents_.IsConnected() ? kSelectionFallbackMs : kSelectionIntervalMs;
    SetTimer(kSelectionTimer, interval, nullptr);
  }
}
LRESULT BrowserControl::OnShow(UINT, WPARAM visible, LPARAM, BOOL& handled) {
  if (controller_) controller_->put_IsVisible(visible != FALSE && !failed_);
  UpdateSelectionTimer(visible != FALSE);
  if (visible) RefreshSelection(true);
  handled = FALSE;
  return 0;
}
LRESULT BrowserControl::OnRetry(UINT, WPARAM, LPARAM, BOOL&) {
  if (failed_) EnsureReady();
  return 0;
}
HRESULT BrowserControl::EnsureReady() {
  if (disposed_) return E_UNEXPECTED;
  if (failed_) {
    CloseBrowser();
    started_ = false;
    failed_ = false;
    error_ = L"Opening Graphloom...";
    if (m_hWnd) InvalidateRect(nullptr, TRUE);
  }
  Start();
  return S_OK;
}
LRESULT BrowserControl::OnTimer(UINT, WPARAM id, LPARAM, BOOL& handled) {
  if (id == kSelectionDebounceTimer) {
    handled = TRUE;
    KillTimer(kSelectionDebounceTimer);
    RefreshSelection();
    return 0;
  }
  if (id != kSelectionTimer) { handled = FALSE; return 0; }
  handled = TRUE;
  // Word refocuses its document window while answering object-model calls, so the selection
  // snapshot is refreshed only while the document owns the keyboard focus.
  RefreshSelection();
  return 0;
}
LRESULT BrowserControl::OnSelectionChanged(UINT, WPARAM, LPARAM, BOOL&) {
  selectionEvents_.Acknowledge();
  // CommandBars.OnUpdate is noisy and can fire before Excel finishes changing
  // its selection. Coalesce it briefly so RefreshSelection sees the final state.
  if (host_ && host_->Name() == "Excel" && m_hWnd &&
      SetTimer(kSelectionDebounceTimer, kSelectionDebounceMs, nullptr)) return 0;
  RefreshSelection();
  return 0;
}
void BrowserControl::RefreshSelection(bool synchronize) {
  selectionSyncPending_ = selectionSyncPending_ || synchronize;
  if (disposed_ || failed_ || !host_ || !webview_ || !IsWindowVisible()) return;
  // Only Word needs the focus guard; Excel and PowerPoint can also detect
  // external source edits while the pane owns the keyboard.
  if (host_->Name() == "Word" && IsEditorFocused()) return;
  // Avoid any Office object-model calls for background document windows.
  if (documentWindow_ && ::GetAncestor(::GetForegroundWindow(), GA_ROOT) !=
      ::GetAncestor(documentWindow_, GA_ROOT)) return;
  try {
    const auto selection = host_->RefreshSelection(selectionSyncPending_);
    if (selection) {
      const Json event = {{"protocol", 1}, {"event", "selectionChanged"}, {"result", *selection}};
      selectionSyncPending_ = FAILED(webview_->PostWebMessageAsJson(Wide(event.dump()).c_str()));
    }
  } catch (...) {
    // Retry delivery on the native timer, even if the snapshot is unchanged.
    selectionSyncPending_ = true;
  }
}
void BrowserControl::NotifyFocus(bool focused) {
  BOOL handled = FALSE;
  // Office must UI-activate this control and know when a WebView child owns focus.
  // Moving focus into WebView2 alone does not notify the OLE container.
  if (focused) ATL::CComControl<BrowserControl>::OnSetFocus(WM_SETFOCUS, 0, 0, handled);
  else ATL::CComControl<BrowserControl>::OnKillFocus(WM_KILLFOCUS, 0, 0, handled);
}
LRESULT BrowserControl::OnFocus(UINT, WPARAM, LPARAM, BOOL&) {
  NotifyFocus(true);
  if (controller_) controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  return 0;
}
HRESULT BrowserControl::TranslateAccelerator(LPMSG message) {
  if (!message) return E_POINTER;
  const auto focus = ::GetFocus();
  if (disposed_ || !m_hWnd || !focus ||
      (focus != m_hWnd && !::IsChild(m_hWnd, focus)) ||
      (message->hwnd != m_hWnd && !::IsChild(m_hWnd, message->hwnd)) ||
      message->message < WM_KEYFIRST || message->message > WM_KEYLAST) return S_FALSE;

  // ATL's default implementation offers these keys back to Office, where Delete
  // or Ctrl+X can remove the selected picture before WebView2 sees the input.
  // Dispatch once to the editor and mark it handled in the host's message loop.
  ::TranslateMessage(message);
  ::DispatchMessageW(message);
  return S_OK;
}
HRESULT BrowserControl::Bind(IDispatch* application, IDispatch* window) {
  try {
    if (disposed_) return E_UNEXPECTED;
    host_ = std::make_unique<OfficeHost>(application, window);
    try { documentWindow_ = reinterpret_cast<HWND>(static_cast<LONG_PTR>(Number(Get(window, L"Hwnd")))); }
    catch (...) { documentWindow_ = nullptr; }
    // Some hosts create the window after Bind; OnCreate supplies it to the sink.
    // A failed subscription leaves timer polling available as the fallback.
    selectionEvents_.Connect(application, host_->Name(), m_hWnd);
    selectionSyncPending_ = true;
    UpdateSelectionTimer(IsWindowVisible());
    Start();
    return S_OK;
  } catch (const std::exception& error) { ShowError(error.what()); return E_FAIL; }
}
void BrowserControl::Start() {
  if (started_ || failed_ || disposed_ || !m_hWnd || !host_) return;
  started_ = true;
  const auto generation = ++browserGeneration_;
  try {
    const auto web = std::filesystem::path(ModuleDirectory()).parent_path() / L"web";
    if (!std::filesystem::is_regular_file(web / L"index.html"))
      throw std::runtime_error("The editor files are missing. Run the Graphloom installer to repair the installation.");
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
        [self, generation](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
          if (self->disposed_ || self->browserGeneration_ != generation) return S_OK;
          if (FAILED(result) || !environment) {
            self->ShowError("Microsoft Edge WebView2 Runtime could not start. Run the Graphloom installer to repair it.");
            return S_OK;
          }
          const auto hr = environment->CreateCoreWebView2Controller(self->m_hWnd,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
              [self, generation](HRESULT status, ICoreWebView2Controller* controller) -> HRESULT {
                if (self->disposed_ || self->browserGeneration_ != generation) {
                  if (controller) controller->Close();
                  return S_OK;
                }
                try {
                  Check(status, "Could not open the Graphloom editor");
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
    Check(hr, "WebView2 Runtime is missing. Run the Graphloom installer to install it");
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
  const auto generation = browserGeneration_;
  Check(webview_->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
    [self, generation](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
      if (self->disposed_ || self->browserGeneration_ != generation) return S_OK;
      BOOL success = FALSE;
      if (FAILED(args->get_IsSuccess(&success)) || !success) {
        COREWEBVIEW2_WEB_ERROR_STATUS status{};
        if (FAILED(args->get_WebErrorStatus(&status)) || status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)
          self->ShowError("The editor page could not load.");
      }
      return S_OK;
    }).Get(), &completedToken_), "Could not track editor navigation");
  Check(webview_->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
    [self, generation](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
      if (self->disposed_ || self->browserGeneration_ != generation) return S_OK;
      COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
      if (SUCCEEDED(args->get_ProcessFailedKind(&kind)) &&
          (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
           kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
           kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE))
        self->ShowError("The editor stopped responding. Check the document before retrying an insertion.");
      return S_OK;
    }).Get(), &failedToken_), "Could not track editor failures");
  Check(controller_->add_GotFocus(Callback<ICoreWebView2FocusChangedEventHandler>(
    [self, generation](ICoreWebView2Controller*, IUnknown*) -> HRESULT {
      if (!self->disposed_ && self->browserGeneration_ == generation) self->NotifyFocus(true);
      return S_OK;
    }).Get(), &gotFocusToken_), "Could not track editor focus");
  Check(controller_->add_LostFocus(Callback<ICoreWebView2FocusChangedEventHandler>(
    [self, generation](ICoreWebView2Controller*, IUnknown*) -> HRESULT {
      if (!self->disposed_ && self->browserGeneration_ == generation) {
        self->NotifyFocus(false);
        // The document owns the focus again, so the selection snapshot can be refreshed.
        self->RefreshSelection();
      }
      return S_OK;
    }).Get(), &lostFocusToken_), "Could not track editor focus");
  Check(webview_->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
    [self, generation](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
      if (self->disposed_ || self->failed_ || self->browserGeneration_ != generation || !self->host_) return S_OK;
      LPWSTR source = nullptr;
      if (FAILED(args->get_Source(&source))) return S_OK;
      const bool trusted = source && IsTrustedPage(source);
      CoTaskMemFree(source);
      if (!trusted) return S_OK;
      Json reply = {{"protocol", 1}, {"id", ""}, {"ok", false}};
      bool selectionRequest = false;
      try {
        LPWSTR message = nullptr;
        Check(args->get_WebMessageAsJson(&message), "Invalid editor message");
        std::wstring raw = message ? message : L"";
        CoTaskMemFree(message);
        auto request = ParseRequest(Utf8(raw));
        reply["id"] = request["id"];
        selectionRequest = request["method"] == "getSelectedImage";
        reply["result"] = self->host_->Handle(request["method"], request["params"], self->IsEditorFocused());
        reply["ok"] = true;
      } catch (const std::exception& error) {
        reply["error"] = {{"message", error.what()}};
        if (selectionRequest) self->selectionSyncPending_ = true;
      }
      if (self->webview_ && !self->disposed_ && !self->failed_ && self->browserGeneration_ == generation) {
        const auto sent = self->webview_->PostWebMessageAsJson(Wide(reply.dump()).c_str());
        if (selectionRequest && FAILED(sent)) self->selectionSyncPending_ = true;
      }
      return S_OK;
    }).Get(), &messageToken_), "Could not connect editor messages");
  // Only our own WebView2 control may enable native document operations.
  Check(webview_->AddScriptToExecuteOnDocumentCreated(
    L"Object.defineProperty(window,'__MERMAID_NATIVE__',{value:true,writable:false});",
    Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
      [self, generation](HRESULT hr, LPCWSTR) -> HRESULT {
        if (!self->disposed_ && self->browserGeneration_ == generation && self->webview_) {
          if (FAILED(hr)) self->ShowError("Could not initialize the editor connection.");
          else if (FAILED(self->webview_->Navigate(L"https://mermaid.office.local/index.html")))
            self->ShowError("Could not open the editor page.");
        }
        return S_OK;
      }).Get()), "Could not initialize the editor");
  RECT bounds{};
  GetClientRect(&bounds);
  controller_->put_Bounds(bounds);
  controller_->put_IsVisible(IsWindowVisible());
}
HRESULT BrowserControl::Shutdown() {
  if (disposed_) return S_OK;
  disposed_ = true;
  if (m_hWnd) {
    KillTimer(kSelectionTimer);
    KillTimer(kSelectionDebounceTimer);
  }
  selectionEvents_.Disconnect();
  CloseBrowser();
  host_.reset();
  return S_OK;
}
void BrowserControl::CloseBrowser() {
  ++browserGeneration_;
  selectionSyncPending_ = true;
  if (webview_) {
    webview_->remove_WebMessageReceived(messageToken_);
    webview_->remove_NavigationStarting(navigationToken_);
    webview_->remove_FrameNavigationStarting(frameToken_);
    webview_->remove_NewWindowRequested(popupToken_);
    webview_->remove_PermissionRequested(permissionToken_);
    webview_->remove_NavigationCompleted(completedToken_);
    webview_->remove_ProcessFailed(failedToken_);
  }
  if (controller_) {
    controller_->remove_GotFocus(gotFocusToken_);
    controller_->remove_LostFocus(lostFocusToken_);
    controller_->Close();
  }
  webview_.Release();
  controller_.Release();
  messageToken_ = navigationToken_ = frameToken_ = popupToken_ = permissionToken_ = {};
  completedToken_ = failedToken_ = gotFocusToken_ = lostFocusToken_ = {};
}
} // namespace mermaid
