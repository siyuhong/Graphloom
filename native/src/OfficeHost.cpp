#include "OfficeHost.h"
#include <filesystem>
#include <regex>
#include <cmath>

namespace mermaid {
namespace {
class TempPng {
public:
  explicit TempPng(const std::vector<unsigned char>& bytes) {
    wchar_t folder[MAX_PATH + 1]{};
    if (!GetTempPathW(MAX_PATH, folder)) throw std::runtime_error("No temporary folder is available.");
    path_ = std::filesystem::path(folder) / (L"MermaidOffice-" + Wide(NewId()) + L".png");
    const HANDLE file = CreateFileW(path_.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
      nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Could not create the diagram image.");
    DWORD written = 0;
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != FALSE;
    CloseHandle(file);
    if (!ok || written != bytes.size()) {
      DeleteFileW(path_.c_str());
      throw std::runtime_error("Could not write the diagram image.");
    }
  }
  ~TempPng() { DeleteFileW(path_.c_str()); }
  const wchar_t* Path() const { return path_.c_str(); }
private:
  std::filesystem::path path_;
};
bool Contains(IDispatch* collection, IDispatch* target, const wchar_t* key) {
  const auto count = static_cast<LONG>(Number(Get(collection, L"Count")));
  const auto identity = Text(Get(target, key));
  for (LONG i = 1; i <= count; ++i) {
    const auto item = Item(collection, i);
    if (SameObject(item, target) || Text(Get(item, key)) == identity) return true;
  }
  return false;
}
void BestEffortDelete(IDispatch* object) noexcept {
  try { if (object) Call(object, L"Delete"); } catch (...) {}
}
std::wstring Tag(IDispatch* tags, const wchar_t* key) {
  return Text(Call(tags, L"Item", {CComVariant(key)}));
}
}

OfficeHost::OfficeHost(IDispatch* application, IDispatch* window)
    : application_(application), window_(window), sessionId_(NewId()) {
  const auto appName = Text(Get(application_, L"Name"));
  if (appName.find(L"Word") != std::wstring::npos) name_ = "Word";
  else if (appName.find(L"Excel") != std::wstring::npos) name_ = "Excel";
  else if (appName.find(L"PowerPoint") != std::wstring::npos) name_ = "PowerPoint";
  else throw std::runtime_error("This application is not supported.");
}

std::optional<std::string> OfficeHost::ReadSource(IDispatch* image) {
  if (name_ != "PowerPoint") {
    if (Text(Get(image, L"Title")) != kImageTitle) return {};
    return DecodeSource(Utf8(Text(Get(image, L"AlternativeText"))));
  }
  const auto tags = Child(image, L"Tags");
  const auto countText = Tag(tags, L"MERMAID_SOURCE_COUNT");
  if (countText.empty()) return {};
  try {
    size_t parsed = 0;
    const auto count = std::stoul(countText, &parsed);
    if (parsed != countText.size() || !count || count > (kMaxSourceBytes * 2 + 199) / 200) return {};
    std::vector<std::string> chunks;
    for (unsigned long i = 0; i < count; ++i) {
      const auto key = L"MERMAID_SOURCE_" + std::to_wstring(i);
      chunks.push_back(Utf8(Tag(tags, key.c_str())));
    }
    return DecodeTags(chunks);
  } catch (...) { return {}; }
}

void OfficeHost::WriteSource(IDispatch* image, const std::string& source) {
  Put(image, L"Title", CComVariant(kImageTitle));
  if (name_ != "PowerPoint") {
    Put(image, L"AlternativeText", CComVariant(Wide(EncodeSource(source)).c_str()));
  } else {
    const auto tags = Child(image, L"Tags");
    const auto chunks = EncodeTags(source);
    for (size_t i = 0; i < chunks.size(); ++i) {
      const auto key = L"MERMAID_SOURCE_" + std::to_wstring(i);
      Call(tags, L"Add", {CComVariant(key.c_str()), CComVariant(Wide(chunks[i]).c_str())});
    }
    Call(tags, L"Add", {CComVariant(L"MERMAID_SOURCE_COUNT"),
      CComVariant(std::to_wstring(chunks.size()).c_str())});
    Put(image, L"AlternativeText", CComVariant(L"Mermaid diagram. Open Mermaid Editor to edit its source."));
  }
  const auto readback = ReadSource(image);
  if (!readback || *readback != source) throw std::runtime_error("Office did not preserve the Mermaid source.");
}

OfficeHost::Target OfficeHost::Inspect(bool requireActive) {
  if (requireActive && !SameWindow(Child(application_, L"ActiveWindow"), window_))
    throw std::runtime_error("Return to this document window before editing its diagram.");
  Target view;
  if (name_ == "Word") {
    view.document = Child(window_, L"Document");
    const auto selection = Child(window_, L"Selection");
    view.range = Child(Child(selection, L"Range"), L"Duplicate");
    const auto pictures = Child(view.range, L"InlineShapes");
    if (Number(Get(pictures, L"Count")) == 1) view.image = Item(pictures, 1);
  } else if (name_ == "Excel") {
    view.surface = Child(window_, L"ActiveSheet");
    // Reject chart sheets: they cannot receive worksheet images at a cell.
    if (Number(Get(view.surface, L"Type")) != -4167) throw std::runtime_error("Select a worksheet to insert a diagram.");
    view.document = Child(view.surface, L"Parent");
    const auto cell = Child(application_, L"ActiveCell");
    view.left = Number(Get(cell, L"Left"));
    view.top = Number(Get(cell, L"Top"));
    try {
      const auto shapes = Child(Child(application_, L"Selection"), L"ShapeRange");
      if (Number(Get(shapes, L"Count")) == 1) view.image = Item(shapes, 1);
    } catch (...) { /* A cell selection has no ShapeRange. */ }
  } else {
    view.document = Child(window_, L"Presentation");
    if (Number(Get(window_, L"ViewType")) != 9) throw std::runtime_error("Switch PowerPoint to Normal view first.");
    view.surface = Child(Child(window_, L"View"), L"Slide");
    const auto selection = Child(window_, L"Selection");
    if (Number(Get(selection, L"Type")) == 2) {
      const auto shapes = Child(selection, L"ShapeRange");
      if (Number(Get(shapes, L"Count")) == 1) view.image = Item(shapes, 1);
    }
  }
  const auto documentName = Utf8(Text(Get(view.document, L"FullName")));
  if (documentName_ != documentName || !sessionDocument_) {
    sessionDocument_ = view.document;
    documentName_ = documentName;
    sessionId_ = NewId();
    targets_.clear();
    receipts_.Clear();
  }
  if (view.image) {
    const auto source = ReadSource(view.image);
    if (source) {
      view.source = *source;
      view.identity = Identity(view, view.image);
    } else view.image.Release();
  }
  return view;
}

std::string OfficeHost::Identity(const Target& view, IDispatch* image) {
  if (name_ == "Word") {
    const auto range = Child(image, L"Range");
    const auto xml = Text(Get(range, L"WordOpenXML"));
    static const std::wregex docPr(L"<(?:[A-Za-z0-9_]+:)?docPr\\b[^>]*\\bid=\"([^\"]+)\"");
    std::wsmatch match;
    const auto drawingId = std::regex_search(xml, match, docPr) ? Utf8(match[1].str()) : "range";
    return sessionId_ + ":" + drawingId + ":" + std::to_string(static_cast<long>(Number(Get(range, L"StoryType")))) +
      ":" + std::to_string(static_cast<long>(Number(Get(range, L"Start"))));
  }
  const auto surfaceId = name_ == "Excel" ? Utf8(Text(Get(view.surface, L"CodeName")))
    : std::to_string(static_cast<long>(Number(Get(view.surface, L"SlideID"))));
  return sessionId_ + ":" + surfaceId + ":" + std::to_string(static_cast<long>(Number(Get(image, L"ID"))));
}
Json OfficeHost::Selection(const Target& view) {
  if (!view.image) return nullptr;
  return {{"id", view.identity}, {"code", view.source}, {"provider", "native-com"}};
}
Json OfficeHost::Dimensions(const Target& target) {
  if (name_ == "Word") {
    const auto setup = Child(target.range, L"PageSetup");
    return {{"pageWidth", Number(Get(setup, L"PageWidth"))}, {"pageHeight", Number(Get(setup, L"PageHeight"))},
      {"marginLeft", Number(Get(setup, L"LeftMargin"))}, {"marginRight", Number(Get(setup, L"RightMargin"))},
      {"marginTop", Number(Get(setup, L"TopMargin"))}, {"marginBottom", Number(Get(setup, L"BottomMargin"))}};
  }
  if (name_ == "PowerPoint") {
    const auto setup = Child(target.document, L"PageSetup");
    return {{"pageWidth", Number(Get(setup, L"SlideWidth"))}, {"pageHeight", Number(Get(setup, L"SlideHeight"))},
      {"marginLeft", 36}, {"marginRight", 36}, {"marginTop", 36}, {"marginBottom", 36}};
  }
  return {{"pageWidth", 504}, {"pageHeight", 360}, {"marginLeft", 36}, {"marginRight", 36},
    {"marginTop", 36}, {"marginBottom", 36}};
}
Json OfficeHost::Capture(const Json& expected) {
  auto target = Inspect(true);
  if ((expected.is_null() && target.image) || (!expected.is_null() &&
      (!target.image || expected.at("id") != target.identity || expected.at("code") != target.source))) {
    throw std::runtime_error("The selected diagram changed. Select it again before updating.");
  }
  if (target.image) {
    for (const auto* property : {L"Width", L"Height"}) target.geometry[Utf8(property)] = Number(Get(target.image, property));
    if (name_ != "Word") {
      for (const auto* property : {L"Left", L"Top", L"Rotation", L"ZOrderPosition"})
        target.geometry[Utf8(property)] = Number(Get(target.image, property));
      target.geometry["Name"] = Utf8(Text(Get(target.image, L"Name")));
      if (name_ == "Excel") target.geometry["Placement"] = Number(Get(target.image, L"Placement"));
    }
  }
  // A new Word diagram is inserted after the selection, never over arbitrary text.
  if (name_ == "Word") {
    if (target.image) target.range = Child(Child(target.image, L"Range"), L"Duplicate");
    Call(target.range, L"Collapse", {CComVariant(target.image ? 1L : 0L)});
  }
  target.created = GetTickCount64();
  const auto token = receipts_.Issue(target.created);
  targets_[token] = target;
  return {{"token", token}, {"provider", "native-com"}};
}
void OfficeHost::Prune() {
  const auto now = GetTickCount64();
  for (auto it = targets_.begin(); it != targets_.end();) {
    if (now - it->second.created > 120000) {
      receipts_.Erase(it->first);
      it = targets_.erase(it);
    } else ++it;
  }
}
OfficeHost::Target& OfficeHost::Resolve(const Json& params) {
  const auto& receipt = params.at("target");
  if (receipt.at("provider") != "native-com") throw std::runtime_error("Invalid insertion provider.");
  const auto token = receipt.at("token").get<std::string>();
  receipts_.Require(token, GetTickCount64());
  const auto it = targets_.find(token);
  if (it == targets_.end()) throw std::runtime_error("The document target expired.");
  return it->second;
}
void OfficeHost::Validate(const Target& target) {
  const auto collection = Child(application_, name_ == "Word" ? L"Documents" : name_ == "Excel" ? L"Workbooks" : L"Presentations");
  if (!Contains(collection, target.document, L"FullName")) throw std::runtime_error("The target document was closed.");
  if (name_ != "Word") {
    const auto surfaces = Child(target.document, name_ == "Excel" ? L"Worksheets" : L"Slides");
    if (!Contains(surfaces, target.surface, name_ == "Excel" ? L"CodeName" : L"SlideID"))
      throw std::runtime_error("The target worksheet or slide was deleted.");
  }
  if (target.image) {
    if (Identity(target, target.image) != target.identity)
      throw std::runtime_error("The original diagram moved or was replaced. Select it again before updating.");
    if (name_ == "Word") {
      const auto range = Child(target.image, L"Range");
      if (Number(Get(Child(range, L"InlineShapes"), L"Count")) != 1)
        throw std::runtime_error("The original diagram was removed.");
    } else if (!Contains(Child(target.surface, L"Shapes"), target.image, L"ID")) {
      throw std::runtime_error("The original diagram was removed.");
    }
    if (ReadSource(target.image) != std::optional<std::string>(target.source))
      throw std::runtime_error("The original diagram was changed. Select it again before updating.");
  }
}
Json OfficeHost::Insert(const Json& params) {
  // Consume BEFORE any COM mutation; even failures or duplicate messages cannot replay.
  auto target = Resolve(params);
  const auto token = params.at("target").at("token").get<std::string>();
  receipts_.Consume(token, GetTickCount64());
  targets_.erase(token);
  const auto source = params.at("code").get<std::string>();
  EncodeSource(source);
  const auto bytes = DecodePng(params.at("pngBase64").get<std::string>());
  double width = params.at("width").get<double>(), height = params.at("height").get<double>();
  if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0 || width > 10000 || height > 10000)
    throw std::runtime_error("Invalid image dimensions.");
  Validate(target);
  if (target.image) {
    // Reuse the user's occupied area without stretching a changed diagram ratio.
    const double scale = std::min(target.geometry.at("Width").get<double>() / width,
      target.geometry.at("Height").get<double>() / height);
    width *= scale;
    height *= scale;
  }
  TempPng file(bytes);
  CComPtr<IDispatch> inserted;
  try {
    if (name_ == "Word") {
      // Reacquire the anchor after validation: a live Range may move while rendering.
      if (target.image) {
        target.range = Child(Child(target.image, L"Range"), L"Duplicate");
        Call(target.range, L"Collapse", {CComVariant(1L)});
      }
      inserted = Object(Call(Child(target.document, L"InlineShapes"), L"AddPicture",
        {CComVariant(file.Path()), CComVariant(false), CComVariant(true), CComVariant(target.range)}));
    } else {
      const auto left = target.image ? target.geometry.at("Left").get<double>() : target.left;
      const auto top = target.image ? target.geometry.at("Top").get<double>() : target.top;
      inserted = Object(Call(Child(target.surface, L"Shapes"), L"AddPicture",
        {CComVariant(file.Path()), CComVariant(0L), CComVariant(-1L), CComVariant(left), CComVariant(top),
          CComVariant(width), CComVariant(height)}));
    }
    Put(inserted, L"LockAspectRatio", CComVariant(0L));
    Put(inserted, L"Width", CComVariant(width));
    Put(inserted, L"Height", CComVariant(height));
    Put(inserted, L"LockAspectRatio", CComVariant(-1L));
    if (target.image && name_ != "Word") {
      Put(inserted, L"Rotation", CComVariant(target.geometry.at("Rotation").get<double>()));
      if (name_ == "Excel") Put(inserted, L"Placement", CComVariant(static_cast<LONG>(target.geometry.at("Placement").get<double>())));
      Call(inserted, L"ZOrder", {CComVariant(1L)}); // msoSendToBack
      const auto position = static_cast<int>(target.geometry.at("ZOrderPosition").get<double>());
      for (int i = 1; i < position; ++i) Call(inserted, L"ZOrder", {CComVariant(2L)});
    }
    WriteSource(inserted, source);
    if (target.image) Call(target.image, L"Delete");
  } catch (...) {
    BestEffortDelete(inserted);
    throw;
  }
  // The write is committed. Selection/name failures must NOT report a failed write.
  try {
    if (target.image && name_ != "Word")
      Put(inserted, L"Name", CComVariant(Wide(target.geometry.at("Name").get<std::string>()).c_str()));
    if (SameWindow(Child(application_, L"ActiveWindow"), window_)) Call(inserted, L"Select");
  } catch (...) {}
  target.image = inserted;
  target.source = source;
  try { target.identity = Identity(target, inserted); }
  catch (...) { return nullptr; }
  return Selection(target);
}
Json OfficeHost::Handle(const std::string& method, const Json& params) {
  if (writing_) throw std::runtime_error("An Office update is already in progress.");
  Prune();
  if (method == "initialize") return {{"protocol", 1}, {"host", name_}, {"formats", {"png"}}};
  if (method == "getSelectedImage") {
    const auto documents = Child(application_, name_ == "Word" ? L"Documents" : name_ == "Excel" ? L"Workbooks" : L"Presentations");
    if (Number(Get(documents, L"Count")) == 0) return nullptr;
    if (!SameWindow(Child(application_, L"ActiveWindow"), window_))
      throw std::runtime_error("This document window is inactive.");
    return Selection(Inspect(true));
  }
  if (method == "captureTarget") return Capture(params.at("expected"));
  if (method == "getPageDimensions") return Dimensions(params.contains("target") ? Resolve(params) : Inspect(true));
  if (method == "releaseTarget") {
    const auto token = params.at("target").at("token").get<std::string>();
    receipts_.Erase(token);
    targets_.erase(token);
    return nullptr;
  }
  if (method == "insertImage") {
    struct WritingGuard {
      bool& flag;
      explicit WritingGuard(bool& value) : flag(value) { flag = true; }
      ~WritingGuard() { flag = false; }
    } guard(writing_);
    return Insert(params);
  }
  throw std::runtime_error("Unknown native operation.");
}
} // namespace mermaid
