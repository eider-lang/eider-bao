// The places in errors: where a file has a source map, `stack`, `line`, `column` and `sourceURL` tell the place in the
// file it was made from. core/sourcemaps.ei reads the maps, and only once an error asks for a place.
// On Windows the paths get their backslashes here as well.

#include "host.h"
#include "system.h"

#include <JavaScriptCore/ErrorInstance.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/SourceProvider.h>
#include <wtf/text/StringToIntegerConversion.h>

using namespace JSC;

extern "C" int32_t eider_read_map(const char* file);

namespace bao {

namespace {

constexpr std::string_view kLink = "sourceMappingURL=";

struct Place {
    int32_t line, column, source, sourceLine, sourceColumn;
};

} // namespace

struct SourceMap {
    Ref<SourceProvider> code;
    unsigned shift; // how much further on the columns of the first line are than in the file
    bool read = false;
    std::vector<std::string> sources;
    std::vector<Place> places;
};

static std::unordered_map<std::string, SourceMap>& maps()
{
    static thread_local std::unordered_map<std::string, SourceMap> all;
    return all;
}

static thread_local bool enabled = true;
void useSourceMaps(bool use) { enabled = use; }
void dropSourceMaps() { maps().clear(); }

// Only the last line can name a map.
void noteSourceMap(const std::string& file, std::string_view js, const SourceCode& code, unsigned shift)
{
    while (!js.empty() && isASCIIWhitespace(js.back()))
        js.remove_suffix(1);
    size_t start = js.rfind('\n');
    js.remove_prefix(start == js.npos ? 0 : start + 1);
    if ((js.starts_with("//# ") || js.starts_with("//@ ")) && js.substr(4).starts_with(kLink))
        maps().insert_or_assign(file, SourceMap { *code.provider(), shift, false, { }, { } });
    else if (!maps().empty())
        maps().erase(file);
}

static void read(const std::string& file, SourceMap& map)
{
    map.read = true;
    StringView source = map.code->source();
    size_t start = source.reverseFind("sourceMappingURL="_s);
    if (start == notFound)
        return;
    auto text = source.substring(start + kLink.size()).utf8();
    std::string link(text.data(), text.length());
    link.resize(std::min(link.size(), link.find_first_of(" \t\r\n")));
    bool inlined = link.starts_with("data:");
    if (!inlined && (file.find("/node_modules/") != file.npos || !isAbsolute(file)))
        return;
    if (!inlined && restricted()) {
        size_t slash = file.rfind('/');
        std::string at = isAbsolute(link) ? link : file.substr(0, slash + 1) + link;
        if (link.find("://") != link.npos || !mayRead(at))
            return;
    }
    // An error can be asked for its stack at any time, also while these are in use.
    std::string first = std::exchange(state().op.first, std::move(link)), result = std::exchange(state().result, { });
    // A compiled program can be anywhere, and its sources are not there.
    int code = eider_read_map(file == program.path ? "" : file.c_str());
    state().op.first = std::move(first);
    std::string table = std::exchange(state().result, std::move(result));
    if (code)
        return;
    size_t at = 0;
    for (size_t to; (to = table.find('\0', at)) != table.npos && to > at; at = to + 1)
        map.sources.push_back(table.substr(at, to - at));
    at++;
    map.places.resize((table.size() - at) / sizeof(Place));
    memcpy(map.places.data(), table.data() + at, map.places.size() * sizeof(Place));
    std::stable_sort(map.places.begin(), map.places.end(), [](const Place& a, const Place& b) { return std::tie(a.line, a.column) < std::tie(b.line, b.column); });
}

// Lines and columns from 1; false if this is not in a file with a map, or the map does not know it.
static bool follow(std::string& file, unsigned& line, unsigned& column)
{
    auto found = maps().find(file);
    if (found == maps().end() || !line || !column)
        return false;
    auto& map = found->second;
    if (!map.read)
        read(file, map);
    int32_t l = line - 1, c = column - 1;
    if (!l)
        c = std::max<int32_t>(0, c - map.shift);
    auto after = std::upper_bound(map.places.begin(), map.places.end(), std::pair(l, c), [](auto& at, const Place& p) { return at < std::pair(p.line, p.column); });
    if (after == map.places.begin())
        return false;
    const Place& p = *std::prev(after);
    if (p.line != l || p.source < 0)
        return false;
    file = map.sources[p.source];
    line = p.sourceLine + 1;
    column = p.sourceColumn + 1;
    return true;
}

// A stack: lines of `name@file:line:column`
static String mapped(const String& stack)
{
    StringBuilder out;
    bool changed = false, first = true;
    for (auto frame : StringView(stack).splitAllowingEmptyEntries('\n')) {
        if (!std::exchange(first, false))
            out.append('\n');
        size_t second = frame.reverseFind(':');
        size_t before = second == notFound || !second ? notFound : frame.reverseFind(':', second - 1);
        if (before != notFound) {
            auto line = parseInteger<unsigned>(frame.substring(before + 1, second - before - 1)), column = parseInteger<unsigned>(frame.substring(second + 1));
            size_t at = frame.find('@');
            size_t start = at == notFound || at > before ? 0 : at + 1;
            if (line && column) {
                auto name = frame.substring(start, before - start).utf8();
                std::string file(name.data(), name.length());
                unsigned l = *line, c = *column;
                bool known = enabled && follow(file, l, c);
                if (auto seen = asSeen(file); known || seen != file) {
                    out.append(frame.left(start), String::fromUTF8(seen.c_str()), ':', l, ':', c);
                    changed = true;
                    continue;
                }
            }
        }
        out.append(frame);
    }
    return changed ? out.toString() : stack;
}

// __bao_mapped(stack): for a stack that the engine did not write by the way below
JSC_DEFINE_HOST_FUNCTION(mappedStack, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    JSValue stack = callFrame->argument(0);
    if ((!kShownOtherwise && (!enabled || maps().empty())) || !stack.isString())
        return JSValue::encode(stack);
    auto scope = DECLARE_THROW_SCOPE(globalObject->vm());
    String text = asString(stack)->value(globalObject);
    RETURN_IF_EXCEPTION(scope, { });
    return JSValue::encode(jsString(globalObject->vm(), mapped(text)));
}

// __bao_source_maps(use)
JSC_DEFINE_HOST_FUNCTION(switchSourceMaps, (JSGlobalObject*, CallFrame* callFrame))
{
    useSourceMaps(callFrame->argument(0).isTrue());
    return JSValue::encode(jsUndefined());
}

// The engine writes an error's stack when it is first asked for, and has no say for its host in that. So errors get these
// methods in place of the engine's, which do the same and then look at what was written.
class PlacedError final : public ErrorInstance {
public:
    using Base = ErrorInstance;
    DECLARE_INFO;

    static bool getOwnPropertySlot(JSObject* object, JSGlobalObject* globalObject, PropertyName name, PropertySlot& slot)
    {
        write(object, globalObject, &name);
        return Base::getOwnPropertySlot(object, globalObject, name, slot);
    }
    static void getOwnSpecialPropertyNames(JSObject* object, JSGlobalObject* globalObject, PropertyNameArrayBuilder& names, DontEnumPropertiesMode mode)
    {
        if (mode == DontEnumPropertiesMode::Include)
            write(object, globalObject, nullptr);
        Base::getOwnSpecialPropertyNames(object, globalObject, names, mode);
    }
    static bool defineOwnProperty(JSObject* object, JSGlobalObject* globalObject, PropertyName name, const PropertyDescriptor& descriptor, bool shouldThrow)
    {
        write(object, globalObject, &name);
        return Base::defineOwnProperty(object, globalObject, name, descriptor, shouldThrow);
    }
    static bool put(JSCell* cell, JSGlobalObject* globalObject, PropertyName name, JSValue value, PutPropertySlot& slot)
    {
        if (write(asObject(cell), globalObject, &name))
            slot.disableCaching();
        return Base::put(cell, globalObject, name, value, slot);
    }
    static bool deleteProperty(JSCell* cell, JSGlobalObject* globalObject, PropertyName name, DeletePropertySlot& slot)
    {
        if (write(asObject(cell), globalObject, &name))
            slot.disableCaching();
        return Base::deleteProperty(cell, globalObject, name, slot);
    }

private:
    static bool write(JSObject* object, JSGlobalObject* globalObject, PropertyName* name)
    {
        VM& vm = globalObject->vm();
        auto* error = uncheckedDowncast<ErrorInstance>(object);
        auto& names = *vm.propertyNames;
        bool had = !!error->getDirect(vm, names.stack); // from Error.captureStackTrace
        if (!(name ? error->materializeErrorInfoIfNeeded(vm, *name) : error->materializeErrorInfoIfNeeded(vm)))
            return false;
        if (!kShownOtherwise && (!enabled || maps().empty()))
            return true;
        constexpr auto attributes = static_cast<unsigned>(PropertyAttribute::DontEnum);
        if (JSValue stack = error->getDirect(vm, names.stack); !had && stack && stack.isString()) {
            String text = asString(stack)->tryGetValue();
            if (String better = mapped(text); better != text)
                error->putDirect(vm, names.stack, jsString(vm, better), attributes);
        }
        JSValue url = error->getDirect(vm, names.sourceURL), line = error->getDirect(vm, names.line), column = error->getDirect(vm, names.column);
        if (url && url.isString() && line && line.isUInt32() && column && column.isUInt32()) {
            auto text = String(asString(url)->tryGetValue()).utf8();
            std::string file(text.data(), text.length());
            unsigned l = line.asUInt32(), c = column.asUInt32();
            bool known = enabled && follow(file, l, c);
            if (auto seen = asSeen(file); known || seen != file) {
                error->putDirect(vm, names.sourceURL, jsString(vm, String::fromUTF8(seen.c_str())), attributes);
                error->putDirect(vm, names.line, jsNumber(l), attributes);
                error->putDirect(vm, names.column, jsNumber(c), attributes);
            }
        }
        return true;
    }
};
static_assert(sizeof(PlacedError) == sizeof(ErrorInstance));
const ClassInfo PlacedError::s_info = { "Error"_s, &ErrorInstance::s_info, nullptr, nullptr, CREATE_METHOD_TABLE(PlacedError) };

// Before the first error: classes that extend Error take it from here.
void placeErrors(VM& vm, JSGlobalObject* globalObject)
{
    for (auto type : { ErrorType::Error, ErrorType::EvalError, ErrorType::RangeError, ErrorType::ReferenceError, ErrorType::SyntaxError, ErrorType::TypeError, ErrorType::URIError, ErrorType::AggregateError, ErrorType::SuppressedError }) {
        if (type == ErrorType::SuppressedError && !Options::useExplicitResourceManagement())
            continue; // the engine has none then
        auto* structure = globalObject->errorStructure(type);
        RELEASE_ASSERT(structure->classInfoForCells() == ErrorInstance::info());
        *reinterpret_cast<const ClassInfo**>(reinterpret_cast<char*>(structure) + Structure::classInfoOffset()) = PlacedError::info();
    }
    auto add = [&](ASCIILiteral name, NativeFunction function) {
        globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, name), 1, function, ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
    };
    add("__bao_mapped"_s, mappedStack);
    add("__bao_source_maps"_s, switchSourceMaps);
}

} // namespace bao
