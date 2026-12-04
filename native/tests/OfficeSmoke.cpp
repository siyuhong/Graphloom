#include "OfficeHost.h"
#include <filesystem>
#include <iostream>
#include <dbghelp.h>

using namespace mermaid;
void Require(bool result, const char* message) { if (!result) throw std::runtime_error(message); }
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
  if (argc != 3) { std::cerr << "Usage: office-smoke Word|Excel|PowerPoint output-folder\n"; return 2; }
  const std::wstring kind = argv[1];
  if (kind != L"Word" && kind != L"Excel" && kind != L"PowerPoint") return 2;
  Check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED), "COM initialization failed");
  int result = 1;
  {
    CComPtr<IDispatch> app, doc;
    try {
      CLSID clsid{};
      Check(CLSIDFromProgID((kind + L".Application").c_str(), &clsid), "Office is not installed");
      CComPtr<IUnknown> existing;
      if (SUCCEEDED(GetActiveObject(clsid, nullptr, &existing)))
        throw std::runtime_error("Close this Office application before running the isolated smoke test.");
      Check(app.CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER), "Could not start Office");
      Put(app, L"Visible", kind == L"PowerPoint" ? CComVariant(-1L) : CComVariant(true));
      const auto collection = Child(app, kind == L"Word" ? L"Documents" : kind == L"Excel" ? L"Workbooks" : L"Presentations");
      doc = Object(Call(collection, L"Add"));
      std::cout << "Created test document" << std::endl;
      if (kind == L"PowerPoint") Call(Child(doc, L"Slides"), L"Add", {CComVariant(1L), CComVariant(12L)});
      auto window = Child(app, L"ActiveWindow");
      if (kind == L"PowerPoint") Put(window, L"ViewType", CComVariant(9L));
      auto host = std::make_unique<OfficeHost>(app, window);
      std::cout << "Connected host" << std::endl;
      Require(host->Handle("initialize", Json::object()).at("host") == Utf8(kind), "Wrong host");
      Require(host->Handle("getSelectedImage", Json::object()).is_null(), "Unexpected initial image");
      const auto target = host->Handle("captureTarget", {{"expected", nullptr}});
      std::cout << "Captured target" << std::endl;
      const std::string source = u8"flowchart TD\r\n\tA[中文😀] --> B[MixedCase]\n";
      Json write = {{"target", target}, {"code", source}, {"width", 120}, {"height", 72},
        {"pngBase64", "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aX1sAAAAASUVORK5CYII="}};
      const auto inserted = host->Handle("insertImage", write);
      std::cout << "Inserted image" << std::endl;
      Require(inserted.at("code") == source, "Insert lost source");
      auto selected = host->Handle("getSelectedImage", Json::object());
      Require(selected.at("code") == source, "Selection lost source");
      bool replayRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { replayRejected = true; }
      Require(replayRejected, "Write replay was accepted");
      write["target"] = host->Handle("captureTarget", {{"expected", selected}});
      const std::string updated = source + "B --> C[Updated]\n";
      write["code"] = updated;
      write["width"] = 240; // Fit the changed aspect ratio into the user's existing area.
      host->Handle("insertImage", write);
      auto images = kind == L"Word" ? Child(doc, L"InlineShapes")
        : kind == L"Excel" ? Child(Child(app, L"ActiveSheet"), L"Shapes")
        : Child(Item(Child(doc, L"Slides"), 1), L"Shapes");
      Require(Number(Get(images, L"Count")) == 1, "Update left duplicate images");
      Require(std::abs(Number(Get(Item(images, 1), L"Width")) - 120) < 0.1, "Update changed image size");
      Require(std::abs(Number(Get(Item(images, 1), L"Height")) - 36) < 0.1, "Update stretched the new aspect ratio");
      // A document edit made while the browser is rendering must not be overwritten.
      selected = host->Handle("getSelectedImage", Json::object());
      write["target"] = host->Handle("captureTarget", {{"expected", selected}});
      const auto original = Item(images, 1);
      CComPtr<IDispatch> tags;
      std::wstring previousCount;
      if (kind == L"PowerPoint") {
        tags = Child(original, L"Tags");
        previousCount = Text(Call(tags, L"Item", {CComVariant(L"MERMAID_SOURCE_COUNT")}));
        Call(tags, L"Add", {CComVariant(L"MERMAID_SOURCE_COUNT"), CComVariant(L"0")});
      } else Put(original, L"Title", CComVariant(L"Changed outside the editor"));
      bool changedRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { changedRejected = true; }
      Require(changedRejected, "A changed diagram was overwritten");
      Require(Number(Get(images, L"Count")) == 1, "Rejected update modified the document");
      if (tags) Call(tags, L"Add", {CComVariant(L"MERMAID_SOURCE_COUNT"), CComVariant(previousCount.c_str())});
      else Put(original, L"Title", CComVariant(kImageTitle));
      std::filesystem::create_directories(argv[2]);
      const auto path = std::filesystem::absolute(std::filesystem::path(argv[2]) /
        (kind + (kind == L"Word" ? L".docx" : kind == L"Excel" ? L".xlsx" : L".pptx")));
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
      Call(Item(images, 1), L"Select");
      host = std::make_unique<OfficeHost>(app, window);
      selected = host->Handle("getSelectedImage", Json::object());
      Require(selected.at("code") == updated, "Save/reopen lost source");
      write["target"] = host->Handle("captureTarget", {{"expected", selected}});
      Call(Item(images, 1), L"Delete");
      bool deletedRejected = false;
      try { host->Handle("insertImage", write); } catch (...) { deletedRejected = true; }
      Require(deletedRejected, "A deleted target was replaced");
      Require(Number(Get(images, L"Count")) == 0, "Rejected deleted target inserted an image");
      std::cout << Utf8(kind) << ": PNG insert, Unicode source, select, replace, size, replay/changed/deleted target protection and save/reopen passed\n";
      result = 0;
    } catch (const std::exception& error) { std::cerr << Utf8(kind) << ": " << error.what() << '\n'; }
    if (doc) {
      try {
        if (kind == L"PowerPoint") { Put(doc, L"Saved", CComVariant(-1L)); Call(doc, L"Close"); }
        else Call(doc, L"Close", {CComVariant(0L)});
      } catch (...) {}
    }
    if (app) { try { Call(app, L"Quit"); } catch (...) {} }
  }
  CoUninitialize();
  return result;
}
