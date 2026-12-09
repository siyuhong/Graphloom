#include "OfficeHost.h"
#include <filesystem>
#include <fstream>
#include <regex>
#include <cmath>

namespace mermaid {
namespace {
// Unchanged selections are still re-read after this age, so edits made in Office's own
// panes (alt text) reach the editor without a selection change.
constexpr ULONGLONG kSelectionMaxAgeMs = 3000;
constexpr wchar_t kIdentityLogName[] = L"MermaidOfficeAddin\\identity.log";

bool IdentityLoggingEnabled() noexcept {
  static const bool enabled = [] {
    wchar_t value[2]{};
    return GetEnvironmentVariableW(L"MERMAID_OFFICE_DIAGNOSTICS", value, 2) == 1 && value[0] == L'1';
  }();
  return enabled;
}

std::filesystem::path IdentityLogPath() {
  wchar_t base[MAX_PATH + 1]{};
  DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
  if (!length || length >= MAX_PATH) length = GetEnvironmentVariableW(L"TEMP", base, MAX_PATH);
  if (!length || length >= MAX_PATH) return {};
  return std::filesystem::path(base) / kIdentityLogName;
}

void ResetIdentityLog() {
  if (!IdentityLoggingEnabled()) return;
  const auto path = IdentityLogPath();
  if (path.empty()) return;
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  std::ofstream(path, std::ios::binary | std::ios::trunc);
}

void WriteIdentityLog(const std::string& message) noexcept {
  try {
    const auto path = IdentityLogPath();
    if (path.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char prefix[64]{};
    sprintf_s(prefix, "%04u-%02u-%02u %02u:%02u:%02u.%03u ", time.wYear, time.wMonth, time.wDay,
      time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
    std::ofstream file(path, std::ios::binary | std::ios::app);
    file << prefix << message << '\n';
  } catch (...) {
    // Diagnostics must never change add-in behavior.
  }
}

// Build diagnostic messages lazily: DescribeImage exports the entire Word
// picture package, so even constructing a discarded log entry is expensive.
template<typename BuildMessage>
void TraceIdentity(BuildMessage&& build) noexcept {
  if (!IdentityLoggingEnabled()) return;
  try { WriteIdentityLog(build()); } catch (...) {}
}

std::string WordDrawingId(const std::wstring& xml) {
  static const std::wregex docPr(L"<(?:[A-Za-z0-9_]+:)?docPr\\b[^>]*\\bid=\"([^\"]+)\"");
  std::wsmatch match;
  return std::regex_search(xml, match, docPr) ? Utf8(match[1].str()) : "range";
}
class TempImage {
public:
  TempImage(const std::vector<unsigned char>& bytes, const wchar_t* extension) {
    wchar_t folder[MAX_PATH + 1]{};
    if (!GetTempPathW(MAX_PATH, folder)) throw std::runtime_error("No temporary folder is available.");
    path_ = std::filesystem::path(folder) / (L"MermaidOffice-" + Wide(NewId()) + extension);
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
  ~TempImage() { DeleteFileW(path_.c_str()); }
  const wchar_t* Path() const { return path_.c_str(); }
private:
  std::filesystem::path path_;
};
// Restore Word's application-wide flags on both success and exception paths.
class ScopedWordFlag {
public:
  ScopedWordFlag(IDispatch* object, const wchar_t* name, bool value) : object_(object), name_(name) {
    if (!object_) return;
    previous_ = Get(object_, name_);
    Put(object_, name_, CComVariant(value));
  }
  ~ScopedWordFlag() {
    try { if (object_) Put(object_, name_, previous_); } catch (...) {}
  }
private:
  CComPtr<IDispatch> object_;
  const wchar_t* name_;
  CComVariant previous_;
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
  if (Text(Get(image, L"Title")) != kImageTitle) return {};
  return DecodeSource(Utf8(Text(Get(image, L"AlternativeText"))));
}

void OfficeHost::WriteSource(IDispatch* image, const std::string& source) {
  Put(image, L"Title", CComVariant(kImageTitle));
  Put(image, L"AlternativeText", CComVariant(Wide(EncodeSource(source)).c_str()));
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
    return sessionId_ + ":" + std::to_string(static_cast<long>(Number(Get(range, L"StoryType")))) +
      ":" + std::to_string(static_cast<long>(Number(Get(range, L"Start")))) +
      ":" + std::to_string(static_cast<long>(Number(Get(range, L"End"))));
  }
  const auto surfaceId = name_ == "Excel" ? Utf8(Text(Get(view.surface, L"CodeName")))
    : std::to_string(static_cast<long>(Number(Get(view.surface, L"SlideID"))));
  return sessionId_ + ":" + surfaceId + ":" + std::to_string(static_cast<long>(Number(Get(image, L"ID"))));
}
std::string OfficeHost::DescribeImage(IDispatch* image) {
  if (!image) return "image=null";
  try {
    if (name_ == "Word") {
      const auto range = Child(image, L"Range");
      const auto xml = Text(Get(range, L"WordOpenXML"));
      const auto drawingId = WordDrawingId(xml);
      const auto story = static_cast<long>(Number(Get(range, L"StoryType")));
      const auto start = static_cast<long>(Number(Get(range, L"Start")));
      const auto end = static_cast<long>(Number(Get(range, L"End")));
      return "identity=" + sessionId_ + ":" + std::to_string(story) + ":" + std::to_string(start) + ":" +
        std::to_string(end) +
        " docPr=" + drawingId + " story=" + std::to_string(story) + " start=" + std::to_string(start) +
        " end=" + std::to_string(end);
    }
    return "id=" + Utf8(Text(Get(image, L"ID")));
  } catch (...) {
    return "image=<unavailable>";
  }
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
  const std::string expectedId = expected.is_null() ? "null" : expected.value("id", "<missing>");
  TraceIdentity([&] { return "capture.begin host=" + name_ + " expectedId=" + expectedId; });
  auto target = Inspect(true);
  TraceIdentity([&] { return "capture.inspect target=" + DescribeImage(target.image); });
  if ((expected.is_null() && target.image) || (!expected.is_null() &&
      (!target.image || expected.at("id") != target.identity || expected.at("code") != target.source))) {
    TraceIdentity([&] { return "capture.reject reason=expected-mismatch expectedId=" + expectedId +
      " actualId=" + target.identity; });
    throw std::runtime_error("The selected diagram changed. Select it again before updating.");
  }
  if (target.image && name_ != "Word") {
    for (const auto* property : {L"Left", L"Top", L"Rotation", L"ZOrderPosition"})
      target.geometry[Utf8(property)] = Number(Get(target.image, property));
    target.geometry["Name"] = Utf8(Text(Get(target.image, L"Name")));
    if (name_ == "Excel") target.geometry["Placement"] = Number(Get(target.image, L"Placement"));
  }
  // A new Word diagram is inserted after the selection, never over arbitrary text.
  if (name_ == "Word") {
    if (target.image) target.range = Child(Child(target.image, L"Range"), L"Duplicate");
    else Call(target.range, L"Collapse", {CComVariant(0L)});
  }
  target.created = GetTickCount64();
  const auto token = receipts_.Issue(target.created);
  targets_[token] = target;
  TraceIdentity([&] { return "capture.accept token=" + token + " identity=" + target.identity; });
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
  TraceIdentity([&] { return "validate.begin target=" + DescribeImage(target.image) + " storedIdentity=" +
    target.identity; });
  const auto documents = Child(application_, name_ == "Word" ? L"Documents" : name_ == "Excel" ? L"Workbooks" : L"Presentations");
  if (!Contains(documents, target.document, L"FullName")) throw std::runtime_error("The target document was closed.");
  if (name_ != "Word") {
    const auto surfaces = Child(target.document, name_ == "Excel" ? L"Worksheets" : L"Slides");
    if (!Contains(surfaces, target.surface, name_ == "Excel" ? L"CodeName" : L"SlideID"))
      throw std::runtime_error("The target worksheet or slide was deleted.");
  }
  if (target.image) {
    const auto currentIdentity = Identity(target, target.image);
    if (currentIdentity != target.identity) {
      TraceIdentity([&] { return "validate.reject reason=identity-changed storedIdentity=" + target.identity +
        " currentIdentity=" + currentIdentity; });
      throw std::runtime_error("The original diagram moved or was replaced. Select it again before updating.");
    }
    if (name_ == "Word") {
      const auto range = Child(target.image, L"Range");
      if (Number(Get(Child(range, L"InlineShapes"), L"Count")) != 1)
        throw std::runtime_error("The original diagram was removed.");
    } else if (!Contains(Child(target.surface, L"Shapes"), target.image, L"ID")) {
      throw std::runtime_error("The original diagram was removed.");
    }
    if (ReadSource(target.image) != std::optional<std::string>(target.source)) {
      TraceIdentity([] { return "validate.reject reason=source-changed"; });
      throw std::runtime_error("The original diagram was changed. Select it again before updating.");
    }
  }
}
Json OfficeHost::Insert(const Json& params) {
  // Consume BEFORE any COM mutation; even failures or duplicate messages cannot replay.
  auto target = Resolve(params);
  const auto token = params.at("target").at("token").get<std::string>();
  receipts_.Consume(token, GetTickCount64());
  targets_.erase(token);
  const auto source = params.at("code").get<std::string>();
  TraceIdentity([&] { return "insert.begin target=" + DescribeImage(target.image) + " storedIdentity=" + target.identity; });
  EncodeSource(source);
  const auto format = params.value("format", std::string("png"));
  std::vector<unsigned char> bytes;
  if (format == "png") bytes = DecodePng(params.at("pngBase64").get<std::string>());
  else if (format == "svg") bytes = DecodeSvg(params.at("svg").get<std::string>());
  else throw std::runtime_error("Unsupported image format. Choose PNG or SVG.");
  // Use the new diagram layout for both insertion and replacement.
  const double width = params.at("width").get<double>(), height = params.at("height").get<double>();
  if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0 || width > 10000 || height > 10000)
    throw std::runtime_error("Invalid image dimensions.");
  Validate(target);
  TraceIdentity([&] { return "insert.validated target=" + DescribeImage(target.image); });
  TempImage file(bytes, format == "svg" ? L".svg" : L".png");
  ScopedWordFlag screenUpdate(name_ == "Word" ? application_.p : nullptr, L"ScreenUpdating", false);
  CComPtr<IDispatch> inserted;
  CComVariant originalWordXml;
  LONG originalStart = 0, originalEnd = 0, originalStoryLength = 0;
  if (name_ == "Word" && target.image) {
    if (!SameWindow(Child(application_, L"ActiveWindow"), window_))
      throw std::runtime_error("Return to this document window before replacing its diagram.");
    // Save the complete picture package, including SVG/PNG data, formatting and
    // source, before replacing the selected image in a single AddPicture call.
    target.range = Child(Child(target.image, L"Range"), L"Duplicate");
    originalWordXml = Get(target.range, L"WordOpenXML");
    originalStart = static_cast<LONG>(Number(Get(target.range, L"Start")));
    originalEnd = static_cast<LONG>(Number(Get(target.range, L"End")));
    originalStoryLength = static_cast<LONG>(Number(Get(target.range, L"StoryLength")));
  }
  bool wordReplacementAttempted = false;
  const auto rollback = [&] {
    if (wordReplacementAttempted) {
      // Never delete the new Word image: direct replacement already consumed the old one.
      // Word collapses old ranges during replacement. Rebuild the affected span
      // from the story-length change, including a partially failed AddPicture.
      const auto lengthChange = static_cast<LONG>(Number(Get(target.range, L"StoryLength"))) - originalStoryLength;
      Call(target.range, L"SetRange", {CComVariant(originalStart), CComVariant(originalEnd + lengthChange)});
      Call(target.range, L"InsertXML", {originalWordXml});
      selectionCached_ = false;
    } else {
      BestEffortDelete(inserted);
    }
  };
  try {
    if (name_ == "Word") {
      if (target.image) {
        // Passing Range to Document.InlineShapes.AddPicture can insert alongside
        // an existing image in desktop Word. Selection.InlineShapes.AddPicture
        // without Range replaces the selected image while screen updates are paused.
        ScopedWordFlag replaceSelection(Child(application_, L"Options"), L"ReplaceSelection", true);
        Call(target.range, L"Select");
        wordReplacementAttempted = true;
        inserted = Object(Call(Child(Child(window_, L"Selection"), L"InlineShapes"), L"AddPicture",
          {CComVariant(file.Path()), CComVariant(false), CComVariant(true)}));
      } else {
        inserted = Object(Call(Child(target.document, L"InlineShapes"), L"AddPicture",
          {CComVariant(file.Path()), CComVariant(false), CComVariant(true), CComVariant(target.range)}));
      }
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
    if (target.image && name_ != "Word") Call(target.image, L"Delete");
  } catch (const std::exception& error) {
    try { rollback(); }
    catch (...) {
      throw std::runtime_error(std::string("The diagram could not be replaced and its original content could not be restored. Check the document before retrying. ") + error.what());
    }
    if (format == "svg" && !inserted)
      throw std::runtime_error(std::string("Office could not insert the SVG. Choose PNG if this Office version does not support SVG. ") + error.what());
    throw;
  } catch (...) {
    rollback();
    throw;
  }
  // The write is committed. Selection/name failures must NOT report a failed write.
  try {
    if (target.image && name_ != "Word")
      Put(inserted, L"Name", CComVariant(Wide(target.geometry.at("Name").get<std::string>()).c_str()));
    if (SameWindow(Child(application_, L"ActiveWindow"), window_)) {
      if (name_ == "Word") {
        const auto caret = Child(Child(inserted, L"Range"), L"Duplicate");
        Call(caret, L"Collapse", {CComVariant(0L)}); // wdCollapseEnd
        Call(caret, L"Select");
      } else if (name_ == "Excel") {
        Call(Child(application_, L"ActiveCell"), L"Select");
      } else {
        Call(Child(window_, L"Selection"), L"Unselect");
      }
    }
  } catch (...) {}
  target.image = inserted;
  target.source = source;
  try {
    target.identity = Identity(target, inserted);
    TraceIdentity([&] { return "insert.success target=" + DescribeImage(inserted) + " identity=" + target.identity; });
  }
  catch (...) { return nullptr; }
  if (name_ == "Word") {
    selection_ = nullptr;
    selectionAt_ = GetTickCount64();
    selectionCached_ = true;
    try { selectionKey_ = SelectionKey(); }
    catch (...) { selectionCached_ = false; }
  }
  return Selection(target);
}
Json OfficeHost::SelectedImage() {
  const auto documents = Child(application_, name_ == "Word" ? L"Documents" : name_ == "Excel" ? L"Workbooks" : L"Presentations");
  if (Number(Get(documents, L"Count")) == 0) return nullptr;
  if (!SameWindow(Child(application_, L"ActiveWindow"), window_))
    throw std::runtime_error("This document window is inactive.");
  return Selection(Inspect(true));
}
std::string OfficeHost::SelectionKey() {
  const auto range = Child(Child(window_, L"Selection"), L"Range");
  return std::to_string(static_cast<long>(Number(Get(range, L"StoryType")))) + ":" +
    std::to_string(static_cast<long>(Number(Get(range, L"Start")))) + ":" +
    std::to_string(static_cast<long>(Number(Get(range, L"End")))) + ":" +
    std::to_string(static_cast<long>(Number(Get(Child(range, L"InlineShapes"), L"Count"))));
}
std::optional<Json> OfficeHost::RefreshSelection(bool synchronize) {
  if (writing_) return std::nullopt;
  try {
    if (!SameWindow(Child(application_, L"ActiveWindow"), window_))
      throw std::runtime_error("This document window is inactive.");
    const auto key = name_ == "Word" ? SelectionKey() : std::string();
    // Word can cheaply check its range between full source reads. Other hosts
    // inspect the picture on each native tick, including unchanged selections.
    if (!synchronize && name_ == "Word" && selectionCached_ && key == selectionKey_ &&
        GetTickCount64() - selectionAt_ < kSelectionMaxAgeMs) return std::nullopt;
    const auto result = SelectedImage();
    const bool changed = !selectionCached_ || result != selection_;
    selection_ = result;
    selectionKey_ = key;
    selectionAt_ = GetTickCount64();
    selectionCached_ = true;
    if (changed || synchronize) return result;
  } catch (...) {
    // An unavailable window must not be answered from memory later.
    selectionCached_ = false;
  }
  return std::nullopt;
}
Json OfficeHost::Handle(const std::string& method, const Json& params, bool editorFocused) {
  if (writing_) throw std::runtime_error("An Office update is already in progress.");
  Prune();
  if (method == "initialize") {
    ResetIdentityLog();
    TraceIdentity([&] { return "initialize host=" + name_; });
    return {{"protocol", 1}, {"host", name_}, {"formats", {"png", "svg"}}, {"draft", draft_}};
  }
  if (method == "saveDraft") { draft_ = ValidateDraft(params); return nullptr; }
  if (method == "getSelectedImage") {
    // Word answers object-model calls about a selected picture by moving the keyboard focus
    // back to its document window, which would pull the caret out of the editor on every
    // selection poll. While the editor is focused, answer from the snapshot that
    // RefreshSelection keeps current while the document has the focus.
    if (name_ == "Word" && editorFocused && selectionCached_) return selection_;
    try {
      const auto result = SelectedImage();
      selection_ = result;
      selectionAt_ = GetTickCount64();
      selectionCached_ = true;
      if (name_ == "Word") {
        try { selectionKey_ = SelectionKey(); } catch (...) { selectionKey_.clear(); }
      }
      return result;
    } catch (...) {
      selectionCached_ = false;
      throw;
    }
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
