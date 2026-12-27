// The head of a request, for the parser of node:http (js/bao/http1.js). That one knows all the rules, and
// what to say when one is broken; here is only what most requests are: a head that is all there and has
// nothing wrong in it. For anything else the answer is undefined, and JavaScript reads it from the start.
#include "host.h"
#include <JavaScriptCore/CallFrame.h>
#include <JavaScriptCore/JSArrayBufferView.h>
#include <JavaScriptCore/JSCInlines.h>
#include <array>

namespace bao {
using namespace JSC;

namespace {
enum : uint8_t { kToken = 1, kValue = 2, kTarget = 4 };
constexpr auto kinds = [] {
    std::array<uint8_t, 256> is {};
    for (int c = 0; c < 256; c++) {
        if (c == '\t' || (c >= 32 && c != 127)) is[c] |= kValue;
        if (c > 32 && c != 127) is[c] |= kTarget;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) is[c] |= kToken;
    }
    for (char c : { '!', '#', '$', '%', '&', '\'', '*', '+', '-', '.', '^', '_', '`', '|', '~' }) is[static_cast<uint8_t>(c)] |= kToken;
    return is;
}();
struct Method { std::string_view name; int number; };
constexpr Method methods[] = { { "GET ", 1 }, { "POST ", 3 }, { "HEAD ", 2 }, { "PUT ", 4 }, { "DELETE ", 0 }, { "OPTIONS ", 6 }, { "PATCH ", 28 } }; // numbers of METHODS

// Whether how the message goes on may depend on this header: what #begin in js/bao/http1.js looks for.
bool isFraming(std::string_view name)
{
    auto is = [&](std::string_view lower) { return std::equal(name.begin(), name.end(), lower.begin(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; }); };
    switch (name.size()) {
    case 7: return is("upgrade");
    case 10: return is("connection");
    case 14: return is("content-length");
    case 17: return is("transfer-encoding");
    }
    return false;
}
std::span<const Latin1Character> latin1(std::string_view s) { return { reinterpret_cast<const Latin1Character*>(s.data()), s.size() }; }
}

// __bao_http1_request(bytes, at, limit): [names and values, where the head ends, the method's number, the
// minor version, the target, whether a header may say how it goes on], or undefined.
JSC_DEFINE_HOST_FUNCTION(readRequest, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    auto* view = dynamicDowncast<JSArrayBufferView>(callFrame->argument(0));
    if (!view || view->isDetached())
        return JSValue::encode(jsUndefined());
    size_t from = callFrame->argument(1).asNumber(), limit = callFrame->argument(2).asNumber();
    auto bytes = view->span();
    if (from >= bytes.size())
        return JSValue::encode(jsUndefined());
    std::string_view in(reinterpret_cast<const char*>(bytes.data()) + from, std::min(bytes.size() - from, limit));
    auto kind = [&](size_t i) { return kinds[static_cast<uint8_t>(in[i])]; };

    const Method* method = nullptr;
    for (auto& one : methods)
        if (in.starts_with(one.name)) {
            method = &one;
            break;
        }
    if (!method)
        return JSValue::encode(jsUndefined());
    size_t at = method->name.size(), target = at;
    while (at < in.size() && (kind(at) & kTarget)) at++;
    std::string_view url = in.substr(target, at - target), rest = in.substr(at);
    if (url.empty() || !(rest.starts_with(" HTTP/1.1\r\n") || rest.starts_with(" HTTP/1.0\r\n")))
        return JSValue::encode(jsUndefined());
    int minor = rest[8] - '0';
    at += 11;

    // Found first and made into strings after: most of what is wrong costs nothing then.
    struct Line { std::string_view name, value; };
    WTF::Vector<Line, 32> lines;
    bool framing = false;
    for (;;) {
        size_t start = at;
        while (at < in.size() && (kind(at) & kToken)) at++;
        if (at + 1 >= in.size())
            return JSValue::encode(jsUndefined());
        if (at == start) {
            if (in[at] != '\r' || in[at + 1] != '\n')
                return JSValue::encode(jsUndefined());
            at += 2;
            break;
        }
        if (in[at] != ':')
            return JSValue::encode(jsUndefined());
        std::string_view name = in.substr(start, at - start);
        size_t first = ++at;
        while (at < in.size() && (kind(at) & kValue)) at++;
        if (at + 1 >= in.size() || in[at] != '\r' || in[at + 1] != '\n')
            return JSValue::encode(jsUndefined());
        size_t last = at;
        while (first < last && (in[first] == ' ' || in[first] == '\t')) first++;
        while (last > first && (in[last - 1] == ' ' || in[last - 1] == '\t')) last--;
        lines.append({ name, in.substr(first, last - first) });
        framing |= isFraming(name);
        at += 2;
    }

    MarkedArgumentBuffer raw, all;
    for (auto& [name, value] : lines) {
        // Names are few, and become the names of properties.
        raw.append(jsString(vm, String(AtomString(latin1(name)))));
        raw.append(jsString(vm, String(latin1(value))));
    }
    auto* headers = constructArray(globalObject, static_cast<ArrayAllocationProfile*>(nullptr), raw);
    RETURN_IF_EXCEPTION(scope, {});
    all.append(headers);
    all.append(jsNumber(from + at));
    all.append(jsNumber(method->number));
    all.append(jsNumber(minor));
    all.append(jsString(vm, String(latin1(url))));
    all.append(jsBoolean(framing));
    RELEASE_AND_RETURN(scope, JSValue::encode(constructArray(globalObject, static_cast<ArrayAllocationProfile*>(nullptr), all)));
}

void addHttpFunctions(VM& vm, JSGlobalObject* globalObject)
{
    globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, "__bao_http1_request"_s), 3, readRequest,
        ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
}

} // namespace bao
