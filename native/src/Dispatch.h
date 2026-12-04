#pragma once
#include <atlbase.h>
#include <atlcom.h>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace mermaid {
using ATL::CComBSTR;
using ATL::CComPtr;
using ATL::CComQIPtr;
using ATL::CComVariant;

inline std::string Utf8(const std::wstring& value) {
  if (value.empty()) return {};
  const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
    static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
  if (!size) throw std::runtime_error("Invalid Unicode text.");
  std::string result(size, '\0');
  WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
    static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
  return result;
}
inline std::wstring Wide(const std::string& value) {
  if (value.empty()) return {};
  const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
    value.data(), static_cast<int>(value.size()), nullptr, 0);
  if (!size) throw std::runtime_error("Invalid UTF-8 text.");
  std::wstring result(size, L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
    static_cast<int>(value.size()), result.data(), size);
  return result;
}
inline void Check(HRESULT hr, const char* message) {
  if (FAILED(hr)) {
    char code[16]{};
    sprintf_s(code, "0x%08lX", static_cast<unsigned long>(hr));
    throw std::runtime_error(std::string(message) + " (" + code + ")");
  }
}
inline bool SameObject(IUnknown* left, IUnknown* right) {
  if (!left || !right) return left == right;
  CComPtr<IUnknown> a, b;
  if (FAILED(left->QueryInterface(IID_PPV_ARGS(&a))) ||
      FAILED(right->QueryInterface(IID_PPV_ARGS(&b)))) return false;
  return a == b;
}
inline CComVariant Missing() {
  CComVariant value;
  value.vt = VT_ERROR;
  value.scode = DISP_E_PARAMNOTFOUND;
  return value;
}
inline CComVariant Invoke(IDispatch* object, const wchar_t* name, WORD flags,
                         std::vector<CComVariant> args = {}) {
  if (!object) throw std::runtime_error("The Office object is no longer available.");
  DISPID id;
  auto member = const_cast<LPOLESTR>(name);
  Check(object->GetIDsOfNames(IID_NULL, &member, 1, LOCALE_USER_DEFAULT, &id),
    "Office does not expose the requested operation");
  std::reverse(args.begin(), args.end());
  DISPID named = DISPID_PROPERTYPUT;
  DISPPARAMS params{};
  params.rgvarg = args.data();
  params.cArgs = static_cast<UINT>(args.size());
  if (flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) {
    params.rgdispidNamedArgs = &named;
    params.cNamedArgs = 1;
  }
  CComVariant result;
  EXCEPINFO exception{};
  UINT argError = 0;
  const auto hr = object->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, flags,
    &params, &result, &exception, &argError);
  if (exception.pfnDeferredFillIn) exception.pfnDeferredFillIn(&exception);
  const auto description = exception.bstrDescription
    ? Utf8(exception.bstrDescription) : std::string();
  SysFreeString(exception.bstrDescription);
  SysFreeString(exception.bstrSource);
  SysFreeString(exception.bstrHelpFile);
  if (FAILED(hr)) {
    const auto context = Utf8(name) + ": " + (description.empty() ? "Office operation failed" : description);
    Check(hr, context.c_str());
  }
  return result;
}
inline CComVariant Get(IDispatch* object, const wchar_t* name,
                       std::vector<CComVariant> args = {}) {
  return Invoke(object, name, DISPATCH_PROPERTYGET, std::move(args));
}
inline CComVariant Call(IDispatch* object, const wchar_t* name,
                        std::vector<CComVariant> args = {}) {
  return Invoke(object, name, DISPATCH_METHOD, std::move(args));
}
inline void Put(IDispatch* object, const wchar_t* name, CComVariant value) {
  Invoke(object, name, DISPATCH_PROPERTYPUT, {value});
}
inline CComPtr<IDispatch> Object(const CComVariant& value) {
  CComPtr<IDispatch> result;
  if (value.vt == VT_DISPATCH) result = value.pdispVal;
  else if (value.vt == VT_UNKNOWN && value.punkVal) value.punkVal->QueryInterface(&result);
  if (!result) throw std::runtime_error("Office returned no document object.");
  return result;
}
inline std::wstring Text(CComVariant value) {
  Check(value.ChangeType(VT_BSTR), "Office returned invalid text");
  return value.bstrVal ? std::wstring(value.bstrVal, SysStringLen(value.bstrVal)) : L"";
}
inline double Number(CComVariant value) {
  Check(value.ChangeType(VT_R8), "Office returned an invalid number");
  return value.dblVal;
}
inline CComPtr<IDispatch> Child(IDispatch* object, const wchar_t* name) {
  return Object(Get(object, name));
}
inline CComPtr<IDispatch> Item(IDispatch* collection, LONG index) {
  // Word collections expose Item as a method; Excel collections expose a property.
  try { return Object(Call(collection, L"Item", {CComVariant(index)})); }
  catch (...) { return Object(Get(collection, L"Item", {CComVariant(index)})); }
}
inline bool SameWindow(IDispatch* left, IDispatch* right) {
  if (SameObject(left, right)) return true;
  return Number(Get(left, L"Hwnd")) == Number(Get(right, L"Hwnd"));
}
} // namespace mermaid
