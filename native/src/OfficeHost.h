#pragma once
#include "Protocol.h"

namespace mermaid {
class OfficeHost {
public:
  OfficeHost(IDispatch* application, IDispatch* window);
  // editorFocused: the editor owns the keyboard focus, so the document must not be read.
  Json Handle(const std::string& method, const Json& params, bool editorFocused = false);
  // Word requires document focus. Synchronize also returns unchanged snapshots
  // for pane recovery or failed notification delivery. Otherwise a value means a change;
  // JSON null means deselection, while nullopt means unchanged or unavailable.
  std::optional<Json> RefreshSelection(bool synchronize = false);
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
  Json SelectedImage();
  std::string SelectionKey();
  std::optional<std::string> ReadSource(IDispatch* image);
  void WriteSource(IDispatch* image, const std::string& source);
  std::string Identity(const Target& view, IDispatch* image);
  std::string DescribeImage(IDispatch* image);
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
  // Last selection snapshot; Word also tracks a cheap range key between full reads.
  Json selection_;
  Json draft_; // In-memory recovery for this pane; never written to the profile or document.
  std::string selectionKey_;
  ULONGLONG selectionAt_ = 0;
  bool selectionCached_ = false;
};
} // namespace mermaid
