#include "OfficeInterfaces.h"
#include "Dispatch.h"
#include <olectl.h>
#include <wincodec.h>
#include <vector>

namespace mermaid {
namespace {
constexpr DISPID kShowEditor = 1;
constexpr DISPID kLoadImage = 2;
// loadImage id shared by the ribbon markup below.
constexpr wchar_t kIconId[] = L"MermaidEditor";
// A PNG embedded by MermaidIcon.rc from assets/icon-32.png: the same file the Office.js
// build lists in its manifest.
constexpr int kIconResource = 101;
// Ribbon images are small; anything bigger means the resource is not the shipped logo.
constexpr UINT kMaxIconEdge = 512;

HMODULE ThisModule() {
  HMODULE module = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
      GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
    reinterpret_cast<LPCWSTR>(&ThisModule), &module);
  return module;
}

// loadImage has to return an IPictureDisp and OleLoadPicture cannot read PNG, so decode
// with WIC into the premultiplied 32bpp bitmap Office composites over the ribbon.
HRESULT CreateIconPicture(IPictureDisp** picture) {
  *picture = nullptr;
  const HMODULE module = ThisModule();
  const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(kIconResource), RT_RCDATA);
  if (!resource) return HRESULT_FROM_WIN32(GetLastError());
  const DWORD resourceSize = SizeofResource(module, resource);
  const void* data = resourceSize ? LockResource(LoadResource(module, resource)) : nullptr;
  if (!data || !resourceSize) return E_UNEXPECTED;

  CComPtr<IWICImagingFactory> factory;
  HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
    IID_PPV_ARGS(&factory));
  if (FAILED(hr)) return hr;
  CComPtr<IWICStream> stream;
  hr = factory->CreateStream(&stream);
  if (SUCCEEDED(hr)) {
    hr = stream->InitializeFromMemory(const_cast<BYTE*>(static_cast<const BYTE*>(data)),
      resourceSize);
  }
  CComPtr<IWICBitmapDecoder> decoder;
  if (SUCCEEDED(hr)) {
    hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
  }
  CComPtr<IWICBitmapFrameDecode> frame;
  if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
  UINT width = 0;
  UINT height = 0;
  if (SUCCEEDED(hr)) hr = frame->GetSize(&width, &height);
  if (SUCCEEDED(hr) && (!width || !height || width > kMaxIconEdge || height > kMaxIconEdge)) {
    hr = E_INVALIDARG;
  }
  CComPtr<IWICFormatConverter> converter;
  if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
  if (SUCCEEDED(hr)) {
    hr = converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
      nullptr, 0.0, WICBitmapPaletteTypeCustom);
  }
  if (FAILED(hr)) return hr;

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = static_cast<LONG>(width);
  info.bmiHeader.biHeight = -static_cast<LONG>(height); // Top-down rows match WIC output.
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void* bits = nullptr;
  const HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!bitmap) {
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32(error ? error : ERROR_NOT_ENOUGH_MEMORY);
  }
  const UINT stride = width * 4;
  hr = converter->CopyPixels(nullptr, stride, stride * height, static_cast<BYTE*>(bits));
  if (FAILED(hr)) {
    DeleteObject(bitmap);
    return hr;
  }
  PICTDESC description{};
  description.cbSizeofstruct = sizeof(PICTDESC);
  description.picType = PICTYPE_BITMAP;
  description.bmp.hbitmap = bitmap;
  // fOwn = TRUE hands the bitmap to the picture; on failure it is still ours.
  hr = OleCreatePictureIndirect(&description, IID_IPictureDisp, TRUE,
    reinterpret_cast<void**>(picture));
  if (FAILED(hr)) DeleteObject(bitmap);
  return hr;
}
}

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
      L"<customUI xmlns='http://schemas.microsoft.com/office/2009/07/customui' loadImage='LoadImage'>"
      L"<ribbon><tabs><tab idMso='TabInsert'><group id='MermaidGroup' label='Graphloom'>"
      L"<button id='MermaidOpen' label='Graphloom' size='large' image='MermaidEditor' "
      L"screentip='Create and re-edit Mermaid diagrams with Graphloom' onAction='ShowEditor'/>"
      L"</group></tab></tabs></ribbon></customUI>");
    return *xml ? S_OK : E_OUTOFMEMORY;
  }
  STDMETHOD(GetTypeInfoCount)(UINT* count) override { if (!count) return E_POINTER; *count = 0; return S_OK; }
  STDMETHOD(GetTypeInfo)(UINT, LCID, ITypeInfo**) override { return DISP_E_BADINDEX; }
  STDMETHOD(GetIDsOfNames)(REFIID, LPOLESTR* names, UINT count, LCID, DISPID* ids) override {
    if (!names || !ids) return E_POINTER;
    for (UINT i = 0; i < count; ++i) {
      if (_wcsicmp(names[i], L"ShowEditor") == 0) ids[i] = kShowEditor;
      else if (_wcsicmp(names[i], L"LoadImage") == 0) ids[i] = kLoadImage;
      else return DISP_E_UNKNOWNNAME;
    }
    return S_OK;
  }
  STDMETHOD(Invoke)(DISPID id, REFIID, LCID, WORD, DISPPARAMS* args, VARIANT* result, EXCEPINFO*,
    UINT*) override {
    if (id == kLoadImage) return RibbonImage(args, result);
    if (id != kShowEditor) return DISP_E_MEMBERNOTFOUND;
    try { ShowEditor(); return S_OK; }
    catch (const std::exception& error) {
      MessageBoxW(nullptr, Wide(error.what()).c_str(), L"Graphloom", MB_OK | MB_ICONINFORMATION);
      return S_OK; // Do not let a recoverable error disable the COM add-in.
    }
  }
  void FinalRelease() { Cleanup(); }
private:
  struct Pane {
    CComPtr<IDispatch> window, pane;
    CComPtr<IMermaidPane> control;
  };
  // Office resolves loadImage='LoadImage' through IDispatch and expects an IPictureDisp.
  // A decode failure must not break the ribbon: return no picture and Word falls back to
  // a label-only button.
  static HRESULT RibbonImage(DISPPARAMS* args, VARIANT* result) {
    if (!result) return E_POINTER;
    VariantInit(result);
    if (!args || args->cArgs != 1 || args->rgvarg[0].vt != VT_BSTR) return DISP_E_TYPEMISMATCH;
    const wchar_t* id = args->rgvarg[0].bstrVal;
    if (!id || _wcsicmp(id, kIconId) != 0) return S_OK;
    CComPtr<IPictureDisp> picture;
    if (FAILED(CreateIconPicture(&picture)) || !picture) return S_OK;
    result->vt = VT_DISPATCH;
    result->pdispVal = picture.Detach();
    return S_OK;
  }
  void ShowEditor() {
    if (!factory_) throw std::runtime_error("Office has not initialized task panes. Reopen the application and try again.");
    const auto window = Child(application_, L"ActiveWindow");
    for (auto it = panes_.begin(); it != panes_.end();) {
      try {
        Get(it->pane, L"Visible"); // Remove panes whose document windows have closed.
        if (SameWindow(window, it->window)) {
          Check(it->control->EnsureReady(), "Could not reopen the editor");
          Put(it->pane, L"Visible", CComVariant(true));
          return;
        }
        ++it;
      } catch (...) {
        it->control->Shutdown();
        it = panes_.erase(it);
      }
    }
    Pane entry;
    entry.window = window;
    Check(factory_->CreateCTP(CComBSTR(kPaneProgId), CComBSTR(L"Graphloom"), CComVariant(window), &entry.pane),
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
