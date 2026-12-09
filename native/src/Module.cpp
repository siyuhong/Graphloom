#include "OfficeInterfaces.h"
#include "Dispatch.h"
#include <atlbase.h>
#include <filesystem>

namespace mermaid { HINSTANCE gModuleInstance = nullptr; }
class MermaidModule : public ATL::CAtlDllModuleT<MermaidModule> {};
MermaidModule module;

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
  if (reason == DLL_PROCESS_ATTACH) {
    mermaid::gModuleInstance = instance;
  }
  return module.DllMain(reason, reserved);
}
STDAPI DllCanUnloadNow() { return module.DllCanUnloadNow(); }
STDAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** object) {
  return module.DllGetClassObject(clsid, iid, object);
}

namespace {
using namespace mermaid;
std::wstring GuidString(REFGUID guid) {
  wchar_t text[40]{};
  StringFromGUID2(guid, text, 40);
  return text;
}
void SetString(const std::wstring& path, const wchar_t* name, const std::wstring& value) {
  ATL::CRegKey key;
  Check(HRESULT_FROM_WIN32(key.Create(HKEY_CURRENT_USER, path.c_str())), "Cannot register the add-in for this user");
  Check(HRESULT_FROM_WIN32(key.SetStringValue(name, value.c_str())), "Cannot write the add-in registration");
}
void RegisterClass(REFCLSID clsid, const wchar_t* progId, const std::wstring& path, bool control) {
  const auto base = L"Software\\Classes\\CLSID\\" + GuidString(clsid);
  SetString(base, nullptr, progId);
  SetString(base + L"\\InprocServer32", nullptr, path);
  SetString(base + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
  SetString(base + L"\\ProgID", nullptr, progId);
  SetString(std::wstring(L"Software\\Classes\\") + progId + L"\\CLSID", nullptr, GuidString(clsid));
  if (control) {
    SetString(base + L"\\Control", nullptr, L"");
    SetString(base + L"\\MiscStatus\\1", nullptr, L"131473");
  }
}
void Unregister() {
  // Only our own exact keys, in this process's registry view.
  for (const auto* host : {L"Word", L"Excel", L"PowerPoint"}) {
    const auto key = std::wstring(L"Software\\Microsoft\\Office\\") + host + L"\\Addins\\" + kAddinProgId;
    RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
  }
  for (const auto& clsid : {CLSID_MermaidAddin, CLSID_MermaidPane}) {
    const auto key = L"Software\\Classes\\CLSID\\" + GuidString(clsid);
    RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
  }
  for (const auto* progId : {kAddinProgId, kPaneProgId}) {
    const auto key = std::wstring(L"Software\\Classes\\") + progId;
    RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
  }
}
}
STDAPI DllRegisterServer() {
  try {
    wchar_t path[32768]{};
    const auto size = GetModuleFileNameW(mermaid::gModuleInstance, path, 32768);
    if (!size || size >= 32768) return E_FAIL;
    RegisterClass(CLSID_MermaidAddin, kAddinProgId, path, false);
    RegisterClass(CLSID_MermaidPane, kPaneProgId, path, true);
    for (const auto* host : {L"Word", L"Excel", L"PowerPoint"}) {
      const auto addinKey = std::wstring(L"Software\\Microsoft\\Office\\") + host + L"\\Addins\\" + kAddinProgId;
      SetString(addinKey, L"FriendlyName", L"Graphloom");
      SetString(addinKey, L"Description", L"Create, preview, and re-edit Mermaid diagrams in Office, with source saved in your documents");
      ATL::CRegKey key;
      Check(HRESULT_FROM_WIN32(key.Open(HKEY_CURRENT_USER, addinKey.c_str(), KEY_SET_VALUE)), "Cannot configure add-in startup");
      Check(HRESULT_FROM_WIN32(key.SetDWORDValue(L"LoadBehavior", 3)), "Cannot configure add-in startup");
    }
    return S_OK;
  } catch (...) { return SELFREG_E_CLASS; }
}
STDAPI DllUnregisterServer() { Unregister(); return S_OK; }
