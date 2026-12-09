#include "Protocol.h"
#include <wincrypt.h>
#include <shlwapi.h>
#include <xmllite.h>
#include <array>
#include <cmath>

namespace mermaid {
std::string NewId() {
  GUID guid{};
  Check(CoCreateGuid(&guid), "Could not create an object identity");
  wchar_t value[40]{};
  StringFromGUID2(guid, value, 40);
  return Utf8(value);
}
Json ParseRequest(const std::string& message) {
  if (message.size() > kMaxMessageBytes) throw std::runtime_error("The diagram is too large.");
  auto request = Json::parse(message);
  if (!request.is_object() || request.value("protocol", 0) != 1 ||
      !request.contains("id") || !request["id"].is_string() ||
      request["id"].get<std::string>().size() > 80 ||
      !request.contains("method") || !request["method"].is_string() ||
      !request.contains("params") || !request["params"].is_object()) {
    throw std::runtime_error("Invalid native protocol request.");
  }
  static const std::unordered_set<std::string> allowed = {
    "initialize", "saveDraft", "getSelectedImage", "captureTarget", "getPageDimensions", "insertImage", "releaseTarget"
  };
  if (!allowed.count(request["method"].get<std::string>())) {
    throw std::runtime_error("Unknown native operation.");
  }
  return request;
}
static void ValidateSource(const std::string& code) {
  if (code.empty() || code.size() > kMaxSourceBytes) throw std::runtime_error("Invalid Mermaid source size.");
  Wide(code); // Reject malformed UTF-8 instead of silently replacing characters.
}
Json ValidateDraft(const Json& draft) {
  const auto code = draft.at("code").get<std::string>();
  if (code.size() > kMaxSourceBytes) throw std::runtime_error("The draft is too large.");
  Wide(code); // An empty editor is a valid draft, unlike an inserted diagram.
  const auto theme = draft.at("theme").get<std::string>();
  const auto format = draft.at("format").get<std::string>();
  if ((theme != "default" && theme != "dark" && theme != "forest" && theme != "neutral") ||
      (format != "png" && format != "svg")) throw std::runtime_error("Invalid draft settings.");
  Json loaded = nullptr;
  if (draft.contains("loadedImage") && !draft["loadedImage"].is_null()) {
    const auto id = draft["loadedImage"].at("id").get<std::string>();
    const auto source = draft["loadedImage"].at("code").get<std::string>();
    if (id.empty() || id.size() > 512) throw std::runtime_error("Invalid draft image identity.");
    Wide(id);
    ValidateSource(source);
    loaded = {{"id", id}, {"code", source}};
  }
  return {{"code", code}, {"theme", theme}, {"format", format}, {"loadedImage", loaded}};
}
std::string EncodeSource(const std::string& code) {
  ValidateSource(code);
  // JSON escapes tabs/CRLF before Office can normalize alternative text.
  // Store the versioned source on the drawing, not in image bytes.
  return "MermaidSource:v1:" + Json({{"code", code}}).dump();
}
std::optional<std::string> DecodeSource(const std::string& metadata) {
  constexpr char prefix[] = "MermaidSource:v1:";
  if (metadata.size() > kMaxSourceBytes * 6 + 100 || metadata.rfind(prefix, 0) != 0) return {};
  try {
    const auto json = Json::parse(metadata.substr(sizeof(prefix) - 1));
    const auto code = json.at("code").get<std::string>();
    ValidateSource(code);
    return code;
  } catch (...) { return {}; }
}
std::vector<unsigned char> DecodePng(const std::string& base64) {
  if (base64.empty() || base64.size() > 32 * 1024 * 1024 || base64.size() % 4)
    throw std::runtime_error("Invalid PNG size.");
  if (base64.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=") != std::string::npos)
    throw std::runtime_error("Invalid PNG encoding.");
  DWORD size = 0;
  const auto flags = CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT;
  if (!CryptStringToBinaryA(base64.c_str(), static_cast<DWORD>(base64.size()), flags, nullptr, &size, nullptr, nullptr))
    throw std::runtime_error("Invalid PNG encoding.");
  std::vector<unsigned char> bytes(size);
  if (!CryptStringToBinaryA(base64.c_str(), static_cast<DWORD>(base64.size()), flags, bytes.data(), &size, nullptr, nullptr))
    throw std::runtime_error("Invalid PNG encoding.");
  constexpr std::array<unsigned char, 8> signature = {137, 80, 78, 71, 13, 10, 26, 10};
  if (size < 33 || !std::equal(signature.begin(), signature.end(), bytes.begin()) ||
      memcmp(bytes.data() + 12, "IHDR", 4) != 0) throw std::runtime_error("Expected a PNG image.");
  auto read32 = [&bytes](size_t at) {
    return (static_cast<uint32_t>(bytes[at]) << 24) | (static_cast<uint32_t>(bytes[at + 1]) << 16) |
      (static_cast<uint32_t>(bytes[at + 2]) << 8) | bytes[at + 3];
  };
  const auto width = read32(16), height = read32(20);
  if (!width || !height || width > 16384 || height > 16384 ||
      static_cast<uint64_t>(width) * height > 64000000) throw std::runtime_error("PNG dimensions are too large.");
  return bytes;
}
std::vector<unsigned char> DecodeSvg(const std::string& svg) {
  if (svg.empty() || svg.size() > kMaxSvgBytes) throw std::runtime_error("Invalid SVG size.");
  Wide(svg); // The bridge and the temporary SVG file both use UTF-8.
  CComPtr<IStream> stream;
  stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(svg.data()), static_cast<UINT>(svg.size())));
  if (!stream) throw std::runtime_error("Could not read the SVG image.");
  CComPtr<IXmlReader> reader;
  Check(CreateXmlReader(__uuidof(IXmlReader), reinterpret_cast<void**>(&reader), nullptr), "Could not inspect SVG XML");
  Check(reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit), "Could not disable SVG DTDs");
  Check(reader->SetProperty(XmlReaderProperty_MaxElementDepth, 256), "Could not limit SVG nesting");
  Check(reader->SetInput(stream), "Could not read SVG XML");
  bool rootSeen = false;
  XmlNodeType type;
  HRESULT status;
  while ((status = reader->Read(&type)) == S_OK) {
    if (type == XmlNodeType_ProcessingInstruction)
      throw std::runtime_error("SVG processing instructions are not supported.");
    if (type != XmlNodeType_Element) continue;
    const wchar_t* name = nullptr;
    Check(reader->GetLocalName(&name, nullptr), "Invalid SVG element");
    if (!rootSeen) {
      const wchar_t* ns = nullptr;
      Check(reader->GetNamespaceUri(&ns, nullptr), "Invalid SVG namespace");
      if (wcscmp(name, L"svg") || wcscmp(ns, L"http://www.w3.org/2000/svg"))
        throw std::runtime_error("Expected an SVG image.");
      rootSeen = true;
    }
    if (!wcscmp(name, L"script") || !wcscmp(name, L"foreignObject"))
      throw std::runtime_error("SVG must contain only exportable diagram content.");
  }
  Check(status, "Invalid SVG XML");
  if (!rootSeen) throw std::runtime_error("Expected an SVG image.");
  return {svg.begin(), svg.end()};
}
bool IsTrustedPage(const std::wstring& uri) {
  return uri == L"https://mermaid.office.local/index.html";
}
std::string Receipts::Issue(ULONGLONG now) {
  for (auto it = issued_.begin(); it != issued_.end();) {
    if (now - it->second > 120000) it = issued_.erase(it);
    else ++it;
  }
  if (issued_.size() >= 16) throw std::runtime_error("Too many pending Office operations.");
  const auto id = NewId();
  issued_[id] = now;
  return id;
}
void Receipts::Require(const std::string& token, ULONGLONG now) const {
  const auto it = issued_.find(token);
  if (it == issued_.end() || now - it->second > 120000)
    throw std::runtime_error("The insertion target expired. Select the diagram and try again.");
}
void Receipts::Consume(const std::string& token, ULONGLONG now) {
  Require(token, now);
  issued_.erase(token);
}
} // namespace mermaid
