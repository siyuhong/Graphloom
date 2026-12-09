#pragma once
#include "Dispatch.h"
#include <ocidl.h>

namespace mermaid {
// Word.ApplicationEvents4, available on all supported desktop Word versions.
inline constexpr IID kWordApplicationEvents =
  {0x00020a01, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
inline constexpr DISPID kWordWindowSelectionChange = 12;
// PowerPoint.EApplication. Unlike Excel's Range event, this includes shapes.
inline constexpr IID kPowerPointApplicationEvents =
  {0x914934c2, 0x5a91, 0x11cf, {0x87, 0x00, 0x00, 0xaa, 0x00, 0x60, 0x26, 0x3b}};
inline constexpr DISPID kPowerPointWindowSelectionChange = 2001;
// Office.CommandBars. Excel has no shape selection event, but selecting or
// deselecting a shape updates the command bars and raises OnUpdate.
inline constexpr IID kOfficeCommandBarsEvents =
  {0x000c0352, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
inline constexpr DISPID kCommandBarsOnUpdate = 1;
inline constexpr UINT kSelectionChangedMessage = WM_APP + 0x4D;

class ATL_NO_VTABLE SelectionSink :
    public ATL::CComObjectRootEx<ATL::CComSingleThreadModel>, public IDispatch {
public:
  BEGIN_COM_MAP(SelectionSink)
    COM_INTERFACE_ENTRY(IDispatch)
    COM_INTERFACE_ENTRY_IID(kWordApplicationEvents, IDispatch)
    COM_INTERFACE_ENTRY_IID(kPowerPointApplicationEvents, IDispatch)
    COM_INTERFACE_ENTRY_IID(kOfficeCommandBarsEvents, IDispatch)
  END_COM_MAP()
  HWND window = nullptr;
  DISPID selectionEvent = DISPID_UNKNOWN;
  bool pending = false;

  STDMETHOD(GetTypeInfoCount)(UINT* count) override { if (!count) return E_POINTER; *count = 0; return S_OK; }
  STDMETHOD(GetTypeInfo)(UINT, LCID, ITypeInfo**) override { return DISP_E_BADINDEX; }
  STDMETHOD(GetIDsOfNames)(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override { return DISP_E_UNKNOWNNAME; }
  STDMETHOD(Invoke)(DISPID id, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override {
    if (id == selectionEvent && window && !pending) {
      // Return to Office before reading its object model. A posted message also
      // coalesces rapid selection changes without waiting for a WM_TIMER tick.
      pending = true;
      if (!PostMessageW(window, kSelectionChangedMessage, 0, 0)) pending = false;
    }
    return S_OK;
  }
};

class SelectionEvents {
public:
  SelectionEvents() = default;
  SelectionEvents(const SelectionEvents&) = delete;
  SelectionEvents& operator=(const SelectionEvents&) = delete;
  ~SelectionEvents() { Disconnect(); }

  bool Connect(IDispatch* application, const std::string& host, HWND window) {
    Disconnect();
    CComPtr<IDispatch> source;
    const IID* iid = nullptr;
    DISPID event = DISPID_UNKNOWN;
    if (host == "Word") {
      source = application;
      iid = &kWordApplicationEvents;
      event = kWordWindowSelectionChange;
    } else if (host == "PowerPoint") {
      source = application;
      iid = &kPowerPointApplicationEvents;
      event = kPowerPointWindowSelectionChange;
    } else if (host == "Excel") {
      // Excel exposes Range selection only. CommandBars.OnUpdate also fires
      // when a drawing object is selected or deselected.
      try { source = Child(application, L"CommandBars"); }
      catch (...) { return false; }
      iid = &kOfficeCommandBarsEvents;
      event = kCommandBarsOnUpdate;
    } else return false;
    CComQIPtr<IConnectionPointContainer> container(source);
    CComPtr<IConnectionPoint> connection;
    if (!container || FAILED(container->FindConnectionPoint(*iid, &connection))) return false;
    ATL::CComObject<SelectionSink>* sink = nullptr;
    if (FAILED(ATL::CComObject<SelectionSink>::CreateInstance(&sink))) return false;
    sink_ = sink;
    sink_->window = window;
    sink_->selectionEvent = event;
    const auto result = connection->Advise(static_cast<IDispatch*>(sink), &cookie_);
    if (FAILED(result)) { Disconnect(); return false; }
    connection_ = connection;
    source_ = source;
    return true;
  }

  void SetWindow(HWND window) {
    if (sink_) { sink_->window = window; sink_->pending = false; }
  }
  void Acknowledge() { if (sink_) sink_->pending = false; }
  bool IsConnected() const { return connection_ != nullptr; }
  void Disconnect() {
    // Disable callbacks before unadvising; Office may be shutting down as well.
    if (sink_) { sink_->window = nullptr; sink_->pending = false; }
    if (connection_) connection_->Unadvise(cookie_);
    connection_.Release();
    source_.Release();
    sink_.Release();
    cookie_ = 0;
  }
private:
  CComPtr<IDispatch> source_;
  CComPtr<IConnectionPoint> connection_;
  CComPtr<SelectionSink> sink_;
  DWORD cookie_ = 0;
};
} // namespace mermaid
