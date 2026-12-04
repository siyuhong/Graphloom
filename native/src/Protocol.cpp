#include "Protocol.h"
#include <wincrypt.h>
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
    "initialize", "getSelectedImage", "captureTarget", "getPageDimensions", "insertImage", "releaseTarget"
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
std::string EncodeSource(const std::string& code) {
  ValidateSource(code);
  return "MermaidSource:v1:" + Json({{"code", code}}).dump();
}
std::optional<std::string> DecodeSource(const std::string& metadata) {
  constexpr char prefix[] = "MermaidSource:v1:";
  if (metadata.empty() || metadata.size() > kMaxSourceBytes * 6 + 100) return {};
  try {
    if (metadata.rfind("MermaidSource:", 0) != 0) {
      ValidateSource(metadata);
      return metadata; // Legacy Word metadata.
    }
    if (metadata.rfind(prefix, 0) != 0) return {};
    const auto json = Json::parse(metadata.substr(sizeof(prefix) - 1));
    const auto code = json.at("code").get<std::string>();
    ValidateSource(code);
    return code;
  } catch (...) { return {}; }
}
std::vector<std::string> EncodeTags(const std::string& code) {
  ValidateSource(code);
  constexpr char digits[] = "0123456789ABCDEF";
  std::string hex;
  hex.reserve(code.size() * 2);
  for (unsigned char byte : code) {
    hex += digits[byte >> 4];
    hex += digits[byte & 15];
  }
  std::vector<std::string> chunks;
  for (size_t i = 0; i < hex.size(); i += kTagChunkSize) chunks.push_back(hex.substr(i, kTagChunkSize));
  return chunks;
}
std::string DecodeTags(const std::vector<std::string>& tags) {
  if (tags.empty() || tags.size() > (kMaxSourceBytes * 2 + kTagChunkSize - 1) / kTagChunkSize)
    throw std::runtime_error("Invalid Mermaid tag count.");
  auto digit = [](char ch) -> unsigned char {
    if (ch >= '0' && ch <= '9') return static_cast<unsigned char>(ch - '0');
    if (ch >= 'A' && ch <= 'F') return static_cast<unsigned char>(ch - 'A' + 10);
    throw std::runtime_error("Invalid Mermaid source tag.");
  };
  std::string source;
  for (const auto& chunk : tags) {
    if (chunk.empty() || chunk.size() > kTagChunkSize || chunk.size() % 2)
      throw std::runtime_error("Incomplete Mermaid source tags.");
    for (size_t i = 0; i < chunk.size(); i += 2)
      source += static_cast<char>((digit(chunk[i]) << 4) | digit(chunk[i + 1]));
  }
  ValidateSource(source);
  return source;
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
