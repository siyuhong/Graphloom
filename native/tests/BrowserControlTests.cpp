#include "BrowserControl.h"
#include <iostream>

namespace mermaid {
HINSTANCE gModuleInstance = nullptr;
struct BrowserControlTestAccess {
  static void Fail(BrowserControl& pane) { pane.started_ = true; pane.ShowError("Simulated browser failure"); }
  static bool Failed(const BrowserControl& pane) { return pane.failed_; }
  static bool Started(const BrowserControl& pane) { return pane.started_; }
  static unsigned long Generation(const BrowserControl& pane) { return pane.browserGeneration_; }
};
}
class TestModule : public ATL::CAtlExeModuleT<TestModule> {};
TestModule module;

namespace {
int checks = 0;
int deliveredKeys = 0;
UINT deliveredMessage = 0;
WPARAM deliveredKey = 0;

void Require(bool condition, const char* message) {
  ++checks;
  if (!condition) throw std::runtime_error(message);
}

LRESULT CALLBACK EditorProcedure(HWND window, UINT message, WPARAM key, LPARAM data) {
  if (message >= WM_KEYFIRST && message <= WM_KEYLAST) {
    ++deliveredKeys;
    deliveredMessage = message;
    deliveredKey = key;
    return 0;
  }
  return DefWindowProcW(window, message, key, data);
}

struct TestWindows {
  HWND container = nullptr;
  ATL::CComPtr<IOleInPlaceActiveObject> activeObject;
  ATL::CComObject<mermaid::BrowserControl>* pane = nullptr;

  ~TestWindows() {
    if (pane && pane->m_hWnd) pane->DestroyWindow();
    if (container) DestroyWindow(container);
  }
};

void CheckSelectionNotifications(const IID& eventInterfaceId, DISPID selectionEvent, DISPID otherHostEvent) {
  TestWindows windows;
  windows.container = CreateWindowExW(0, L"STATIC", L"Selection event regression tests", 0,
    0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
  Require(windows.container != nullptr, "Could not create the event test window");
  ATL::CComObject<mermaid::SelectionSink>* sink = nullptr;
  mermaid::Check(ATL::CComObject<mermaid::SelectionSink>::CreateInstance(&sink),
    "Could not create the selection sink");
  ATL::CComPtr<IDispatch> dispatch(sink);
  ATL::CComPtr<IUnknown> eventInterface;
  Require(SUCCEEDED(dispatch->QueryInterface(eventInterfaceId,
    reinterpret_cast<void**>(&eventInterface))), "Office cannot query its event interface");
  sink->window = windows.container;
  sink->selectionEvent = selectionEvent;
  const auto notify = [&](DISPID id) {
    DISPPARAMS args{};
    Require(SUCCEEDED(dispatch->Invoke(id, IID_NULL, 0, DISPATCH_METHOD, &args, nullptr, nullptr, nullptr)),
      "The event sink rejected an Office event");
  };
  const auto take = [&] {
    MSG message{};
    return PeekMessageW(&message, windows.container, mermaid::kSelectionChangedMessage,
      mermaid::kSelectionChangedMessage, PM_REMOVE) != FALSE;
  };
  notify(3); // Unrelated event.
  notify(otherHostEvent);
  Require(!take(), "An unrelated or other host event refreshed the selection");
  notify(selectionEvent);
  notify(selectionEvent);
  Require(take(), "A selection event did not post an immediate refresh");
  Require(!take(), "Rapid selection events were not coalesced");
  sink->pending = false;
  notify(selectionEvent);
  Require(take(), "The next selection event was lost after acknowledging the previous one");
  sink->pending = false;
  sink->window = nullptr;
  notify(selectionEvent);
  Require(!take(), "A detached selection sink posted to a closed pane");
}

void CheckKeyboardRouting() {
  TestWindows windows;
  windows.container = CreateWindowExW(0, L"STATIC", L"Focus regression tests", WS_POPUP,
    0, 0, 300, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  Require(windows.container != nullptr, "Could not create the test container");
  mermaid::Check(ATL::CComObject<mermaid::BrowserControl>::CreateInstance(&windows.pane),
    "Could not create the editor control");
  windows.activeObject = windows.pane;
  RECT bounds{0, 0, 200, 200};
  Require(windows.pane->Create(windows.container, bounds, nullptr, WS_CHILD) != nullptr,
    "Could not create the editor window");
  // Mimic WebView2's nested child windows without starting a browser or Office.
  const auto webview = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD,
    0, 0, 200, 200, windows.pane->m_hWnd, nullptr, GetModuleHandleW(nullptr), nullptr);
  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = EditorProcedure;
  windowClass.hInstance = GetModuleHandleW(nullptr);
  windowClass.lpszClassName = L"MermaidFocusTestEditor";
  Require(RegisterClassW(&windowClass) != 0, "Could not register the test editor");
  const auto editor = CreateWindowExW(0, windowClass.lpszClassName, nullptr, WS_CHILD,
    0, 0, 200, 200, webview, nullptr, windowClass.hInstance, nullptr);
  const auto document = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD,
    200, 0, 100, 200, windows.container, nullptr, windowClass.hInstance, nullptr);
  Require(webview && editor && document, "Could not create the test work surfaces");
  SetFocus(editor);
  Require(GetFocus() == editor, "Could not focus the editor");

  // Word must see S_OK so it cannot apply these keys to its selected picture.
  for (const auto key : std::initializer_list<UINT>{VK_DELETE, VK_BACK, 'A', 'X', 'Z', VK_LEFT, VK_RETURN, VK_TAB}) {
    for (const UINT kind : {WM_KEYDOWN, WM_KEYUP}) {
      MSG message{};
      message.hwnd = editor;
      message.message = kind;
      message.wParam = key;
      const auto before = deliveredKeys;
      Require(windows.activeObject->TranslateAccelerator(&message) == S_OK,
        "An editor key was offered to the Office document");
      Require(deliveredKeys == before + 1 && deliveredMessage == kind && deliveredKey == key,
        "The editor did not receive its key exactly once");
    }
  }
  MSG message{};
  message.hwnd = editor;
  message.message = WM_CHAR;
  message.wParam = L'\x4E2D';
  Require(windows.activeObject->TranslateAccelerator(&message) == S_OK && deliveredKey == L'\x4E2D',
    "Text input was not delivered to the editor");

  const auto before = deliveredKeys;
  message.message = WM_MOUSEMOVE;
  Require(windows.activeObject->TranslateAccelerator(&message) == S_FALSE,
    "The keyboard handler consumed a non-keyboard message");
  message.message = WM_KEYDOWN;
  message.wParam = VK_DELETE;
  message.hwnd = document;
  Require(windows.activeObject->TranslateAccelerator(&message) == S_FALSE,
    "The editor intercepted a document message");
  SetFocus(document);
  Require(GetFocus() == document, "Could not return focus to the document");
  message.hwnd = editor;
  Require(windows.activeObject->TranslateAccelerator(&message) == S_FALSE,
    "The editor consumed a stale key after focus returned to the document");
  Require(deliveredKeys == before, "An unrelated message reached the editor");

  SetFocus(editor);
  Require(windows.activeObject->TranslateAccelerator(&message) == S_OK,
    "The editor did not reclaim keyboard input on re-entry");
  windows.pane->Shutdown();
  Require(windows.activeObject->TranslateAccelerator(&message) == S_FALSE,
    "A closed editor consumed keyboard input");
}

void CheckBrowserRetry() {
  ATL::CComObject<mermaid::BrowserControl>* pane = nullptr;
  mermaid::Check(ATL::CComObject<mermaid::BrowserControl>::CreateInstance(&pane), "Could not create a retry control");
  ATL::CComPtr<IMermaidPane> control(pane);
  using Access = mermaid::BrowserControlTestAccess;
  Access::Fail(*pane);
  Require(Access::Failed(*pane), "A browser failure was not recorded");
  const auto oldGeneration = Access::Generation(*pane);
  Require(control->EnsureReady() == S_OK, "Could not reset a failed browser");
  Require(!Access::Failed(*pane) && !Access::Started(*pane), "A retry left the failed startup latched");
  Require(Access::Generation(*pane) > oldGeneration, "A retry did not invalidate outstanding browser callbacks");
  const auto newGeneration = Access::Generation(*pane);
  Require(control->EnsureReady() == S_OK && Access::Generation(*pane) == newGeneration,
    "Reopening a healthy control reset its browser");
  control->Shutdown();
  Require(control->EnsureReady() == E_UNEXPECTED, "A disposed control restarted its browser");
}
}

int main() {
  const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(initialized)) return 1;
  int result = 0;
  try {
    CheckKeyboardRouting();
    CheckSelectionNotifications(mermaid::kWordApplicationEvents, mermaid::kWordWindowSelectionChange,
      mermaid::kPowerPointWindowSelectionChange);
    CheckSelectionNotifications(mermaid::kPowerPointApplicationEvents, mermaid::kPowerPointWindowSelectionChange,
      mermaid::kWordWindowSelectionChange);
    CheckSelectionNotifications(mermaid::kOfficeCommandBarsEvents, mermaid::kCommandBarsOnUpdate,
      mermaid::kPowerPointWindowSelectionChange);
    CheckBrowserRetry();
    std::cout << checks << " native focus and selection checks passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    result = 1;
  }
  CoUninitialize();
  return result;
}
