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
    Require(DecodeSource(EncodeSource(source)) == source);
    Require(DecodeSource(source) == source);
    Require(!DecodeSource("MermaidSource:v2:{}"));
    Require(!DecodeSource("MermaidSource:v1:{broken"));
    Require(!DecodeSource("MermaidSource:v1:{\"code\":12}"));
    Require(DecodeTags(EncodeTags(source)) == source);
    Require(DecodeTags(EncodeTags(std::string(5000, 'a') + source)) == std::string(5000, 'a') + source);
    Reject([] { DecodeTags({"0Z"}); });
    Reject([] { DecodeTags({"A"}); });
    Reject([] { EncodeSource(std::string(kMaxSourceBytes + 1, 'x')); });
    Reject([] { Wide(std::string("\xFF")); });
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
    std::cout << checks << " native protocol checks passed\n";
    return 0;
  } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
