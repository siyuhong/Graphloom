#include "OfficeInterfaces.h"
#include "Dispatch.h"
#include <vector>

namespace mermaid {
class ATL_NO_VTABLE Addin :
    public ATL::CComObjectRootEx<ATL::CComSingleThreadModel>,
    public ATL::CComCoClass<Addin, &CLSID_MermaidAddin>,
    public IDTExtensibility2,
    public IRibbonExtensibility,
    public ICustomTaskPaneConsumer {
public:
  DECLARE_NO_REGISTRY()
  DECLARE_PROTECT_FINAL_CONSTRUCT()
  BEGIN_COM_MAP(Addin)
    COM_INTERFACE_ENTRY(IDTExtensibility2)
    COM_INTERFACE_ENTRY(IRibbonExtensibility)
    COM_INTERFACE_ENTRY(ICustomTaskPaneConsumer)
    COM_INTERFACE_ENTRY2(IDispatch, IDTExtensibility2)
  END_COM_MAP()
  STDMETHOD(OnConnection)(IDispatch* app, LONG, IDispatch*, SAFEARRAY**) override {
    application_ = app;
    return S_OK;
  }
  STDMETHOD(OnDisconnection)(LONG, SAFEARRAY**) override { Cleanup(); return S_OK; }
  STDMETHOD(OnAddInsUpdate)(SAFEARRAY**) override { return S_OK; }
  STDMETHOD(OnStartupComplete)(SAFEARRAY**) override { return S_OK; }
  STDMETHOD(OnBeginShutdown)(SAFEARRAY**) override { Cleanup(); return S_OK; }
  STDMETHOD(CTPFactoryAvailable)(ICTPFactory* factory) override { factory_ = factory; return S_OK; }
  STDMETHOD(GetCustomUI)(BSTR, BSTR* xml) override {
    if (!xml) return E_POINTER;
    *xml = SysAllocString(
      L"<customUI xmlns='http://schemas.microsoft.com/office/2009/07/customui'>"
      L"<ribbon><tabs><tab idMso='TabInsert'><group id='MermaidGroup' label='Mermaid'>"
      L"<button id='MermaidOpen' label='Mermaid Editor' size='large' imageMso='SmartArtInsert' "
      L"screentip='Edit and insert Mermaid diagrams' onAction='ShowEditor'/>"
      L"</group></tab></tabs></ribbon></customUI>");
    return *xml ? S_OK : E_OUTOFMEMORY;
  }
  STDMETHOD(GetTypeInfoCount)(UINT* count) override { if (!count) return E_POINTER; *count = 0; return S_OK; }
  STDMETHOD(GetTypeInfo)(UINT, LCID, ITypeInfo**) override { return DISP_E_BADINDEX; }
  STDMETHOD(GetIDsOfNames)(REFIID, LPOLESTR* names, UINT count, LCID, DISPID* ids) override {
    if (!names || !ids) return E_POINTER;
    for (UINT i = 0; i < count; ++i) {
      if (_wcsicmp(names[i], L"ShowEditor") != 0) return DISP_E_UNKNOWNNAME;
      ids[i] = 1;
    }
    return S_OK;
  }
  STDMETHOD(Invoke)(DISPID id, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override {
    if (id != 1) return DISP_E_MEMBERNOTFOUND;
    try { ShowEditor(); return S_OK; }
    catch (const std::exception& error) {
      MessageBoxW(nullptr, Wide(error.what()).c_str(), L"Mermaid Editor", MB_OK | MB_ICONINFORMATION);
      return S_OK; // Do not let a recoverable error disable the COM add-in.
    }
  }
  void FinalRelease() { Cleanup(); }
private:
  struct Pane {
    CComPtr<IDispatch> window, pane;
    CComPtr<IMermaidPane> control;
  };
  void ShowEditor() {
    if (!factory_) throw std::runtime_error("Office has not initialized task panes. Reopen the application and try again.");
    const auto window = Child(application_, L"ActiveWindow");
    for (auto it = panes_.begin(); it != panes_.end();) {
      try {
        Get(it->pane, L"Visible"); // Remove panes whose document windows have closed.
        if (SameWindow(window, it->window)) { Put(it->pane, L"Visible", CComVariant(true)); return; }
        ++it;
      } catch (...) {
        it->control->Shutdown();
        it = panes_.erase(it);
      }
    }
    Pane entry;
    entry.window = window;
    Check(factory_->CreateCTP(CComBSTR(kPaneProgId), CComBSTR(L"Mermaid Editor"), CComVariant(window), &entry.pane),
      "Office could not create the task pane. Run the installer to repair the registration");
    try {
      const auto content = Child(entry.pane, L"ContentControl");
      Check(content->QueryInterface(&entry.control), "Office returned an incompatible editor control");
      Check(entry.control->Bind(application_, window), "Could not initialize the document connection");
      Put(entry.pane, L"DockPosition", CComVariant(2L)); // msoCTPDockPositionRight
      Put(entry.pane, L"Width", CComVariant(460L));
      Put(entry.pane, L"Visible", CComVariant(true));
      panes_.push_back(std::move(entry));
    } catch (...) {
      if (entry.control) entry.control->Shutdown();
      try { Call(entry.pane, L"Delete"); } catch (...) {}
      throw;
    }
  }
  void Cleanup() noexcept {
    for (auto& entry : panes_) {
      if (entry.control) entry.control->Shutdown();
      try { Call(entry.pane, L"Delete"); } catch (...) {}
    }
    panes_.clear();
    factory_.Release();
    application_.Release();
  }
  CComPtr<IDispatch> application_;
  CComPtr<ICTPFactory> factory_;
  std::vector<Pane> panes_;
};
OBJECT_ENTRY_AUTO(CLSID_MermaidAddin, Addin)
} // namespace mermaid
