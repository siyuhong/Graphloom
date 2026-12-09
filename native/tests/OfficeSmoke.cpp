#include "OfficeHost.h"
#include "SelectionEvents.h"
#include <filesystem>
#include <iostream>
#include <dbghelp.h>
#include <utility>

using namespace mermaid;
class SmokeModule : public ATL::CAtlExeModuleT<SmokeModule> {};
SmokeModule module;

void Require(bool result, const char* message) { if (!result) throw std::runtime_error(message); }

// Forward to real Word, but fail once at a write boundary to exercise recovery
// after AddPicture has already replaced the old image.
struct WordWriteFault {
  enum Point { BeforeAddPicture, AfterDelete, AfterAddPicture, Source, CountOnly } point = Source;
  IDispatch* application = nullptr;
  IDispatch* document = nullptr;
  bool triggered = false;
  double countAfterAdd = -1;
  double screenUpdatingDuringAdd = -1;
  unsigned int xmlReads = 0;
};
class WordFaultDispatch : public ATL::CComObjectRootEx<ATL::CComSingleThreadModel>, public IDispatch {
public:
  BEGIN_COM_MAP(WordFaultDispatch)
    COM_INTERFACE_ENTRY(IDispatch)
  END_COM_MAP()
  static CComPtr<IDispatch> Wrap(IDispatch* inner, WordWriteFault& fault) {
    ATL::CComObject<WordFaultDispatch>* object = nullptr;
    Check(ATL::CComObject<WordFaultDispatch>::CreateInstance(&object), "Could not create Word fault proxy");
    CComPtr<IDispatch> result(object);
    object->inner_ = inner;
    object->fault_ = &fault;
    return result;
  }
  STDMETHOD(GetTypeInfoCount)(UINT* count) override { return inner_->GetTypeInfoCount(count); }
  STDMETHOD(GetTypeInfo)(UINT index, LCID locale, ITypeInfo** info) override {
    return inner_->GetTypeInfo(index, locale, info);
  }
  STDMETHOD(GetIDsOfNames)(REFIID iid, LPOLESTR* names, UINT count, LCID locale, DISPID* ids) override {
    const auto hr = inner_->GetIDsOfNames(iid, names, count, locale, ids);
    if (SUCCEEDED(hr) && count) names_[ids[0]] = names[0];
    return hr;
  }
  STDMETHOD(Invoke)(DISPID id, REFIID iid, LCID locale, WORD flags, DISPPARAMS* params,
                    VARIANT* result, EXCEPINFO* exception, UINT* argError) override {
    try {
      const auto name = names_[id];
      if (name == L"WordOpenXML") ++fault_->xmlReads;
      const bool adding = name == L"AddPicture" && (flags & DISPATCH_METHOD);
      if (adding) fault_->screenUpdatingDuringAdd = Number(Get(fault_->application, L"ScreenUpdating"));
      if (!fault_->triggered && adding && fault_->point == WordWriteFault::AfterDelete) {
        Call(Child(fault_->application, L"Selection"), L"Delete");
        fault_->triggered = true;
        return E_FAIL;
      }
      if (!fault_->triggered &&
          ((adding && fault_->point == WordWriteFault::BeforeAddPicture) ||
           (name == L"AlternativeText" && (flags & DISPATCH_PROPERTYPUT) && fault_->point == WordWriteFault::Source))) {
        fault_->triggered = true;
        return E_FAIL;
      }
      const auto hr = inner_->Invoke(id, iid, locale, flags, params, result, exception, argError);
      if (FAILED(hr)) return hr;
      if (adding) {
        fault_->countAfterAdd = Number(Get(Child(fault_->document, L"InlineShapes"), L"Count"));
        if (!fault_->triggered && fault_->point == WordWriteFault::AfterAddPicture) {
          fault_->triggered = true;
          if (result) VariantClear(result);
          return E_FAIL;
        }
      }
      if (result && result->vt == VT_DISPATCH && result->pdispVal &&
          (name == L"Document" || name == L"Selection" || name == L"InlineShapes" ||
           name == L"Range" || name == L"Duplicate" || name == L"Item" || adding)) {
        auto proxy = Wrap(result->pdispVal, *fault_);
        result->pdispVal->Release();
        result->pdispVal = proxy.Detach();
      }
      return hr;
    } catch (...) { return E_FAIL; }
  }
private:
  CComPtr<IDispatch> inner_;
  WordWriteFault* fault_ = nullptr;
  std::map<DISPID, std::wstring> names_;
};

void VerifyWordReplacementRecovery(IDispatch* app, IDispatch* doc, IDispatch* window, const Json& write) {
  const auto images = Child(doc, L"InlineShapes");
  const auto original = Item(images, 1);
  const auto beforeText = Text(Get(Child(doc, L"Content"), L"Text"));
  const auto beforeSource = Text(Get(original, L"AlternativeText"));
  const auto beforeWidth = Number(Get(original, L"Width"));
  const auto beforeHeight = Number(Get(original, L"Height"));
  const auto screenUpdating = Get(app, L"ScreenUpdating");
  const auto options = Child(app, L"Options");
  const auto replaceSelection = Get(options, L"ReplaceSelection");
  for (const bool updating : {true, false}) {
    Put(app, L"ScreenUpdating", CComVariant(updating));
    Put(options, L"ReplaceSelection", CComVariant(updating));
    for (const auto point : {WordWriteFault::BeforeAddPicture, WordWriteFault::AfterDelete,
                            WordWriteFault::AfterAddPicture, WordWriteFault::Source}) {
      Call(Item(images, 1), L"Select");
      WordWriteFault fault;
      fault.application = app;
      fault.document = doc;
      fault.point = point;
      const auto faultWindow = WordFaultDispatch::Wrap(window, fault);
      OfficeHost faultHost(app, faultWindow);
      const auto selected = faultHost.Handle("getSelectedImage", Json::object());
      Json failedWrite = write;
      failedWrite["target"] = faultHost.Handle("captureTarget", {{"expected", selected}});
      failedWrite["code"] = "flowchart LR; Failed --> Replacement";
      failedWrite["width"] = 210;
      failedWrite["height"] = 80;
      bool rejected = false;
      try { faultHost.Handle("insertImage", failedWrite); }
      catch (const std::exception& error) {
        rejected = true;
        Require(std::string(error.what()).find("could not be restored") == std::string::npos,
          "Failed Word replacement could not restore its snapshot");
      }
      Require(fault.triggered && rejected, "Word replacement fault did not reject the write");
      Require(fault.screenUpdatingDuringAdd == 0, "Word redrew an intermediate replacement");
      Require((Number(Get(app, L"ScreenUpdating")) != 0) == updating, "Failure changed the previous screen update state");
      Require((Number(Get(options, L"ReplaceSelection")) != 0) == updating, "Failure changed the user's typing option");
      if (point == WordWriteFault::AfterAddPicture || point == WordWriteFault::Source)
        Require(fault.countAfterAdd == 1, "Word replacement temporarily added a second image");
      Require(Number(Get(images, L"Count")) == 1, "Failed replacement lost or duplicated the original image");
      Require(Text(Get(Child(doc, L"Content"), L"Text")) == beforeText, "Rollback changed document text or paragraphs");
      const auto restored = Item(images, 1);
      Require(Text(Get(restored, L"Title")) == kImageTitle, "Rollback lost the image title");
      Require(Text(Get(restored, L"AlternativeText")) == beforeSource, "Rollback lost the original source");
      Require(std::abs(Number(Get(restored, L"Width")) - beforeWidth) < 0.1, "Rollback lost original width");
      Require(std::abs(Number(Get(restored, L"Height")) - beforeHeight) < 0.1, "Rollback lost original height");
    }
  }
  Put(app, L"ScreenUpdating", screenUpdating);
  Put(options, L"ReplaceSelection", replaceSelection);
  const auto caret = Child(Item(images, 1), L"Range");
  Call(caret, L"Collapse", {CComVariant(0L)});
  Call(caret, L"Select");
  std::cout << "Word direct replacement, failure recovery and screen update restoration passed" << std::endl;
}

void VerifyWordXmlBudget(IDispatch* app, IDispatch* doc, IDispatch* window, Json write) {
  const auto images = Child(doc, L"InlineShapes");
  Call(Item(images, 1), L"Select");
  WordWriteFault counter;
  counter.point = WordWriteFault::CountOnly;
  counter.application = app;
  counter.document = doc;
  OfficeHost host(app, WordFaultDispatch::Wrap(window, counter));
  const auto selected = host.Handle("getSelectedImage", Json::object());
  write["target"] = host.Handle("captureTarget", {{"expected", selected}});
  host.Handle("insertImage", write);
  wchar_t enabled[2]{};
  const bool diagnostic = GetEnvironmentVariableW(L"MERMAID_OFFICE_DIAGNOSTICS", enabled, 2) == 1 && enabled[0] == L'1';
  Require(counter.xmlReads == (diagnostic ? 6u : 1u), "Replacement performed unnecessary WordOpenXML reads");
  Require(Number(Get(images, L"Count")) == 1, "XML-budget verification duplicated the image");
  std::cout << "Word replacement XML reads: " << counter.xmlReads << std::endl;
}

class SelectionEventProbe {
public:
  SelectionEventProbe() {
    window_ = CreateWindowExW(0, L"STATIC", L"Mermaid selection event probe", 0,
      0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    Require(window_ != nullptr, "Could not create the selection event probe");
  }
  ~SelectionEventProbe() { events_.Disconnect(); DestroyWindow(window_); }
  void Connect(IDispatch* app, const std::string& host) {
    // Connect before there is a pane HWND, as Office may call Bind before Create.
    Require(events_.Connect(app, host, nullptr), "Selection event subscription failed");
    events_.SetWindow(window_);
    // The real selection/deselection checks below verify the event's DISPID
    // against the installed Office version, without depending on PIA/type libraries.
  }
  void Clear() {
    MSG message{};
    while (PeekMessageW(&message, window_, kSelectionChangedMessage, kSelectionChangedMessage, PM_REMOVE)) {}
    events_.Acknowledge();
  }
  bool Wait() {
    const auto start = GetTickCount64();
    do {
      MSG message{};
      while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.hwnd == window_ && message.message == kSelectionChangedMessage) {
          events_.Acknowledge();
          return true;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
      MsgWaitForMultipleObjectsEx(0, nullptr, 10, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    } while (GetTickCount64() - start < 2000);
    return false;
  }
private:
  HWND window_ = nullptr;
  SelectionEvents events_;
};
// Office may reject an out-of-process call while importing a vector picture.
// COM only retries calls explicitly rejected before execution, never a failed write.
class OfficeMessageFilter : public IMessageFilter {
public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (iid != IID_IUnknown && iid != IID_IMessageFilter) return E_NOINTERFACE;
    *object = static_cast<IMessageFilter*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&references_); }
  ULONG STDMETHODCALLTYPE Release() override {
    const auto count = InterlockedDecrement(&references_);
    if (!count) delete this;
    return count;
  }
  DWORD STDMETHODCALLTYPE HandleInComingCall(DWORD, HTASK, DWORD, LPINTERFACEINFO) override {
    return SERVERCALL_ISHANDLED;
  }
  DWORD STDMETHODCALLTYPE RetryRejectedCall(HTASK, DWORD elapsed, DWORD reason) override {
    return elapsed < 10000 && (reason == SERVERCALL_RETRYLATER || reason == SERVERCALL_REJECTED) ? 100 : static_cast<DWORD>(-1);
  }
  DWORD STDMETHODCALLTYPE MessagePending(HTASK, DWORD, DWORD) override { return PENDINGMSG_WAITDEFPROCESS; }
private:
  LONG references_ = 1;
};
int wmain(int argc, wchar_t** argv) {
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* exception) -> LONG {
    const auto process = GetCurrentProcess();
    SymInitialize(process, nullptr, TRUE);
    CONTEXT context = *exception->ContextRecord;
    STACKFRAME64 frame{};
#ifdef _WIN64
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
#else
    const DWORD machine = IMAGE_FILE_MACHINE_I386;
    frame.AddrPC.Offset = context.Eip;
    frame.AddrFrame.Offset = context.Ebp;
    frame.AddrStack.Offset = context.Esp;
#endif
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 20; ++i) {
      if (!StackWalk64(machine, process, GetCurrentThread(), &frame, &context,
          nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) break;
      char buffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME]{};
      auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
      symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      symbol->MaxNameLen = MAX_SYM_NAME;
      DWORD64 displacement = 0;
      if (SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol)) std::cerr << symbol->Name;
      IMAGEHLP_LINE64 line{};
      line.SizeOfStruct = sizeof(line);
      DWORD lineOffset = 0;
      if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &lineOffset, &line))
        std::cerr << " " << line.FileName << ":" << line.LineNumber;
      std::cerr << '\n';
    }
    return EXCEPTION_EXECUTE_HANDLER;
  });
  if (argc < 3 || argc > 4) { std::cerr << "Usage: office-smoke Word|Excel|PowerPoint output-folder [png|svg|all]\n"; return 2; }
  const std::wstring kind = argv[1];
  if (kind != L"Word" && kind != L"Excel" && kind != L"PowerPoint") return 2;
  const std::string requestedFormat = argc == 4 ? Utf8(argv[3]) : "png";
  if (requestedFormat != "png" && requestedFormat != "svg" && requestedFormat != "all") return 2;
  const std::vector<std::string> formats = requestedFormat == "all"
    ? std::vector<std::string>{"png", "svg"} : std::vector<std::string>{requestedFormat};
  Check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), "COM initialization failed");
  CComPtr<IMessageFilter> filter, previousFilter;
  filter.Attach(new OfficeMessageFilter());
  Check(CoRegisterMessageFilter(filter, &previousFilter), "Could not register Office message filter");
  int result = 1;
  {
    CComPtr<IDispatch> app, doc, wordOptions;
    CComVariant originalReplaceSelection;
    try {
      CLSID clsid{};
      Check(CLSIDFromProgID((kind + L".Application").c_str(), &clsid), "Office is not installed");
      CComPtr<IUnknown> existing;
      if (SUCCEEDED(GetActiveObject(clsid, nullptr, &existing)))
        throw std::runtime_error("Close this Office application before running the isolated smoke test.");
      Check(app.CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER), "Could not start Office");
      if (kind == L"Word") {
        wordOptions = Child(app, L"Options");
        originalReplaceSelection = Get(wordOptions, L"ReplaceSelection");
      }
      Put(app, L"Visible", kind == L"PowerPoint" ? CComVariant(-1L) : CComVariant(true));
      const auto collection = Child(app, kind == L"Word" ? L"Documents" : kind == L"Excel" ? L"Workbooks" : L"Presentations");
      for (const auto& format : formats) {
      doc = Object(Call(collection, L"Add"));
      std::cout << "Created test document" << std::endl;
      if (kind == L"PowerPoint") Call(Child(doc, L"Slides"), L"Add", {CComVariant(1L), CComVariant(12L)});
      auto window = Child(app, L"ActiveWindow");
      if (kind == L"PowerPoint") Put(window, L"ViewType", CComVariant(9L));
      auto host = std::make_unique<OfficeHost>(app, window);
      std::cout << "Connected host" << std::endl;
      const auto info = host->Handle("initialize", Json::object());
      Require(info.at("host") == Utf8(kind), "Wrong host");
      Require(info.at("formats") == Json::array({"png", "svg"}), "Missing image format capability");
      Require(host->Handle("getSelectedImage", Json::object()).is_null(), "Unexpected initial image");
      const auto target = host->Handle("captureTarget", {{"expected", nullptr}});
      std::cout << "Captured target" << std::endl;
      const std::string source = u8"flowchart TD\r\n\tA[中文😀] --> B[MixedCase]\n";
      const Json draft = {{"code", source}, {"theme", "forest"}, {"format", format}, {"loadedImage", nullptr}};
      host->Handle("saveDraft", draft);
      Require(host->Handle("initialize", Json::object()).at("draft") == draft,
        "A browser reconnect lost the in-memory draft");
      Require(host->Handle("getSelectedImage", Json::object()).is_null(), "Saving a draft changed the document");
      Json write = {{"target", target}, {"code", source}, {"width", 120}, {"height", 72},
        {"pngBase64", "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aX1sAAAAASUVORK5CYII="}};
      const std::string vector = u8"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"160\" height=\"96\" viewBox=\"0 0 160 96\"><rect x=\"1\" y=\"1\" width=\"158\" height=\"94\" fill=\"#ECECFF\" stroke=\"#9370DB\"/><text x=\"10\" y=\"50\" font-family=\"Arial\" font-size=\"16\">SVG 中文😀</text></svg>";
      const auto setFormat = [&](const std::string& next) {
        write["format"] = next;
        if (next == "svg") {
          write.erase("pngBase64");
          write["svg"] = vector;
        } else {
          write.erase("svg");
          write["pngBase64"] = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aX1sAAAAASUVORK5CYII=";
        }
      };
      setFormat(format);
      const auto inserted = host->Handle("insertImage", write);
      std::cout << "Inserted image" << std::endl;
      Require(inserted.at("code") == source, "Insert lost source");
      auto images = kind == L"Word" ? Child(doc, L"InlineShapes")
        : kind == L"Excel" ? Child(Child(app, L"ActiveSheet"), L"Shapes")
        : Child(Item(Child(doc, L"Slides"), 1), L"Shapes");
      const auto requireMetadata = [&](const std::string& expected, LONG index = 0) {
        const auto image = Item(images, index ? index : static_cast<LONG>(Number(Get(images, L"Count"))));
        Require(Text(Get(image, L"Title")) == kImageTitle, "Image title differs from the diagram title");
        Require(Utf8(Text(Get(image, L"AlternativeText"))) == EncodeSource(expected),
          "Image source differs from the v1 alternative text format");
        if (kind == L"PowerPoint")
          Require(Text(Call(Child(image, L"Tags"), L"Item", {CComVariant(L"MERMAID_SOURCE_COUNT")})).empty(),
            "New PowerPoint image still depends on legacy source tags");
      };
      requireMetadata(source);
      const auto requireUnselected = [&](LONG index = 0) {
        Require(host->Handle("getSelectedImage", Json::object()).is_null(), "Inserted image remained selected");
        if (kind == L"Word") {
          const auto caret = Child(Child(window, L"Selection"), L"Range");
          const auto imageRange = Child(Item(images, index ? index : static_cast<LONG>(Number(Get(images, L"Count")))), L"Range");
          Require(Number(Get(caret, L"Start")) == Number(Get(caret, L"End")), "Insertion left a text selection");
          Require(Number(Get(caret, L"End")) == Number(Get(imageRange, L"End")), "Caret is not after the inserted image");
        }
      };
      requireUnselected();
      SelectionEventProbe selectionEvents;
      selectionEvents.Connect(app, Utf8(kind));
      selectionEvents.Clear();
      const auto selectionStarted = GetTickCount64();
      const auto picture = Item(images, static_cast<LONG>(Number(Get(images, L"Count"))));
      Call(picture, L"Select");
      Require(selectionEvents.Wait(), "Office did not deliver a selection notification");
      const auto change = host->RefreshSelection();
      Require(change && change->at("code") == source, "Selection notification lost source");
      std::cout << Utf8(kind) << " Select -> source: " << GetTickCount64() - selectionStarted << " ms" << std::endl;
      Require(!host->RefreshSelection(), "Unchanged selection generated another notification");
      Require(host->Handle("getSelectedImage", Json::object(), true) == *change,
        "Editor focus did not preserve the notified selection");
      selectionEvents.Clear();
      if (kind == L"Word") {
        const auto caret = Child(Child(window, L"Selection"), L"Range");
        Call(caret, L"Collapse", {CComVariant(0L)});
        Call(caret, L"Select");
      } else if (kind == L"Excel") {
        Call(Child(app, L"ActiveCell"), L"Select");
      } else {
        Call(Child(window, L"Selection"), L"Unselect");
      }
      Require(selectionEvents.Wait(), "Office did not notify deselection");
      const auto cleared = host->RefreshSelection();
      Require(cleared && cleared->is_null(), "Deselection did not generate a notification");
      Require(!host->RefreshSelection(), "Unchanged empty selection generated another notification");
      selectionEvents.Clear();
      Call(picture, L"Select");
      Require(selectionEvents.Wait(), "Office did not notify picture reselection");
      Require(host->RefreshSelection() == change, "Reselecting the picture lost its notification");

      // Metadata can change without a selection event. Exercise the same native
      // fallback path used by the pane, including Word's bounded full-read cache.
      const auto externalSource = source + "B --> ExternalEdit\n";
      Put(picture, L"AlternativeText", CComVariant(Wide(EncodeSource(externalSource)).c_str()));
      std::optional<Json> externalChange;
      const auto externalStarted = GetTickCount64();
      do {
        externalChange = host->RefreshSelection();
        if (!externalChange) Sleep(50);
      } while (!externalChange && GetTickCount64() - externalStarted < 4000);
      Require(externalChange && externalChange->at("code") == externalSource &&
        externalChange->at("id") == change->at("id"), "Fallback missed an external source edit on the selected picture");
      Require(!host->RefreshSelection(), "Unchanged external edit generated another notification");
      // Explicit recovery must replay an unchanged snapshot after hidden panes,
      // browser reconstruction or a failed WebView notification.
      Require(host->RefreshSelection(true) == externalChange, "Recovery did not resend an unchanged snapshot");
      Put(picture, L"AlternativeText", CComVariant(Wide(EncodeSource(source)).c_str()));
      Require(host->RefreshSelection(true) == change, "Restored source did not synchronize");

      // An inactive window temporarily fails reads. Returning must notify again,
      // even when the selected image is identical to the pre-failure snapshot.
      const auto otherDocument = Object(Call(collection, L"Add"));
      Require(!host->RefreshSelection(), "An inactive window published a selection");
      bool inactiveRejected = false;
      try { host->Handle("getSelectedImage", Json::object(), true); }
      catch (...) { inactiveRejected = true; }
      Require(inactiveRejected, "An inactive window returned a stale cached selection");
      Call(window, L"Activate");
      if (kind == L"PowerPoint") Call(otherDocument, L"Close");
      else Call(otherDocument, L"Close", {CComVariant(false)});
      Call(picture, L"Select");
      Require(host->RefreshSelection() == change, "Native polling did not recover after an unavailable window");
      Require(!host->RefreshSelection(), "Recovered selection was not deduplicated");
      std::cout << Utf8(kind) << " selection, external source and recovery checks passed" << std::endl;
      auto selected = host->Handle("getSelectedImage", Json::object());
      Require(selected.at("code") == source, "Selection lost source");
      bool replayRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { replayRejected = true; }
      Require(replayRejected, "Write replay was accepted");
      // Exercise alternative text well beyond typical short descriptions on all hosts,
      // including save/reopen. The source stays valid Mermaid (one long comment).
      const std::string updated = source + "B --> C[Updated]\n%% " + std::string(16000, 'x') + u8" 中文😀\r\n";
      write["code"] = updated;
      // Replacements can grow, shrink, or change aspect ratio independently of the old size.
      for (const auto& [width, height] : {std::pair{240, 144}, std::pair{60, 36}, std::pair{90, 180}}) {
        Call(Item(images, Number(Get(images, L"Count"))), L"Select");
        selected = host->Handle("getSelectedImage", Json::object());
        Require(
          host->Handle("getSelectedImage", Json::object(), true) == selected,
          "Editor-focused selection read lost the selected image"
        );
        write["target"] = host->Handle("captureTarget", {{"expected", selected}});
        write["width"] = width;
        write["height"] = height;
        const auto previousScreen = kind == L"Word" ? Get(app, L"ScreenUpdating") : CComVariant();
        const auto previousReplace = kind == L"Word" ? Get(Child(app, L"Options"), L"ReplaceSelection") : CComVariant();
        if (kind == L"Word") {
          Put(app, L"ScreenUpdating", CComVariant(height != 36));
          Put(Child(app, L"Options"), L"ReplaceSelection", CComVariant(height != 36));
        }
        Require(host->Handle("insertImage", write).at("code") == updated, "Update lost source");
        if (kind == L"Word") {
          Require((Number(Get(app, L"ScreenUpdating")) != 0) == (height != 36), "Replacement changed screen update state");
          Require((Number(Get(Child(app, L"Options"), L"ReplaceSelection")) != 0) == (height != 36), "Replacement changed the user's typing option");
          Put(app, L"ScreenUpdating", previousScreen);
          Put(Child(app, L"Options"), L"ReplaceSelection", previousReplace);
        }
        Require(
          host->Handle("getSelectedImage", Json::object(), true).is_null(),
          "A replaced diagram survived in the selection snapshot"
        );
        requireMetadata(updated);
        requireUnselected();
        Require(Number(Get(images, L"Count")) == 1, "Update left duplicate images");
        const auto updatedImage = Item(images, Number(Get(images, L"Count")));
        Require(std::abs(Number(Get(updatedImage, L"Width")) - width) < 0.1, "Update ignored new image width");
        Require(std::abs(Number(Get(updatedImage, L"Height")) - height) < 0.1, "Update ignored new image height");
      }
      if (kind == L"Word") {
        VerifyWordXmlBudget(app, doc, window, write);
        VerifyWordReplacementRecovery(app, doc, window, write);
        // Reproduce a document with several diagrams: replacing a middle image must
        // not depend on its collection index or a volatile drawing id.
        const auto insertExtra = [&] {
          const auto extraTarget = host->Handle("captureTarget", {{"expected", nullptr}});
          Json extra = write;
          extra["target"] = extraTarget;
          extra["code"] = source;
          extra["width"] = 120;
          extra["height"] = 72;
          host->Handle("insertImage", extra);
        };
        insertExtra();
        insertExtra();
        Require(Number(Get(images, L"Count")) == 3, "Extra Word diagrams were not inserted");
        const auto beforeText = Text(Get(Child(doc, L"Content"), L"Text"));
        const auto middleStart = Number(Get(Child(Item(images, 2), L"Range"), L"Start"));
        Call(Item(images, 2), L"Select");
        selected = host->Handle("getSelectedImage", Json::object());
        for (int read = 0; read < 4; ++read) {
          Require(
            host->Handle("getSelectedImage", Json::object()) == selected,
            "Word image identity changed between selection reads"
          );
        }
        write["target"] = host->Handle("captureTarget", {{"expected", selected}});
        write["width"] = 180;
        write["height"] = 108;
        Require(host->Handle("insertImage", write).at("code") == updated, "A middle Word diagram could not be replaced");
        requireMetadata(updated, 2);
        requireUnselected(2);
        Require(Number(Get(images, L"Count")) == 3, "Middle replacement left duplicate images");
        requireMetadata(updated, 1);
        requireMetadata(source, 3);
        Require(Text(Get(Child(doc, L"Content"), L"Text")) == beforeText, "Middle replacement changed surrounding text");
        Require(Number(Get(Child(Item(images, 2), L"Range"), L"Start")) == middleStart, "Middle replacement moved the diagram");
        Call(Item(images, 3), L"Delete");
        Call(Item(images, 1), L"Delete");
        Require(Number(Get(images, L"Count")) == 1, "Multi-diagram cleanup failed");
      }
      // Re-select explicitly, just as the user does when editing an existing diagram.
      for (const auto& next : {format == "svg" ? std::string("png") : std::string("svg"), format}) {
        const auto last = Item(images, Number(Get(images, L"Count")));
        Call(last, L"Select");
        selected = host->Handle("getSelectedImage", Json::object());
        write["target"] = host->Handle("captureTarget", {{"expected", selected}});
        setFormat(next);
        Require(host->Handle("insertImage", write).at("code") == updated, "Format switch lost source");
        requireMetadata(updated);
        requireUnselected();
        Require(Number(Get(images, L"Count")) == 1, "Format switch left duplicate images");
        const auto switched = Item(images, Number(Get(images, L"Count")));
        Require(std::abs(Number(Get(switched, L"Width")) - write.at("width").get<double>()) < 0.1, "Format switch changed width");
        Require(std::abs(Number(Get(switched, L"Height")) - write.at("height").get<double>()) < 0.1, "Format switch changed height");
      }
      // A document edit made while the browser is rendering must not be overwritten.
      Call(Item(images, Number(Get(images, L"Count"))), L"Select");
      selected = host->Handle("getSelectedImage", Json::object());
      write["target"] = host->Handle("captureTarget", {{"expected", selected}});
      const auto original = Item(images, Number(Get(images, L"Count")));
      const auto oldSource = Get(original, L"AlternativeText");
      Put(original, L"AlternativeText", CComVariant(Wide(EncodeSource("graph TD; External-->Edit")).c_str()));
      const auto external = host->Handle("getSelectedImage", Json::object());
      Require(external.at("id") == selected.at("id"), "Source editing changed the image identity");
      bool conflictRejected = false;
      try { host->Handle("captureTarget", {{"expected", selected}}); } catch (...) { conflictRejected = true; }
      Require(conflictRejected, "An old draft accepted an externally edited source");
      Put(original, L"AlternativeText", oldSource);
      Put(original, L"Title", CComVariant(L"Changed outside the editor"));
      Require(host->Handle("getSelectedImage", Json::object()).is_null(), "A different image title was accepted");
      bool changedRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { changedRejected = true; }
      Require(changedRejected, "A changed diagram was overwritten");
      Require(Number(Get(images, L"Count")) == 1, "Rejected update modified the document");
      Put(original, L"Title", CComVariant(kImageTitle));
      for (const auto* invalid : {L"", L"graph LR; A[旧图😀] --> b[MixedCase]",
          LR"({"code":"graph LR; A[旧图😀] --> b[MixedCase]"})", L"MermaidSource:v2:{}", L"MermaidSource:v1:{broken", L"MermaidSource:v1:{\"code\":12}",
          L"Mermaid diagram. Open Mermaid Editor to edit its source."}) {
        Put(original, L"AlternativeText", CComVariant(invalid));
        Require(host->Handle("getSelectedImage", Json::object()).is_null(), "Unsupported metadata was accepted");
        bool unsupportedRejected = false;
        try { host->Handle("captureTarget", {{"expected", selected}}); } catch (...) { unsupportedRejected = true; }
        Require(unsupportedRejected, "Unsupported metadata was accepted as a replacement target");
      }
      Put(original, L"AlternativeText", CComVariant(Wide(EncodeSource(updated)).c_str()));
      std::filesystem::create_directories(argv[2]);
      const auto path = std::filesystem::absolute(std::filesystem::path(argv[2]) /
        (kind + L"-" + Wide(format) + (kind == L"Word" ? L".docx" : kind == L"Excel" ? L".xlsx" : L".pptx")));
      Call(doc, kind == L"Word" ? L"SaveAs2" : L"SaveAs",
        {CComVariant(path.c_str()), CComVariant(kind == L"Word" ? 12L : kind == L"Excel" ? 51L : 24L)});
      images.Release();
      host.reset();
      window.Release();
      if (kind == L"PowerPoint") Call(doc, L"Close");
      else Call(doc, L"Close", {CComVariant(0L)});
      doc.Release();
      doc = Object(Call(collection, L"Open", {CComVariant(path.c_str())}));
      window = Child(app, L"ActiveWindow");
      if (kind == L"PowerPoint") Put(window, L"ViewType", CComVariant(9L));
      images = kind == L"Word" ? Child(doc, L"InlineShapes")
        : kind == L"Excel" ? Child(Child(app, L"ActiveSheet"), L"Shapes")
        : Child(Item(Child(doc, L"Slides"), 1), L"Shapes");
      Call(Item(images, Number(Get(images, L"Count"))), L"Select");
      host = std::make_unique<OfficeHost>(app, window);
      selected = host->Handle("getSelectedImage", Json::object());
      Require(selected.at("code") == updated, "Save/reopen lost source");
      requireMetadata(updated);
      write["target"] = host->Handle("captureTarget", {{"expected", selected}});
      Call(Item(images, Number(Get(images, L"Count"))), L"Delete");
      bool deletedRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { deletedRejected = true; }
      Require(deletedRejected, "A deleted target was replaced");
      Require(Number(Get(images, L"Count")) == 0, "Rejected deleted target inserted an image");
      std::cout << Utf8(kind) << ": " << format << " insert, format switching, v1 metadata, unsupported metadata rejection, long Unicode source, select, replace, size, replay/changed/deleted target protection and save/reopen passed\n";
      host.reset();
      images.Release();
      window.Release();
      if (kind == L"PowerPoint") { Put(doc, L"Saved", CComVariant(-1L)); Call(doc, L"Close"); }
      else Call(doc, L"Close", {CComVariant(0L)});
      doc.Release();
      }
      result = 0;
    } catch (const std::exception& error) { std::cerr << Utf8(kind) << ": " << error.what() << '\n'; }
    if (doc) {
      try {
        if (kind == L"PowerPoint") { Put(doc, L"Saved", CComVariant(-1L)); Call(doc, L"Close"); }
        else Call(doc, L"Close", {CComVariant(0L)});
      } catch (...) {}
    }
    // A failed assertion must not persist the test's temporary typing preference.
    if (wordOptions && originalReplaceSelection.vt != VT_EMPTY) {
      try { Put(wordOptions, L"ReplaceSelection", originalReplaceSelection); } catch (...) {}
    }
    if (app) { try { Call(app, L"Quit"); } catch (...) {} }
  }
  CoRegisterMessageFilter(previousFilter, nullptr);
  previousFilter.Release();
  filter.Release();
  CoUninitialize();
  return result;
}
