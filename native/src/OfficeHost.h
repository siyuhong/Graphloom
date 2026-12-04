#pragma once
#include "Protocol.h"

namespace mermaid {
class OfficeHost {
public:
  OfficeHost(IDispatch* application, IDispatch* window);
  Json Handle(const std::string& method, const Json& params);
  const std::string& Name() const { return name_; }
private:
  struct Target {
    CComPtr<IDispatch> document, surface, range, image;
    std::string identity, source;
    Json geometry = Json::object();
    double left = 36, top = 36;
    ULONGLONG created = 0;
  };
  Target Inspect(bool requireActive);
  std::optional<std::string> ReadSource(IDispatch* image);
  void WriteSource(IDispatch* image, const std::string& source);
  std::string Identity(const Target& view, IDispatch* image);
  Json Selection(const Target& view);
  Json Dimensions(const Target& target);
  Json Capture(const Json& expected);
  Json Insert(const Json& params);
  void Validate(const Target& target);
  void Prune();
  Target& Resolve(const Json& params);
  CComPtr<IDispatch> application_, window_, sessionDocument_;
  std::string name_, sessionId_, documentName_;
  std::map<std::string, Target> targets_;
  Receipts receipts_;
  bool writing_ = false;
};
} // namespace mermaid
