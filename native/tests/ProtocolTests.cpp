#include "Protocol.h"
#include <iostream>
#include <functional>

using namespace mermaid;
namespace {
int checks = 0;
void Require(bool value) { ++checks; if (!value) throw std::runtime_error("Assertion failed at check " + std::to_string(checks)); }
void Reject(const std::function<void()>& action) {
  bool failed = false;
  try { action(); } catch (const std::exception&) { failed = true; }
  Require(failed);
}
}
int main() {
  try {
    const std::string source = u8"flowchart TD\r\n\tA[中文😀] --> B[MixedCase]\n";
    // Pin the v1 wire format independently of the encoder/decoder roundtrip.
    const std::string versionedMetadata = u8R"(MermaidSource:v1:{"code":"flowchart TD\r\n\tA[中文😀] --> B[MixedCase]\n"})";
    Require(EncodeSource(source) == versionedMetadata);
    Require(DecodeSource(versionedMetadata) == source);
    Require(DecodeSource(EncodeSource(source)) == source);
    Require(!DecodeSource(source));
    Require(!DecodeSource(Json({{"code", source}}).dump()));
    Require(!DecodeSource(Json(source).dump()));
    Require(!DecodeSource("Mermaid diagram. Open Mermaid Editor to edit its source."));
    const std::string escaped = "graph LR\nA[\"Quote\\Backslash<&>\"] --> B\r\t";
    Require(DecodeSource(EncodeSource(escaped)) == escaped);
    Require(DecodeSource(R"(MermaidSource:v1:{"code":"\u4e2d\u6587\ud83d\ude00"})") == u8"中文😀");
    Require(!DecodeSource(""));
    Require(!DecodeSource("MermaidSource:v2:{}"));
    Require(!DecodeSource("MermaidSource:v1:{broken"));
    Require(!DecodeSource("MermaidSource:v1:{\"code\":12}"));
    for (const auto* invalid : {"null", "[]", "{}", "{\"code\":null}", "{\"code\":\"\"}"})
      Require(!DecodeSource(std::string("MermaidSource:v1:") + invalid));
    Require(!DecodeSource(std::string("MermaidSource:v1:{\"code\":\"\xFF\"}")));
    Require(DecodeSource(EncodeSource(std::string(kMaxSourceBytes, 'x'))) == std::string(kMaxSourceBytes, 'x'));
    Require(!DecodeSource("MermaidSource:v1:" + Json({{"code", std::string(kMaxSourceBytes + 1, 'x')}}).dump()));
    Reject([] { EncodeSource(std::string(kMaxSourceBytes + 1, 'x')); });
    Reject([] { Wide(std::string("\xFF")); });
    const Json draft = {{"code", ""}, {"theme", "dark"}, {"format", "svg"},
      {"loadedImage", {{"id", "picture-1"}, {"code", source}}}};
    Require(ValidateDraft(draft) == draft);
    auto invalidDraft = draft;
    invalidDraft["code"] = std::string(kMaxSourceBytes + 1, 'x');
    Reject([&] { ValidateDraft(invalidDraft); });
    invalidDraft = draft;
    invalidDraft["loadedImage"]["code"] = 123;
    Reject([&] { ValidateDraft(invalidDraft); });
    invalidDraft = draft;
    invalidDraft["format"] = "jpeg";
    Reject([&] { ValidateDraft(invalidDraft); });
    invalidDraft = draft;
    invalidDraft["code"] = "\xFF";
    Reject([&] { ValidateDraft(invalidDraft); });
    Require(IsTrustedPage(L"https://mermaid.office.local/index.html"));
    Require(!IsTrustedPage(L"https://mermaid.office.local.evil.test/index.html"));
    Require(!IsTrustedPage(L"https://mermaid.office.local/index.html?redirect=evil"));
    Require(!IsTrustedPage(L"file:///C:/test.html"));
    auto request = Json({{"protocol", 1}, {"id", "test"}, {"method", "initialize"}, {"params", Json::object()}});
    Require(ParseRequest(request.dump()).at("method") == "initialize");
    request["method"] = "executeCom";
    Reject([&] { ParseRequest(request.dump()); });
    request["method"] = "initialize";
    request["protocol"] = 2;
    Reject([&] { ParseRequest(request.dump()); });
    Receipts receipts;
    const auto id = receipts.Issue(1);
    receipts.Require(id, 2);
    receipts.Consume(id, 3);
    Reject([&] { receipts.Consume(id, 4); });
    const auto expired = receipts.Issue(100);
    Reject([&] { receipts.Require(expired, 120101); });
    Reject([] { DecodePng("not a png"); });
    Reject([] { DecodePng("SGVsbG8="); });
    const auto png = DecodePng("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aX1sAAAAASUVORK5CYII=");
    Require(png.size() > 33);
    const std::string svg = u8"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"-10 0 120 60\"><text>中文😀 &amp; SVG</text></svg>";
    const auto vector = DecodeSvg(svg);
    Require(std::string(vector.begin(), vector.end()) == svg);
    Require(!DecodeSvg("<?xml version=\"1.0\" encoding=\"UTF-8\"?>" + svg).empty());
    Reject([] { DecodeSvg(""); });
    Reject([] { DecodeSvg(std::string(kMaxSvgBytes + 1, 'x')); });
    Reject([] { DecodeSvg("<svg xmlns=\"http://www.w3.org/2000/svg\">\xFF</svg>"); });
    Reject([] { DecodeSvg("<html/>"); });
    Reject([] { DecodeSvg("<svg/>"); });
    Reject([] { DecodeSvg("<svg xmlns=\"http://www.w3.org/2000/svg\"><g></svg>"); });
    Reject([&] { DecodeSvg(svg + svg); });
    Reject([] { DecodeSvg("<!DOCTYPE svg [<!ENTITY file SYSTEM 'file:///C:/Windows/win.ini'>]><svg xmlns=\"http://www.w3.org/2000/svg\">&file;</svg>"); });
    Reject([] { DecodeSvg("<svg xmlns=\"http://www.w3.org/2000/svg\"><script/></svg>"); });
    Reject([] { DecodeSvg("<svg xmlns=\"http://www.w3.org/2000/svg\"><foreignObject/></svg>"); });
    std::cout << checks << " native protocol checks passed\n";
    return 0;
  } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
