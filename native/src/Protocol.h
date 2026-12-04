#pragma once
#include "Dispatch.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <unordered_set>

namespace mermaid {
using Json = nlohmann::json;
inline constexpr size_t kMaxSourceBytes = 256 * 1024;
inline constexpr size_t kMaxMessageBytes = 36 * 1024 * 1024;
inline constexpr size_t kTagChunkSize = 200;
inline constexpr wchar_t kImageTitle[] = L"Mermaid Diagram";
inline constexpr char kOrigin[] = "https://mermaid.office.local";
std::string NewId();
Json ParseRequest(const std::string& message);
std::string EncodeSource(const std::string& code);
std::optional<std::string> DecodeSource(const std::string& metadata);
std::vector<std::string> EncodeTags(const std::string& code);
std::string DecodeTags(const std::vector<std::string>& tags);
std::vector<unsigned char> DecodePng(const std::string& base64);
bool IsTrustedPage(const std::wstring& uri);

// One-use, expiring capabilities. Never identify a write target by UI selection.
class Receipts {
public:
  std::string Issue(ULONGLONG now);
  void Require(const std::string& token, ULONGLONG now) const;
  void Consume(const std::string& token, ULONGLONG now);
  void Erase(const std::string& token) { issued_.erase(token); }
  void Clear() { issued_.clear(); }
private:
  std::map<std::string, ULONGLONG> issued_;
};
} // namespace mermaid
