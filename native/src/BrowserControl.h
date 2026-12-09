#pragma once
#include "OfficeHost.h"
#include "OfficeInterfaces.h"
#include "SelectionEvents.h"
#include <atlctl.h>
#include <WebView2.h>
#include <memory>

namespace mermaid {
extern HINSTANCE gModuleInstance;
std::wstring ModuleDirectory();

class ATL_NO_VTABLE BrowserControl :
    public ATL::CComObjectRootEx<ATL::CComSingleThreadModel>,
    public ATL::CComCoClass<BrowserControl, &CLSID_MermaidPane>,
    public ATL::CComControl<BrowserControl>,
    public IDispatch,
    public IMermaidPane,
    public ATL::IPersistStreamInitImpl<BrowserControl>,
    public ATL::IOleControlImpl<BrowserControl>,
    public ATL::IOleObjectImpl<BrowserControl>,
    public ATL::IOleInPlaceActiveObjectImpl<BrowserControl>,
    public ATL::IViewObjectExImpl<BrowserControl>,
    public ATL::IOleInPlaceObjectWindowlessImpl<BrowserControl> {
public:
  BrowserControl() { m_bWindowOnly = TRUE; }
  DECLARE_NO_REGISTRY()
  DECLARE_PROTECT_FINAL_CONSTRUCT()
  DECLARE_WND_CLASS_EX(L"MermaidOfficeWebView", CS_DBLCLKS, COLOR_WINDOW)
  DECLARE_OLEMISC_STATUS(OLEMISC_RECOMPOSEONRESIZE | OLEMISC_CANTLINKINSIDE |
    OLEMISC_INSIDEOUT | OLEMISC_ACTIVATEWHENVISIBLE | OLEMISC_SETCLIENTSITEFIRST)
  BEGIN_COM_MAP(BrowserControl)
    COM_INTERFACE_ENTRY(IDispatch)
    COM_INTERFACE_ENTRY(IMermaidPane)
    COM_INTERFACE_ENTRY(IViewObjectEx)
    COM_INTERFACE_ENTRY(IViewObject2)
    COM_INTERFACE_ENTRY(IViewObject)
    COM_INTERFACE_ENTRY(IOleInPlaceObjectWindowless)
    COM_INTERFACE_ENTRY(IOleInPlaceObject)
    COM_INTERFACE_ENTRY2(IOleWindow, IOleInPlaceObjectWindowless)
    COM_INTERFACE_ENTRY(IOleInPlaceActiveObject)
    COM_INTERFACE_ENTRY(IOleControl)
    COM_INTERFACE_ENTRY(IOleObject)
    COM_INTERFACE_ENTRY(IPersistStreamInit)
    COM_INTERFACE_ENTRY2(IPersist, IPersistStreamInit)
  END_COM_MAP()
  BEGIN_PROP_MAP(BrowserControl)
  END_PROP_MAP()
  BEGIN_MSG_MAP(BrowserControl)
    MESSAGE_HANDLER(WM_CREATE, OnCreate)
    MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
    MESSAGE_HANDLER(WM_SIZE, OnResize)
    MESSAGE_HANDLER(WM_SETFOCUS, OnFocus)
    MESSAGE_HANDLER(WM_SHOWWINDOW, OnShow)
    MESSAGE_HANDLER(WM_LBUTTONUP, OnRetry)
    MESSAGE_HANDLER(WM_TIMER, OnTimer)
    MESSAGE_HANDLER(kSelectionChangedMessage, OnSelectionChanged)
    CHAIN_MSG_MAP(ATL::CComControl<BrowserControl>)
    DEFAULT_REFLECTION_HANDLER()
  END_MSG_MAP()
  DECLARE_VIEW_STATUS(VIEWSTATUS_SOLIDBKGND | VIEWSTATUS_OPAQUE)
  HRESULT OnDraw(ATL_DRAWINFO& info);
  LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnDestroy(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnResize(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnFocus(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnShow(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnRetry(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnTimer(UINT, WPARAM, LPARAM, BOOL&);
  LRESULT OnSelectionChanged(UINT, WPARAM, LPARAM, BOOL&);
  STDMETHOD(TranslateAccelerator)(LPMSG message) override;
  STDMETHOD(Bind)(IDispatch* application, IDispatch* window) override;
  STDMETHOD(Shutdown)() override;
  STDMETHOD(EnsureReady)() override;
  STDMETHOD(GetTypeInfoCount)(UINT* count) override { if (!count) return E_POINTER; *count = 0; return S_OK; }
  STDMETHOD(GetTypeInfo)(UINT, LCID, ITypeInfo**) override { return DISP_E_BADINDEX; }
  STDMETHOD(GetIDsOfNames)(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override { return DISP_E_UNKNOWNNAME; }
  STDMETHOD(Invoke)(DISPID, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override { return DISP_E_MEMBERNOTFOUND; }
  void FinalRelease() { Shutdown(); }
private:
  friend struct BrowserControlTestAccess;
  void Start();
  void Configure();
  void CloseBrowser();
  void NotifyFocus(bool focused);
  void RefreshSelection(bool synchronize = false);
  void UpdateSelectionTimer(bool visible);
  bool IsEditorFocused() const;
  void ShowError(const std::string& error);
  std::unique_ptr<OfficeHost> host_;
  SelectionEvents selectionEvents_;
  bool selectionSyncPending_ = true;
  HWND documentWindow_ = nullptr;
  CComPtr<ICoreWebView2Controller> controller_;
  CComPtr<ICoreWebView2> webview_;
  EventRegistrationToken messageToken_{}, navigationToken_{}, frameToken_{}, popupToken_{}, permissionToken_{};
  EventRegistrationToken completedToken_{}, failedToken_{};
  EventRegistrationToken gotFocusToken_{}, lostFocusToken_{};
  bool started_ = false, disposed_ = false, failed_ = false;
  unsigned long browserGeneration_ = 0;
  std::wstring error_ = L"Opening Graphloom...";
};
OBJECT_ENTRY_AUTO(CLSID_MermaidPane, BrowserControl)
} // namespace mermaid
