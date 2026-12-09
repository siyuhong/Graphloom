#pragma once
#include <oaidl.h>

// Stable Office ABI, verified against MSADDNDR.OLB and MSO.DLL. No Office
// type library, PIA, .NET or VSTO dependency is needed on the build machine.
struct __declspec(uuid("B65AD801-ABAF-11D0-BB8B-00A0C90F2744"))
IDTExtensibility2 : IDispatch {
  virtual HRESULT STDMETHODCALLTYPE OnConnection(IDispatch*, LONG, IDispatch*, SAFEARRAY**) = 0;
  virtual HRESULT STDMETHODCALLTYPE OnDisconnection(LONG, SAFEARRAY**) = 0;
  virtual HRESULT STDMETHODCALLTYPE OnAddInsUpdate(SAFEARRAY**) = 0;
  virtual HRESULT STDMETHODCALLTYPE OnStartupComplete(SAFEARRAY**) = 0;
  virtual HRESULT STDMETHODCALLTYPE OnBeginShutdown(SAFEARRAY**) = 0;
};
struct __declspec(uuid("000C0396-0000-0000-C000-000000000046"))
IRibbonExtensibility : IDispatch {
  virtual HRESULT STDMETHODCALLTYPE GetCustomUI(BSTR, BSTR*) = 0;
};
struct __declspec(uuid("000C033D-0000-0000-C000-000000000046"))
ICTPFactory : IDispatch {
  // _CustomTaskPane derives from IDispatch; only its dispatch API is used.
  virtual HRESULT STDMETHODCALLTYPE CreateCTP(BSTR, BSTR, VARIANT, IDispatch**) = 0;
};
struct __declspec(uuid("000C033E-0000-0000-C000-000000000046"))
ICustomTaskPaneConsumer : IDispatch {
  virtual HRESULT STDMETHODCALLTYPE CTPFactoryAvailable(ICTPFactory*) = 0;
};
struct __declspec(uuid("AE733AE1-16C0-4D7E-9AD3-25118AA72F50"))
IMermaidPane : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE Bind(IDispatch* application, IDispatch* window) = 0;
  virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;
  virtual HRESULT STDMETHODCALLTYPE EnsureReady() = 0;
};

inline constexpr CLSID CLSID_MermaidAddin =
  {0x43cbac91, 0x7da2, 0x4822, {0xaa, 0x34, 0xf0, 0x1e, 0x8a, 0x2d, 0x3d, 0xe8}};
inline constexpr CLSID CLSID_MermaidPane =
  {0xf0b3d356, 0xa85d, 0x4a41, {0xb5, 0x78, 0x46, 0x2b, 0xc3, 0x2b, 0x97, 0x2d}};
// Stable COM identities let Graphloom replace existing installations in place.
inline constexpr wchar_t kAddinProgId[] = L"MermaidOffice.Connect";
inline constexpr wchar_t kPaneProgId[] = L"MermaidOffice.TaskPane";
