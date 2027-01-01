// Node-API on values: what native addons, which are libraries that were compiled for Node, call to work with JavaScript.
// https://nodejs.org/api/n-api.html says what each function does; the order here is that of js_native_api.h.
#include "addons.h"

#include <JavaScriptCore/BigIntPrototype.h>
#include <JavaScriptCore/BuiltinNames.h>
#include <JavaScriptCore/CallData.h>
#include <JavaScriptCore/Completion.h>
#include <JavaScriptCore/ConstructData.h>
#include <JavaScriptCore/DateInstance.h>
#include <JavaScriptCore/Error.h>
#include <JavaScriptCore/FunctionPrototype.h>
#include <JavaScriptCore/ErrorInstance.h>
#include <JavaScriptCore/InternalFunction.h>
#include <JavaScriptCore/JSArray.h>
#include <JavaScriptCore/JSArrayBuffer.h>
#include <JavaScriptCore/JSBigInt.h>
#include <JavaScriptCore/JSDataView.h>
#include <JavaScriptCore/JSDestructibleObject.h>
#include <JavaScriptCore/JSGenericTypedArrayViewInlines.h>
#include <JavaScriptCore/JSTypedArrays.h>
#include <JavaScriptCore/ObjectConstructor.h>
#include <JavaScriptCore/PropertyNameArray.h>
#include <JavaScriptCore/Symbol.h>
#include <JavaScriptCore/TypedArrayController.h>
#include <wtf/text/ExternalStringImpl.h>
#include <wtf/text/MakeString.h>
#include <climits>
#include <cmath>

using namespace JSC;

// ---- Objects of our own

namespace bao {

// An external value; also what an object carries for `napi_wrap` and for a type tag, which no JavaScript sees.
class Carrier final : public JSDestructibleObject {
public:
    using Base = JSDestructibleObject;
    DECLARE_INFO;
    template<typename CellType, SubspaceAccess>
    static CompleteSubspace* subspaceFor(VM& vm) { return &vm.destructibleObjectSpace(); }
    static void destroy(JSCell* cell) { static_cast<Carrier*>(cell)->~Carrier(); }

    static Carrier* create(napi_env env, void* data, napi_type_tag tag = { })
    {
        VM& vm = env->vm;
        if (!env->carriers)
            env->carriers.set(vm, Structure::create(vm, env->global, jsNull(), TypeInfo(ObjectType, StructureFlags), info()));
        auto* carrier = new (NotNull, allocateCell<Carrier>(vm)) Carrier(vm, env->carriers.get(), data, tag);
        carrier->finishCreation(vm);
        return carrier;
    }

    void* data;
    napi_type_tag tag;

private:
    Carrier(VM& vm, Structure* structure, void* data, napi_type_tag tag)
        : Base(vm, structure)
        , data(data)
        , tag(tag)
    {
    }
};
const ClassInfo Carrier::s_info = { "External"_s, &Base::s_info, nullptr, nullptr, CREATE_METHOD_TABLE(Carrier) };

void** externalData(JSValue value)
{
    auto* carrier = dynamicDowncast<Carrier>(value);
    return carrier ? &carrier->data : nullptr;
}

// Two private names of the engine that it has on no object.
static Identifier wrapName(VM& vm) { return vm.propertyNames->builtinNames().wrapForValidIteratorCreatePrivateName(); }
static Identifier tagName(VM& vm) { return vm.propertyNames->builtinNames().createRemoteFunctionPrivateName(); }

static Carrier* carried(VM& vm, JSObject* object, const Identifier& name)
{
    JSValue value = object->getDirect(vm, name);
    return value ? uncheckedDowncast<Carrier>(asObject(value)) : nullptr;
}

} // namespace bao

using bao::Carrier;

// What a callback can ask for with its napi_callback_info.
struct napi_callback_info__ {
    CallFrame* frame;
    JSValue self, newTarget;
    void* data;
};

namespace bao {

// A function, or a class, that an addon made.
class AddonFunction final : public InternalFunction {
public:
    using Base = InternalFunction;
    DECLARE_INFO;
    template<typename CellType, SubspaceAccess>
    static CompleteSubspace* subspaceFor(VM& vm) { return &vm.cellSpace(); }

    static AddonFunction* create(napi_env env, const String& name, napi_callback callback, void* data)
    {
        VM& vm = env->vm;
        if (!env->functions)
            env->functions.set(vm, Structure::create(vm, env->global, env->global->functionPrototype(), TypeInfo(InternalFunctionType, StructureFlags), info()));
        auto* function = new (NotNull, allocateCell<AddonFunction>(vm)) AddonFunction(vm, env->functions.get(), env, callback, data);
        function->finishCreation(vm, 0, name);
        auto* prototype = constructEmptyObject(env->global);
        prototype->putDirect(vm, vm.propertyNames->constructor, function, static_cast<unsigned>(PropertyAttribute::DontEnum));
        function->putDirect(vm, vm.propertyNames->prototype, prototype, PropertyAttribute::DontEnum | PropertyAttribute::DontDelete);
        return function;
    }

    napi_env env;
    napi_callback callback;
    void* data;

private:
    AddonFunction(VM& vm, Structure* structure, napi_env env, napi_callback callback, void* data)
        : Base(vm, structure, run<false>, run<true>)
        , env(env)
        , callback(callback)
        , data(data)
    {
    }

    template<bool constructs>
    static EncodedJSValue JSC_HOST_CALL_ATTRIBUTES run(JSGlobalObject* globalObject, CallFrame* frame)
    {
        VM& vm = globalObject->vm();
        auto scope = DECLARE_THROW_SCOPE(vm);
        auto* self = uncheckedDowncast<AddonFunction>(asObject(frame->jsCallee()));
        if (!vm.isSafeToRecurse()) [[unlikely]] {
            throwStackOverflowError(globalObject, scope);
            return { };
        }
        napi_callback_info__ info { frame, jsUndefined(), JSValue(), self->data };
        if (constructs) {
            JSObject* target = asObject(frame->newTarget());
            JSValue prototype = target->get(globalObject, vm.propertyNames->prototype);
            RETURN_IF_EXCEPTION(scope, { });
            info.newTarget = target;
            info.self = constructEmptyObject(globalObject, prototype.isObject() ? asObject(prototype) : globalObject->objectPrototype());
        } else {
            info.self = frame->thisValue();
            if (info.self.isUndefinedOrNull())
                info.self = globalObject->globalThis();
        }
        JSValue result;
        enter(self->env, [&] { result = valueOf(self->callback(self->env, &info)); });
        RETURN_IF_EXCEPTION(scope, { });
        EnsureStillAliveScope alive(info.self);
        if (constructs && !(result && result.isObject()))
            return JSValue::encode(info.self);
        return JSValue::encode(result ? result : jsUndefined());
    }
};
const ClassInfo AddonFunction::s_info = { "Function"_s, &Base::s_info, nullptr, nullptr, CREATE_METHOD_TABLE(AddonFunction) };

void enter(napi_env env, const std::function<void()>& run)
{
    size_t mark = env->handles.size();
    int scopes = env->scopes, callbackScopes = env->callbackScopes;
    JSValue before = std::exchange(env->thrown, JSValue());
    env->set(napi_ok);
    run();
    env->handles.resize(mark);
    env->scopes = scopes;
    env->callbackScopes = callbackScopes;
    JSValue thrown = std::exchange(env->thrown, before);
    if (thrown && !env->vm.hasPendingTerminationException()) {
        auto scope = DECLARE_THROW_SCOPE(env->vm);
        throwException(env->global, scope, thrown);
    }
}

} // namespace bao

using bao::AddonFunction;

// ---- References

napi_ref__::napi_ref__(napi_env env, JSValue value, uint32_t count, bool addons, napi_finalize run, void* data, void* hint)
    : env(env)
    , count(count)
    , addons(addons)
    , run(run)
    , data(data)
    , hint(hint)
{
    place = env->references.insert(env->references.begin(), this);
    strong.set(env->vm, value);
    hold();
}

napi_ref__::~napi_ref__()
{
    (closed ? env->ended : env->references).erase(place);
    if (waits)
        std::erase(env->dead, this);
}

void napi_ref__::finalize(JSC::Handle<Unknown>, void*)
{
    weak.clear();
    if (!run && addons)
        return;
    waits = true;
    env->dead.push_back(this);
    bao::wakeAddons();
}

void napi_ref__::hold()
{
    if (count) {
        if (!strong && weak)
            strong.set(env->vm, weak.get());
        weak.clear();
    } else if (strong) {
        JSValue value = strong.get();
        if (value.isSymbol() && asSymbol(value)->uid().isRegistered()) // Symbol.for always finds it again
            return;
        if (value.isObject() || value.isSymbol())
            weak = Weak<JSCell>(value.asCell(), this);
        strong.clear();
    }
}

JSValue napi_ref__::value() const
{
    if (strong)
        return strong.get();
    return weak ? JSValue(weak.get()) : JSValue();
}

void napi_ref__::end()
{
    waits = false;
    auto* finalizer = std::exchange(run, nullptr);
    auto *env = this->env;
    void *data = this->data, *hint = this->hint;
    // The finalizer of one that is the addon's may delete it.
    if (!addons)
        delete this;
    if (finalizer)
        finalizer(env, data, hint);
}

void napi_ref__::close()
{
    strong.clear();
    weak.clear();
    closed = true;
    env->ended.splice(env->ended.begin(), env->references, place);
    auto* finalizer = std::exchange(run, nullptr);
    auto *env = this->env;
    void *data = this->data, *hint = this->hint;
    if (!addons)
        delete this;
    if (finalizer)
        finalizer(env, data, hint);
}

napi_env__::~napi_env__()
{
    while (!ended.empty())
        delete ended.front();
}

bool napi_env__::caught(TopExceptionScope& scope)
{
    auto* exception = scope.exception();
    if (!exception) [[likely]]
        return false;
    if (!vm.hasPendingTerminationException()) {
        thrown = exception->value();
        scope.clearException();
    }
    return true;
}

// ---- Beginnings and ends of the functions

#define CHECK_ENV() \
    if (!env) \
        return napi_invalid_arg
#define CHECK(condition, status) \
    if (!(condition)) \
        return env->set(status)
#define NEED(argument) CHECK(argument, napi_invalid_arg)
// For those that may run JavaScript.
#define BEGIN() \
    CHECK_ENV(); \
    CHECK(!env->thrown, napi_pending_exception); \
    CHECK(env->mayRun(), env->version >= 10 ? napi_cannot_run_js : napi_pending_exception); \
    env->set(napi_ok); \
    [[maybe_unused]] VM& vm = env->vm; \
    [[maybe_unused]] JSGlobalObject* global = env->global; \
    auto scope = DECLARE_TOP_EXCEPTION_SCOPE(vm)
#define CAUGHT() \
    if (env->caught(scope)) \
        return env->set(napi_pending_exception)
#define DONE() return env->set(napi_ok)

static constexpr size_t kLongest = INT_MAX;

static bool takes(const void* text, size_t length)
{
    return (text || !length) && (length == NAPI_AUTO_LENGTH || length <= kLongest);
}
static String fromLatin1(const char* text, size_t length)
{
    return text ? String(std::span { reinterpret_cast<const Latin1Character*>(text), length == NAPI_AUTO_LENGTH ? strlen(text) : length }) : emptyString();
}
static String fromUTF8(const char* text, size_t length = NAPI_AUTO_LENGTH)
{
    return text ? String::fromUTF8ReplacingInvalidSequences(std::span { reinterpret_cast<const char8_t*>(text), length == NAPI_AUTO_LENGTH ? strlen(text) : length }) : emptyString();
}
static String fromUTF16(const char16_t* text, size_t length)
{
    return text ? String(std::span { text, length == NAPI_AUTO_LENGTH ? std::char_traits<char16_t>::length(text) : length }) : emptyString();
}
static Identifier named(VM& vm, const char* text) { return Identifier::fromString(vm, fromUTF8(text)); }

// The object that a value is or stands for; nullptr for undefined and null.
static JSObject* objectFor(JSGlobalObject* global, napi_value value)
{
    JSValue v = valueOf(value);
    return v.isUndefinedOrNull() ? nullptr : v.toObject(global);
}

// Without `out` how long the text is; else as much of it as there is room for, and a 0.
template<typename Unit, typename Text>
static void copyText(const Text& text, size_t size, Unit* out, size_t room, size_t* result)
{
    if (!out) {
        *result = size;
        return;
    }
    size_t n = room ? std::min(size, room - 1) : 0;
    for (size_t i = 0; i < n; i++)
        out[i] = static_cast<Unit>(text[i]);
    if (room)
        out[n] = 0;
    if (result)
        *result = n;
}

extern "C" {

napi_status napi_get_last_error_info(node_api_basic_env env, const napi_extended_error_info** result)
{
    static const char* const kTexts[] = { nullptr, "Invalid argument", "An object was expected", "A string was expected", "A string or symbol was expected",
        "A function was expected", "A number was expected", "A boolean was expected", "An array was expected", "Unknown failure", "An exception is pending",
        "The async work item was cancelled", "napi_escape_handle already called on scope", "Invalid handle scope usage", "Invalid callback scope usage",
        "Thread-safe function queue is full", "Thread-safe function handle is closing", "A bigint was expected", "A date was expected", "An arraybuffer was expected",
        "A detachable arraybuffer was expected", "Main thread would deadlock", "External buffers are not allowed", "Cannot run JavaScript" };
    CHECK_ENV();
    NEED(result);
    if (env->last.error_code < std::size(kTexts))
        env->last.error_message = kTexts[env->last.error_code];
    *result = &env->last;
    return napi_ok;
}

// ---- Values that are always there

napi_status napi_get_undefined(napi_env env, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(jsUndefined());
    DONE();
}
napi_status napi_get_null(napi_env env, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(jsNull());
    DONE();
}
napi_status napi_get_global(napi_env env, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(env->global->globalThis());
    DONE();
}
napi_status napi_get_boolean(napi_env env, bool value, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(jsBoolean(value));
    DONE();
}

// ---- New ones

napi_status napi_create_object(napi_env env, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(constructEmptyObject(env->global));
    DONE();
}

napi_status node_api_create_object_with_properties(napi_env env, napi_value prototype, const napi_value* names, const napi_value* values, size_t count, napi_value* result)
{
    BEGIN();
    NEED(result);
    NEED(!count || (names && values));
    JSObject* object;
    if (!prototype || valueOf(prototype).isNull())
        object = constructEmptyObject(vm, global->nullPrototypeObjectStructure());
    else {
        CHECK(valueOf(prototype).isObject(), napi_object_expected);
        object = constructEmptyObject(global, asObject(valueOf(prototype)));
    }
    *result = env->give(object);
    for (size_t i = 0; i < count; i++) {
        CHECK(valueOf(names[i]).isString() || valueOf(names[i]).isSymbol(), napi_name_expected);
        auto name = valueOf(names[i]).toPropertyKey(global);
        CAUGHT();
        object->putDirectMayBeIndex(global, name, valueOf(values[i]));
        CAUGHT();
    }
    DONE();
}

napi_status napi_create_array(napi_env env, napi_value* result) { return napi_create_array_with_length(env, 0, result); }
napi_status napi_create_array_with_length(napi_env env, size_t length, napi_value* result)
{
    BEGIN();
    NEED(result);
    auto* array = constructEmptyArray(global, nullptr, static_cast<unsigned>(std::min<size_t>(length, INT_MAX)));
    CAUGHT();
    *result = env->give(array);
    DONE();
}

#define CREATE_NUMBER(name, type) \
    napi_status name(napi_env env, type value, napi_value* result) \
    { \
        CHECK_ENV(); \
        NEED(result); \
        *result = env->give(jsNumber(value)); \
        DONE(); \
    }
napi_status napi_create_double(napi_env env, double value, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->give(jsNumber(purifyNaN(value)));
    DONE();
}
CREATE_NUMBER(napi_create_int32, int32_t)
CREATE_NUMBER(napi_create_uint32, uint32_t)
CREATE_NUMBER(napi_create_int64, int64_t)

#define CREATE_STRING(name, type, from) \
    napi_status name(napi_env env, const type* text, size_t length, napi_value* result) \
    { \
        CHECK_ENV(); \
        NEED(result); \
        NEED(takes(text, length)); \
        *result = env->give(jsString(env->vm, from(text, length))); \
        DONE(); \
    }
CREATE_STRING(napi_create_string_latin1, char, fromLatin1)
CREATE_STRING(napi_create_string_utf8, char, fromUTF8)
CREATE_STRING(napi_create_string_utf16, char16_t, fromUTF16)
CREATE_STRING(node_api_create_property_key_latin1, char, fromLatin1)
CREATE_STRING(node_api_create_property_key_utf8, char, fromUTF8)
CREATE_STRING(node_api_create_property_key_utf16, char16_t, fromUTF16)

// The text stays where it is until the engine has no use for it.
#define CREATE_EXTERNAL_STRING(name, type, unit, size) \
    napi_status name(napi_env env, type* text, size_t length, node_api_basic_finalize run, void* hint, napi_value* result, bool* copied) \
    { \
        CHECK_ENV(); \
        NEED(result); \
        NEED(takes(text, length)); \
        if (length == NAPI_AUTO_LENGTH) \
            length = size(text); \
        env->users++; \
        auto string = ExternalStringImpl::create(std::span { reinterpret_cast<const unit*>(text), length }, [env, run, hint](auto*, void* at, unsigned) { \
            bao::callLater(env, { run, at, hint }); \
            bao::release(env); \
        }); \
        *result = env->give(jsString(env->vm, String(Ref<StringImpl>(WTF::move(string))))); \
        if (copied) \
            *copied = false; \
        DONE(); \
    }
CREATE_EXTERNAL_STRING(node_api_create_external_string_latin1, char, Latin1Character, strlen)
CREATE_EXTERNAL_STRING(node_api_create_external_string_utf16, char16_t, char16_t, std::char_traits<char16_t>::length)

napi_status napi_create_symbol(napi_env env, napi_value description, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    if (!description)
        *result = env->give(Symbol::create(env->vm));
    else {
        CHECK(valueOf(description).isString(), napi_string_expected);
        *result = env->give(Symbol::createWithDescription(env->vm, asString(valueOf(description))->value(env->global)));
    }
    DONE();
}
napi_status node_api_symbol_for(napi_env env, const char* text, size_t length, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    NEED(takes(text, length));
    *result = env->give(Symbol::create(env->vm, env->vm.symbolRegistry().symbolForKey(fromUTF8(text, length)).get()));
    DONE();
}

napi_status napi_create_function(napi_env env, const char* name, size_t length, napi_callback callback, void* data, napi_value* result)
{
    BEGIN();
    NEED(result);
    NEED(callback);
    NEED(!name || takes(name, length));
    auto* function = AddonFunction::create(env, fromUTF8(name, length), callback, data);
    *result = env->give(function);
    DONE();
}

// ---- Errors

static void setCode(napi_env env, JSObject* error, JSValue code)
{
    if (code && !code.isUndefinedOrNull())
        error->putDirect(env->vm, Identifier::fromString(env->vm, "code"_s), code);
}

using MakeError = JSObject* (*)(JSGlobalObject*, const String&);
static napi_status newError(napi_env env, napi_value code, napi_value message, napi_value* result, MakeError make)
{
    CHECK_ENV();
    NEED(message);
    NEED(result);
    CHECK(valueOf(message).isString(), napi_string_expected);
    CHECK(!code || valueOf(code).isString(), napi_string_expected);
    auto scope = DECLARE_TOP_EXCEPTION_SCOPE(env->vm);
    JSObject* error = make(env->global, asString(valueOf(message))->value(env->global));
    *result = env->give(error);
    setCode(env, error, code ? valueOf(code) : JSValue());
    CAUGHT();
    DONE();
}
static napi_status throwNew(napi_env env, const char* code, const char* message, MakeError make)
{
    BEGIN();
    JSObject* error = make(global, fromUTF8(message));
    env->thrown = error;
    setCode(env, error, code ? JSValue(jsString(vm, fromUTF8(code))) : JSValue());
    DONE();
}
#define ERRORS(create, raise, make) \
    napi_status create(napi_env env, napi_value code, napi_value message, napi_value* result) { return newError(env, code, message, result, make); } \
    napi_status raise(napi_env env, const char* code, const char* message) { return throwNew(env, code, message, make); }
ERRORS(napi_create_error, napi_throw_error, createError)
ERRORS(napi_create_type_error, napi_throw_type_error, createTypeError)
ERRORS(napi_create_range_error, napi_throw_range_error, createRangeError)
ERRORS(node_api_create_syntax_error, node_api_throw_syntax_error, createSyntaxError)

napi_status napi_throw(napi_env env, napi_value error)
{
    BEGIN();
    NEED(error);
    env->thrown = valueOf(error);
    DONE();
}
napi_status napi_is_error(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).isCell() && valueOf(value).asCell()->inherits<ErrorInstance>();
    DONE();
}
napi_status napi_is_exception_pending(napi_env env, bool* result)
{
    CHECK_ENV();
    NEED(result);
    *result = !!env->thrown;
    DONE();
}
napi_status napi_get_and_clear_last_exception(napi_env env, napi_value* result)
{
    CHECK_ENV();
    NEED(result);
    JSValue thrown = std::exchange(env->thrown, JSValue());
    *result = env->give(thrown ? thrown : jsUndefined());
    DONE();
}

// ---- What a value is, and as one of C

napi_status napi_typeof(napi_env env, napi_value value, napi_valuetype* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    JSValue v = valueOf(value);
    if (v.isNumber())
        *result = napi_number;
    else if (v.isBigInt())
        *result = napi_bigint;
    else if (v.isString())
        *result = napi_string;
    else if (v.isCallable())
        *result = napi_function;
    else if (bao::externalData(v))
        *result = napi_external;
    else if (v.isObject())
        *result = napi_object;
    else if (v.isBoolean())
        *result = napi_boolean;
    else if (v.isSymbol())
        *result = napi_symbol;
    else if (v.isUndefined())
        *result = napi_undefined;
    else
        *result = napi_null;
    DONE();
}

#define GET_NUMBER(name, type, convert) \
    napi_status name(napi_env env, napi_value value, type* result) \
    { \
        CHECK_ENV(); \
        NEED(value); \
        NEED(result); \
        CHECK(valueOf(value).isNumber(), napi_number_expected); \
        double number = valueOf(value).asNumber(); \
        *result = convert; \
        DONE(); \
    }
GET_NUMBER(napi_get_value_double, double, number)
GET_NUMBER(napi_get_value_int32, int32_t, std::isfinite(number) ? toInt32(number) : 0)
GET_NUMBER(napi_get_value_uint32, uint32_t, std::isfinite(number) ? static_cast<uint32_t>(toInt32(number)) : 0)
// As V8 does it on x86: what is out of range, on either side, is the least number, but for what is above it.
GET_NUMBER(napi_get_value_int64, int64_t, !std::isfinite(number) ? 0 : number >= 0x1p63 ? INT64_MAX : number <= -0x1p63 ? INT64_MIN : static_cast<int64_t>(number))

napi_status napi_get_value_bool(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    CHECK(valueOf(value).isBoolean(), napi_boolean_expected);
    *result = valueOf(value).asBoolean();
    DONE();
}

#define GET_STRING(name, type) \
    napi_status name(napi_env env, napi_value value, type* out, size_t room, size_t* result) \
    { \
        CHECK_ENV(); \
        NEED(value); \
        CHECK(valueOf(value).isString(), napi_string_expected); \
        NEED(out || result); \
        String text = asString(valueOf(value))->value(env->global); \
        copyText(text, text.length(), out, room, result); \
        DONE(); \
    }
GET_STRING(napi_get_value_string_latin1, char)
GET_STRING(napi_get_value_string_utf16, char16_t)
napi_status napi_get_value_string_utf8(napi_env env, napi_value value, char* out, size_t room, size_t* result)
{
    CHECK_ENV();
    NEED(value);
    CHECK(valueOf(value).isString(), napi_string_expected);
    NEED(out || result);
    CString text = asString(valueOf(value))->value(env->global)->utf8(StrictConversionReplacingUnpairedSurrogatesWithFFFD);
    size_t size = text.length();
    // No part of a character.
    if (out && room && size >= room)
        for (size = room - 1; size && (text.data()[size] & 0xc0) == 0x80;)
            size--;
    copyText(text.data(), size, out, room, result);
    DONE();
}

napi_status napi_coerce_to_bool(napi_env env, napi_value value, napi_value* result)
{
    BEGIN();
    NEED(value);
    NEED(result);
    *result = env->give(jsBoolean(valueOf(value).toBoolean(global)));
    DONE();
}
#define COERCE(name, convert) \
    napi_status name(napi_env env, napi_value value, napi_value* result) \
    { \
        BEGIN(); \
        NEED(value); \
        NEED(result); \
        JSValue v = convert; \
        CAUGHT(); \
        *result = env->give(v); \
        DONE(); \
    }
COERCE(napi_coerce_to_number, jsNumber(valueOf(value).toNumber(global)))
COERCE(napi_coerce_to_string, valueOf(value).toString(global))
napi_status napi_coerce_to_object(napi_env env, napi_value value, napi_value* result)
{
    BEGIN();
    NEED(value);
    NEED(result);
    JSObject* object = objectFor(global, value);
    CAUGHT();
    CHECK(object, napi_object_expected);
    *result = env->give(object);
    DONE();
}

// ---- Properties

#define OBJECT() \
    NEED(object); \
    JSObject* on = objectFor(global, object); \
    CAUGHT(); \
    CHECK(on, napi_object_expected)
#define KEY() \
    auto name = valueOf(key).toPropertyKey(global); \
    CAUGHT()

napi_status node_api_set_prototype(napi_env env, napi_value object, napi_value value)
{
    BEGIN();
    NEED(value);
    OBJECT();
    on->setPrototype(vm, global, valueOf(value), true);
    CAUGHT();
    DONE();
}
napi_status napi_get_prototype(napi_env env, napi_value object, napi_value* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    JSValue prototype = on->getPrototype(global);
    CAUGHT();
    *result = env->give(prototype);
    DONE();
}

static bool put(JSGlobalObject* global, JSObject* on, PropertyName name, JSValue value)
{
    PutPropertySlot slot(on, false);
    return on->methodTable()->put(on, global, name, value, slot);
}

napi_status napi_set_property(napi_env env, napi_value object, napi_value key, napi_value value)
{
    BEGIN();
    NEED(key);
    NEED(value);
    OBJECT();
    KEY();
    put(global, on, name, valueOf(value));
    CAUGHT();
    DONE();
}
napi_status napi_has_property(napi_env env, napi_value object, napi_value key, bool* result)
{
    BEGIN();
    NEED(result);
    NEED(key);
    OBJECT();
    KEY();
    *result = on->hasProperty(global, name);
    CAUGHT();
    DONE();
}
napi_status napi_get_property(napi_env env, napi_value object, napi_value key, napi_value* result)
{
    BEGIN();
    NEED(key);
    NEED(result);
    OBJECT();
    KEY();
    JSValue value = on->get(global, name);
    CAUGHT();
    *result = env->give(value);
    DONE();
}
napi_status napi_delete_property(napi_env env, napi_value object, napi_value key, bool* result)
{
    BEGIN();
    NEED(key);
    OBJECT();
    KEY();
    bool gone = JSCell::deleteProperty(on, global, name);
    CAUGHT();
    if (result)
        *result = gone;
    DONE();
}
napi_status napi_has_own_property(napi_env env, napi_value object, napi_value key, bool* result)
{
    BEGIN();
    NEED(key);
    NEED(result);
    OBJECT();
    CHECK(valueOf(key).isString() || valueOf(key).isSymbol(), napi_name_expected);
    KEY();
    *result = on->hasOwnProperty(global, name);
    CAUGHT();
    DONE();
}

napi_status napi_set_named_property(napi_env env, napi_value object, const char* name, napi_value value)
{
    BEGIN();
    NEED(value);
    OBJECT();
    NEED(name);
    put(global, on, named(vm, name), valueOf(value));
    CAUGHT();
    DONE();
}
napi_status napi_has_named_property(napi_env env, napi_value object, const char* name, bool* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    NEED(name);
    *result = on->hasProperty(global, named(vm, name));
    CAUGHT();
    DONE();
}
napi_status napi_get_named_property(napi_env env, napi_value object, const char* name, napi_value* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    NEED(name);
    JSValue value = on->get(global, named(vm, name));
    CAUGHT();
    *result = env->give(value);
    DONE();
}

napi_status napi_set_element(napi_env env, napi_value object, uint32_t index, napi_value value)
{
    BEGIN();
    NEED(value);
    OBJECT();
    on->methodTable()->putByIndex(on, global, index, valueOf(value), false);
    CAUGHT();
    DONE();
}
napi_status napi_has_element(napi_env env, napi_value object, uint32_t index, bool* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    *result = on->hasProperty(global, index);
    CAUGHT();
    DONE();
}
napi_status napi_get_element(napi_env env, napi_value object, uint32_t index, napi_value* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    JSValue value = on->get(global, index);
    CAUGHT();
    *result = env->give(value);
    DONE();
}
napi_status napi_delete_element(napi_env env, napi_value object, uint32_t index, bool* result)
{
    BEGIN();
    OBJECT();
    bool gone = on->deleteProperty(global, index);
    CAUGHT();
    if (result)
        *result = gone;
    DONE();
}

napi_status napi_get_all_property_names(napi_env env, napi_value object, napi_key_collection_mode mode, napi_key_filter filter, napi_key_conversion conversion, napi_value* result)
{
    BEGIN();
    NEED(result);
    OBJECT();
    NEED(mode == napi_key_include_prototypes || mode == napi_key_own_only);
    NEED(conversion == napi_key_keep_numbers || conversion == napi_key_numbers_to_strings);
    bool strings = !(filter & napi_key_skip_strings), symbols = !(filter & napi_key_skip_symbols);
    MarkedArgumentBuffer found;
    UncheckedKeyHashSet<RefPtr<UniquedStringImpl>> seen;
    for (JSObject* at = on; at;) {
        PropertyNameArrayBuilder names(vm, PropertyNameMode::StringsAndSymbols, PrivateSymbolMode::Exclude);
        at->methodTable()->getOwnPropertyNames(at, global, names, DontEnumPropertiesMode::Include);
        CAUGHT();
        for (size_t i = 0; i < names.size(); i++) {
            const Identifier& name = names[i];
            if (!seen.add(name.impl()).isNewEntry || (name.isSymbol() ? !symbols : !strings))
                continue;
            if (filter & (napi_key_writable | napi_key_enumerable | napi_key_configurable)) {
                PropertyDescriptor descriptor;
                bool has = at->getOwnPropertyDescriptor(global, name, descriptor);
                CAUGHT();
                if (!has || (filter & napi_key_writable && !descriptor.isAccessorDescriptor() && !descriptor.writable())
                    || (filter & napi_key_enumerable && !descriptor.enumerable()) || (filter & napi_key_configurable && !descriptor.configurable()))
                    continue;
            }
            auto index = parseIndex(name);
            if (name.isSymbol())
                found.append(Symbol::create(vm, static_cast<SymbolImpl&>(*name.impl())));
            else if (index && conversion == napi_key_keep_numbers)
                found.append(jsNumber(*index));
            else
                found.append(jsString(vm, name.string()));
        }
        if (mode == napi_key_own_only)
            break;
        JSValue next = at->getPrototype(global);
        CAUGHT();
        at = next.isObject() ? asObject(next) : nullptr;
    }
    auto* array = constructArray(global, static_cast<ArrayAllocationProfile*>(nullptr), found);
    CAUGHT();
    *result = env->give(array);
    DONE();
}
napi_status napi_get_property_names(napi_env env, napi_value object, napi_value* result)
{
    return napi_get_all_property_names(env, object, napi_key_include_prototypes, static_cast<napi_key_filter>(napi_key_enumerable | napi_key_skip_symbols), napi_key_numbers_to_strings, result);
}

static napi_status define(napi_env env, TopExceptionScope& scope, JSObject* on, const napi_property_descriptor& p)
{
    VM& vm = env->vm;
    JSGlobalObject* global = env->global;
    Identifier name;
    if (p.utf8name)
        name = named(vm, p.utf8name);
    else {
        CHECK(p.name && (valueOf(p.name).isString() || valueOf(p.name).isSymbol()), napi_name_expected);
        name = valueOf(p.name).toPropertyKey(global);
        CAUGHT();
    }
    String title = name.isSymbol() ? emptyString() : name.string();
    PropertyDescriptor descriptor;
    descriptor.setEnumerable(p.attributes & napi_enumerable);
    descriptor.setConfigurable(p.attributes & napi_configurable);
    if (p.getter || p.setter) {
        if (p.getter)
            descriptor.setGetter(AddonFunction::create(env, title, p.getter, p.data));
        if (p.setter)
            descriptor.setSetter(AddonFunction::create(env, title, p.setter, p.data));
    } else {
        NEED(p.method || p.value);
        descriptor.setValue(p.method ? JSValue(AddonFunction::create(env, title, p.method, p.data)) : valueOf(p.value));
        descriptor.setWritable(p.attributes & napi_writable);
    }
    bool defined = on->methodTable()->defineOwnProperty(on, global, name, descriptor, false);
    CAUGHT();
    CHECK(defined, napi_invalid_arg);
    DONE();
}

napi_status napi_define_properties(napi_env env, napi_value object, size_t count, const napi_property_descriptor* properties)
{
    BEGIN();
    NEED(!count || properties);
    NEED(object);
    CHECK(valueOf(object).isObject(), napi_object_expected);
    for (size_t i = 0; i < count; i++) {
        napi_status status = define(env, scope, asObject(valueOf(object)), properties[i]);
        if (status != napi_ok)
            return status;
    }
    DONE();
}

napi_status napi_define_class(napi_env env, const char* name, size_t length, napi_callback constructor, void* data, size_t count, const napi_property_descriptor* properties, napi_value* result)
{
    BEGIN();
    NEED(result);
    NEED(constructor);
    NEED(!count || properties);
    NEED(takes(name, length));
    napi_value made;
    napi_status status = napi_create_function(env, name, length, constructor, data, &made);
    if (status != napi_ok)
        return status;
    JSObject* function = asObject(valueOf(made));
    JSObject* prototype = asObject(function->getDirect(vm, vm.propertyNames->prototype));
    for (size_t i = 0; i < count; i++) {
        status = define(env, scope, properties[i].attributes & napi_static ? function : prototype, properties[i]);
        if (status != napi_ok)
            return status;
    }
    *result = made;
    DONE();
}

napi_status napi_object_freeze(napi_env env, napi_value object)
{
    BEGIN();
    OBJECT();
    objectConstructorFreeze(global, on);
    CAUGHT();
    DONE();
}
napi_status napi_object_seal(napi_env env, napi_value object)
{
    BEGIN();
    OBJECT();
    objectConstructorSeal(global, on);
    CAUGHT();
    DONE();
}

napi_status napi_is_array(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).inherits<JSArray>();
    DONE();
}
napi_status napi_get_array_length(napi_env env, napi_value value, uint32_t* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    auto* array = dynamicDowncast<JSArray>(valueOf(value));
    CHECK(array, napi_array_expected);
    *result = array->length();
    DONE();
}
napi_status napi_strict_equals(napi_env env, napi_value a, napi_value b, bool* result)
{
    BEGIN();
    NEED(a);
    NEED(b);
    NEED(result);
    *result = JSValue::strictEqual(global, valueOf(a), valueOf(b));
    CAUGHT();
    DONE();
}

// ---- Functions

napi_status napi_call_function(napi_env env, napi_value self, napi_value function, size_t count, const napi_value* given, napi_value* result)
{
    BEGIN();
    NEED(!count || given);
    NEED(function);
    CHECK(valueOf(function).isCallable(), napi_function_expected);
    MarkedArgumentBuffer arguments;
    for (size_t i = 0; i < count; i++)
        arguments.append(valueOf(given[i]));
    JSValue value = call(global, valueOf(function), self ? valueOf(self) : jsUndefined(), arguments, "not a function"_s);
    CAUGHT();
    if (result)
        *result = env->give(value);
    DONE();
}
napi_status napi_new_instance(napi_env env, napi_value constructor, size_t count, const napi_value* given, napi_value* result)
{
    BEGIN();
    NEED(constructor);
    NEED(!count || given);
    NEED(result);
    CHECK(valueOf(constructor).isCallable(), napi_function_expected);
    MarkedArgumentBuffer arguments;
    for (size_t i = 0; i < count; i++)
        arguments.append(valueOf(given[i]));
    JSObject* object = construct(global, valueOf(constructor), arguments, "not a constructor"_s);
    CAUGHT();
    *result = env->give(object);
    DONE();
}
napi_status napi_instanceof(napi_env env, napi_value object, napi_value constructor, bool* result)
{
    BEGIN();
    NEED(object);
    NEED(result);
    *result = false;
    NEED(constructor);
    if (!valueOf(constructor).isCallable()) {
        napi_throw_type_error(env, "ERR_NAPI_CONS_FUNCTION", "Constructor must be a function");
        return env->set(napi_function_expected);
    }
    *result = asObject(valueOf(constructor))->hasInstance(global, valueOf(object));
    CAUGHT();
    DONE();
}

napi_status napi_get_cb_info(napi_env env, napi_callback_info info, size_t* count, napi_value* values, napi_value* self, void** data)
{
    CHECK_ENV();
    NEED(info);
    if (values) {
        NEED(count);
        for (size_t i = 0; i < *count; i++)
            values[i] = reinterpret_cast<napi_value>(JSValue::encode(info->frame->argument(i))); // they live as long as the call
    }
    if (count)
        *count = info->frame->argumentCount();
    if (self)
        *self = env->give(info->self);
    if (data)
        *data = info->data;
    DONE();
}
napi_status napi_get_new_target(napi_env env, napi_callback_info info, napi_value* result)
{
    CHECK_ENV();
    NEED(info);
    NEED(result);
    *result = info->newTarget ? env->give(info->newTarget) : nullptr;
    DONE();
}

// ---- C data on objects

napi_status napi_wrap(napi_env env, napi_value object, void* data, node_api_basic_finalize run, void* hint, napi_ref* result)
{
    BEGIN();
    NEED(object);
    CHECK(valueOf(object).isObject(), napi_object_expected);
    JSObject* on = asObject(valueOf(object));
    NEED(!bao::carried(vm, on, bao::wrapName(vm)));
    auto* reference = new napi_ref__(env, on, 0, !!result, run, data, hint);
    on->putDirect(vm, bao::wrapName(vm), Carrier::create(env, reference), static_cast<unsigned>(PropertyAttribute::DontEnum));
    if (result)
        *result = reference;
    DONE();
}
static napi_status unwrap(napi_env env, napi_value object, void** result, bool remove)
{
    BEGIN();
    NEED(object);
    CHECK(valueOf(object).isObject(), napi_object_expected);
    JSObject* on = asObject(valueOf(object));
    auto* carrier = bao::carried(vm, on, bao::wrapName(vm));
    NEED(carrier);
    auto* reference = static_cast<napi_ref>(carrier->data);
    if (result)
        *result = reference->data;
    if (remove) {
        JSCell::deleteProperty(on, global, bao::wrapName(vm));
        CAUGHT();
        if (reference->addons)
            reference->run = nullptr;
        else
            delete reference;
    }
    DONE();
}
napi_status napi_unwrap(napi_env env, napi_value object, void** result)
{
    CHECK_ENV();
    NEED(result);
    return unwrap(env, object, result, false);
}
napi_status napi_remove_wrap(napi_env env, napi_value object, void** result) { return unwrap(env, object, result, true); }

napi_status napi_type_tag_object(napi_env env, napi_value object, const napi_type_tag* tag)
{
    BEGIN();
    OBJECT();
    NEED(tag);
    NEED(!bao::carried(vm, on, bao::tagName(vm)));
    on->putDirect(vm, bao::tagName(vm), Carrier::create(env, nullptr, *tag), static_cast<unsigned>(PropertyAttribute::DontEnum));
    DONE();
}
napi_status napi_check_object_type_tag(napi_env env, napi_value object, const napi_type_tag* tag, bool* result)
{
    BEGIN();
    OBJECT();
    NEED(tag);
    NEED(result);
    auto* carrier = bao::carried(vm, on, bao::tagName(vm));
    *result = carrier && carrier->tag.lower == tag->lower && carrier->tag.upper == tag->upper;
    DONE();
}

napi_status napi_add_finalizer(napi_env env, napi_value object, void* data, node_api_basic_finalize run, void* hint, napi_ref* result)
{
    CHECK_ENV();
    NEED(object);
    NEED(run);
    CHECK(valueOf(object).isObject(), napi_invalid_arg);
    auto* reference = new napi_ref__(env, valueOf(object), 0, !!result, run, data, hint);
    if (result)
        *result = reference;
    DONE();
}
napi_status node_api_post_finalizer(node_api_basic_env env, napi_finalize run, void* data, void* hint)
{
    CHECK_ENV();
    NEED(run);
    bao::callLater(env, { run, data, hint });
    DONE();
}

napi_status napi_create_external(napi_env env, void* data, node_api_basic_finalize run, void* hint, napi_value* result)
{
    BEGIN();
    NEED(result);
    auto* external = Carrier::create(env, data);
    *result = env->give(external);
    if (run)
        new napi_ref__(env, external, 0, false, run, data, hint);
    DONE();
}
napi_status napi_get_value_external(napi_env env, napi_value value, void** result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    void** data = bao::externalData(valueOf(value));
    NEED(data);
    *result = *data;
    DONE();
}

napi_status napi_create_reference(napi_env env, napi_value value, uint32_t count, napi_ref* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    if (env->version < 10) {
        JSValue v = valueOf(value);
        CHECK(v.isObject() || v.isSymbol(), napi_invalid_arg);
    }
    *result = new napi_ref__(env, valueOf(value), count, true, nullptr, nullptr, nullptr);
    DONE();
}
napi_status napi_delete_reference(node_api_basic_env env, napi_ref reference)
{
    CHECK_ENV();
    NEED(reference);
    delete reference;
    DONE();
}
napi_status napi_reference_ref(napi_env env, napi_ref reference, uint32_t* result)
{
    CHECK_ENV();
    NEED(reference);
    if (reference->value()) {
        reference->count++;
        reference->hold();
    }
    if (result)
        *result = reference->count;
    DONE();
}
napi_status napi_reference_unref(napi_env env, napi_ref reference, uint32_t* result)
{
    CHECK_ENV();
    NEED(reference);
    CHECK(reference->count, napi_generic_failure);
    reference->count--;
    reference->hold();
    if (result)
        *result = reference->count;
    DONE();
}
napi_status napi_get_reference_value(napi_env env, napi_ref reference, napi_value* result)
{
    CHECK_ENV();
    NEED(reference);
    NEED(result);
    JSValue value = reference->value();
    *result = value ? env->give(value) : nullptr;
    DONE();
}

// ---- Scopes. One is the number of values that there were before it, and 1, as it must not be 0.

napi_status napi_open_handle_scope(napi_env env, napi_handle_scope* result)
{
    CHECK_ENV();
    NEED(result);
    env->scopes++;
    *result = reinterpret_cast<napi_handle_scope>(env->handles.size() + 1);
    DONE();
}
napi_status napi_close_handle_scope(napi_env env, napi_handle_scope scope)
{
    CHECK_ENV();
    NEED(scope);
    if (!env->scopes)
        return napi_handle_scope_mismatch;
    env->scopes--;
    env->handles.resize(std::min(env->handles.size(), reinterpret_cast<size_t>(scope) - 1));
    DONE();
}
// The value before the first one of these is the one that leaves it.
napi_status napi_open_escapable_handle_scope(napi_env env, napi_escapable_handle_scope* result)
{
    CHECK_ENV();
    NEED(result);
    env->scopes++;
    env->handles.push_back(0);
    *result = reinterpret_cast<napi_escapable_handle_scope>(env->handles.size() + 1);
    DONE();
}
napi_status napi_close_escapable_handle_scope(napi_env env, napi_escapable_handle_scope scope)
{
    return napi_close_handle_scope(env, reinterpret_cast<napi_handle_scope>(scope));
}
napi_status napi_escape_handle(napi_env env, napi_escapable_handle_scope scope, napi_value value, napi_value* result)
{
    CHECK_ENV();
    NEED(scope);
    NEED(value);
    NEED(result);
    size_t place = reinterpret_cast<size_t>(scope) - 2;
    NEED(place < env->handles.size());
    CHECK(!env->handles[place], napi_escape_called_twice);
    env->handles[place] = reinterpret_cast<EncodedJSValue>(value);
    *result = value;
    DONE();
}

// ---- Memory

static napi_status giveBuffer(napi_env env, JSC::TopExceptionScope& scope, RefPtr<ArrayBuffer>&& buffer, void** data, napi_value* result)
{
    if (!buffer) {
        env->thrown = createOutOfMemoryError(env->global);
        return env->set(napi_pending_exception);
    }
    if (data)
        *data = buffer->data();
    auto* object = JSArrayBuffer::create(env->vm, env->global->arrayBufferStructure(buffer->sharingMode()), WTF::move(buffer));
    CAUGHT();
    *result = env->give(object);
    DONE();
}
// The bytes of an addon, which it frees when the engine has no use for them any more.
static Ref<ArrayBuffer> adopt(napi_env env, void* data, size_t length, node_api_basic_finalize run, void* hint)
{
    env->users++;
    return ArrayBuffer::createFromBytes(std::span { static_cast<const uint8_t*>(data), length }, createSharedTask<void(void*)>([env, data, run, hint](void*) {
        bao::callLater(env, { run, data, hint });
        bao::release(env);
    }));
}
static JSArrayBuffer* arrayBuffer(napi_value value) { return dynamicDowncast<JSArrayBuffer>(valueOf(value)); }

napi_status napi_is_arraybuffer(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = arrayBuffer(value) && !arrayBuffer(value)->isShared();
    DONE();
}
napi_status napi_create_arraybuffer(napi_env env, size_t length, void** data, napi_value* result)
{
    BEGIN();
    NEED(result);
    return giveBuffer(env, scope, ArrayBuffer::tryCreate(length, 1), data, result);
}
napi_status napi_create_external_arraybuffer(napi_env env, void* bytes, size_t length, node_api_basic_finalize run, void* hint, napi_value* result)
{
    BEGIN();
    NEED(result);
    return giveBuffer(env, scope, adopt(env, bytes, length, run, hint), nullptr, result);
}
napi_status napi_get_arraybuffer_info(napi_env env, napi_value value, void** data, size_t* length)
{
    CHECK_ENV();
    NEED(value);
    auto* buffer = arrayBuffer(value);
    NEED(buffer);
    if (data)
        *data = buffer->impl()->data();
    if (length)
        *length = buffer->impl()->byteLength();
    DONE();
}
napi_status node_api_is_sharedarraybuffer(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = arrayBuffer(value) && arrayBuffer(value)->isShared();
    DONE();
}
napi_status node_api_create_sharedarraybuffer(napi_env env, size_t length, void** data, napi_value* result)
{
    BEGIN();
    NEED(result);
    auto buffer = ArrayBuffer::tryCreate(length, 1);
    if (buffer)
        buffer->makeShared();
    return giveBuffer(env, scope, WTF::move(buffer), data, result);
}
napi_status node_api_create_external_sharedarraybuffer(napi_env env, void* bytes, size_t length, node_api_noenv_finalize run, void* hint, napi_value* result)
{
    BEGIN();
    NEED(result);
    auto buffer = ArrayBuffer::createFromBytes(std::span { static_cast<const uint8_t*>(bytes), length }, createSharedTask<void(void*)>([bytes, run, hint](void*) {
        if (run)
            run(bytes, hint);
    }));
    buffer->makeShared();
    return giveBuffer(env, scope, WTF::move(buffer), nullptr, result);
}
napi_status napi_detach_arraybuffer(napi_env env, napi_value value)
{
    CHECK_ENV();
    NEED(value);
    CHECK(valueOf(value).isObject(), napi_object_expected);
    auto* buffer = arrayBuffer(value);
    CHECK(buffer && !buffer->isShared(), napi_arraybuffer_expected);
    CHECK(buffer->impl()->isDetachable(), napi_detachable_arraybuffer_expected);
    buffer->impl()->detach(env->vm);
    DONE();
}
napi_status napi_is_detached_arraybuffer(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = arrayBuffer(value) && arrayBuffer(value)->impl()->isDetached();
    DONE();
}

// As the program sees them in `napi_typedarray_type`, whose numbers are the places here.
static constexpr struct {
    TypedArrayType type;
    size_t size;
    const char* name;
} kArrays[] = { { TypeInt8, 1, "Int8Array" }, { TypeUint8, 1, "Uint8Array" }, { TypeUint8Clamped, 1, "Uint8ClampedArray" }, { TypeInt16, 2, "Int16Array" },
    { TypeUint16, 2, "Uint16Array" }, { TypeInt32, 4, "Int32Array" }, { TypeUint32, 4, "Uint32Array" }, { TypeFloat32, 4, "Float32Array" },
    { TypeFloat64, 8, "Float64Array" }, { TypeBigInt64, 8, "BigInt64Array" }, { TypeBigUint64, 8, "BigUint64Array" }, { TypeFloat16, 2, "Float16Array" } };

napi_status napi_is_typedarray(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).isCell() && isTypedArrayType(valueOf(value).asCell()->type());
    DONE();
}
napi_status napi_create_typedarray(napi_env env, napi_typedarray_type type, size_t length, napi_value from, size_t offset, napi_value* result)
{
    BEGIN();
    NEED(from);
    NEED(result);
    auto* buffer = arrayBuffer(from);
    NEED(buffer);
    NEED(static_cast<size_t>(type) < std::size(kArrays));
    auto& kind = kArrays[type];
    if (offset % kind.size) {
        auto text = makeString("start offset of "_s, String::fromUTF8(kind.name), " should be a multiple of "_s, kind.size).utf8();
        napi_throw_range_error(env, "ERR_NAPI_INVALID_TYPEDARRAY_ALIGNMENT", text.data());
        return env->set(napi_invalid_arg);
    }
    if (offset > buffer->impl()->byteLength() || length > (buffer->impl()->byteLength() - offset) / kind.size) {
        napi_throw_range_error(env, "ERR_NAPI_INVALID_TYPEDARRAY_LENGTH", "Invalid typed array length");
        return env->set(napi_invalid_arg);
    }
    RefPtr<ArrayBuffer> bytes = buffer->impl();
    auto* structure = global->typedArrayStructure(kind.type, bytes->isResizableOrGrowableShared());
    JSObject* view = nullptr;
    switch (kind.type) {
#define CREATE(name) \
    case Type##name: \
        view = JS##name##Array::create(global, structure, WTF::move(bytes), offset, length); \
        break;
        CREATE(Int8)
        CREATE(Uint8)
        CREATE(Uint8Clamped)
        CREATE(Int16)
        CREATE(Uint16)
        CREATE(Int32)
        CREATE(Uint32)
        CREATE(Float16)
        CREATE(Float32)
        CREATE(Float64)
        CREATE(BigInt64)
        CREATE(BigUint64)
#undef CREATE
    default: break;
    }
    CAUGHT();
    *result = env->give(view);
    DONE();
}

// The view's buffer. The bytes of a small array that JavaScript made move once it has one, so it gets that before C has
// seen where they are.
static JSValue bufferOf(napi_env env, JSArrayBufferView* view)
{
    auto* buffer = view->possiblySharedBuffer();
    return buffer ? JSValue(env->vm.m_typedArrayController->toJS(env->global, env->global, *buffer)) : JSValue();
}
static napi_status describe(napi_env env, JSArrayBufferView* view, void** data, napi_value* buffer, size_t* offset)
{
    JSValue from = bufferOf(env, view);
    if (data)
        *data = view->vector();
    if (buffer)
        *buffer = from ? env->give(from) : nullptr;
    if (offset)
        *offset = view->byteOffset();
    DONE();
}

napi_status napi_get_typedarray_info(napi_env env, napi_value value, napi_typedarray_type* type, size_t* length, void** data, napi_value* buffer, size_t* offset)
{
    CHECK_ENV();
    NEED(value);
    NEED(valueOf(value).isCell() && isTypedArrayType(valueOf(value).asCell()->type()));
    auto* view = uncheckedDowncast<JSArrayBufferView>(valueOf(value).asCell());
    if (type)
        for (size_t i = 0; i < std::size(kArrays); i++)
            if (typedArrayType(view->type()) == kArrays[i].type)
                *type = static_cast<napi_typedarray_type>(i);
    if (length)
        *length = view->length();
    return describe(env, view, data, buffer, offset);
}

napi_status napi_is_dataview(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).inherits<JSDataView>();
    DONE();
}
napi_status napi_create_dataview(napi_env env, size_t length, napi_value from, size_t offset, napi_value* result)
{
    BEGIN();
    NEED(from);
    NEED(result);
    auto* buffer = arrayBuffer(from);
    NEED(buffer);
    if (offset > buffer->impl()->byteLength() || length > buffer->impl()->byteLength() - offset) {
        napi_throw_range_error(env, "ERR_NAPI_INVALID_DATAVIEW_ARGS", "byte_offset + byte_length should be less than or equal to the size in bytes of the array passed in");
        return env->set(napi_pending_exception);
    }
    RefPtr<ArrayBuffer> bytes = buffer->impl();
    auto* structure = global->typedArrayStructure(TypeDataView, bytes->isResizableOrGrowableShared());
    auto* view = JSDataView::create(global, structure, WTF::move(bytes), offset, length);
    CAUGHT();
    *result = env->give(view);
    DONE();
}
napi_status napi_get_dataview_info(napi_env env, napi_value value, size_t* length, void** data, napi_value* buffer, size_t* offset)
{
    CHECK_ENV();
    NEED(value);
    auto* view = dynamicDowncast<JSDataView>(valueOf(value));
    NEED(view);
    if (length)
        *length = view->byteLength();
    return describe(env, view, data, buffer, offset);
}

static napi_status giveBytes(napi_env env, TopExceptionScope& scope, RefPtr<ArrayBuffer>&& bytes, size_t offset, size_t length, void** data, napi_value* result)
{
    if (!bytes) {
        env->thrown = createOutOfMemoryError(env->global);
        return env->set(napi_pending_exception);
    }
    if (data)
        *data = bytes->data();
    auto* view = JSUint8Array::create(env->global, bao::state().buffers.get(), WTF::move(bytes), offset, length);
    CAUGHT();
    *result = env->give(view);
    DONE();
}
napi_status napi_create_buffer(napi_env env, size_t length, void** data, napi_value* result)
{
    BEGIN();
    NEED(result);
    return giveBytes(env, scope, ArrayBuffer::tryCreate(length, 1), 0, length, data, result);
}
napi_status napi_create_buffer_copy(napi_env env, size_t length, const void* from, void** data, napi_value* result)
{
    BEGIN();
    NEED(result);
    return giveBytes(env, scope, ArrayBuffer::tryCreate(std::span { static_cast<const uint8_t*>(from), length }), 0, length, data, result);
}
napi_status napi_create_external_buffer(napi_env env, size_t length, void* bytes, node_api_basic_finalize run, void* hint, napi_value* result)
{
    BEGIN();
    NEED(result);
    return giveBytes(env, scope, adopt(env, bytes, length, run, hint), 0, length, nullptr, result);
}
napi_status node_api_create_buffer_from_arraybuffer(napi_env env, napi_value from, size_t offset, size_t length, napi_value* result)
{
    BEGIN();
    NEED(from);
    NEED(result);
    auto* buffer = arrayBuffer(from);
    CHECK(buffer, napi_arraybuffer_expected);
    if (offset > buffer->impl()->byteLength() || length > buffer->impl()->byteLength() - offset)
        return napi_throw_range_error(env, "ERR_OUT_OF_RANGE", "The byte offset + length is out of range");
    return giveBytes(env, scope, buffer->impl(), offset, length, nullptr, result);
}
napi_status napi_is_buffer(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).inherits<JSArrayBufferView>();
    DONE();
}
napi_status napi_get_buffer_info(napi_env env, napi_value value, void** data, size_t* length)
{
    CHECK_ENV();
    NEED(value);
    auto* view = dynamicDowncast<JSArrayBufferView>(valueOf(value));
    NEED(view);
    if (length)
        *length = view->byteLength();
    return describe(env, view, data, nullptr, nullptr);
}

napi_status napi_adjust_external_memory(node_api_basic_env env, int64_t change, int64_t* result)
{
    CHECK_ENV();
    NEED(result);
    if (change > 0)
        env->vm.heap.deprecatedReportExtraMemory(change);
    *result = env->outside += change;
    DONE();
}

// ---- Promises, scripts, dates and big integers

napi_status napi_create_promise(napi_env env, napi_deferred* deferred, napi_value* result)
{
    BEGIN();
    NEED(deferred);
    NEED(result);
    auto* promise = JSPromise::create(vm, global->promiseStructure());
    *deferred = reinterpret_cast<napi_deferred>(new Strong<JSPromise>(vm, promise));
    *result = env->give(promise);
    DONE();
}
static napi_status settle(napi_env env, napi_deferred deferred, napi_value value, bool ok)
{
    BEGIN();
    NEED(value);
    NEED(deferred);
    auto* held = reinterpret_cast<Strong<JSPromise>*>(deferred);
    JSPromise* promise = held->get();
    EnsureStillAliveScope alive(promise);
    delete held;
    if (ok)
        promise->resolve(global, vm, valueOf(value));
    else
        promise->reject(vm, valueOf(value));
    CAUGHT();
    DONE();
}
napi_status napi_resolve_deferred(napi_env env, napi_deferred deferred, napi_value value) { return settle(env, deferred, value, true); }
napi_status napi_reject_deferred(napi_env env, napi_deferred deferred, napi_value value) { return settle(env, deferred, value, false); }
napi_status napi_is_promise(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).inherits<JSPromise>();
    DONE();
}

napi_status napi_run_script(napi_env env, napi_value script, napi_value* result)
{
    BEGIN();
    NEED(script);
    NEED(result);
    CHECK(valueOf(script).isString(), napi_string_expected);
    NakedPtr<Exception> exception;
    JSValue value = evaluate(global, makeSource(asString(valueOf(script))->value(global), SourceOrigin(), SourceTaintedOrigin::Untainted), jsUndefined(), exception);
    CAUGHT();
    if (exception) {
        env->thrown = exception->value();
        return env->set(napi_pending_exception);
    }
    *result = env->give(value);
    DONE();
}

napi_status napi_create_date(napi_env env, double time, napi_value* result)
{
    BEGIN();
    NEED(result);
    *result = env->give(DateInstance::create(vm, global->dateStructure(), timeClip(time)));
    DONE();
}
napi_status napi_is_date(napi_env env, napi_value value, bool* result)
{
    CHECK_ENV();
    NEED(value);
    NEED(result);
    *result = valueOf(value).inherits<DateInstance>();
    DONE();
}
napi_status napi_get_date_value(napi_env env, napi_value value, double* result)
{
    BEGIN();
    NEED(value);
    NEED(result);
    auto* date = dynamicDowncast<DateInstance>(valueOf(value));
    CHECK(date, napi_date_expected);
    *result = date->internalNumber();
    DONE();
}

#define CREATE_BIGINT(name, type) \
    napi_status name(napi_env env, type value, napi_value* result) \
    { \
        BEGIN(); \
        NEED(result); \
        JSValue made = JSBigInt::createFrom(global, value); \
        CAUGHT(); \
        *result = env->give(made); \
        DONE(); \
    }
CREATE_BIGINT(napi_create_bigint_int64, int64_t)
CREATE_BIGINT(napi_create_bigint_uint64, uint64_t)
napi_status napi_create_bigint_words(napi_env env, int negative, size_t count, const uint64_t* words, napi_value* result)
{
    BEGIN();
    NEED(words);
    NEED(result);
    NEED(count <= INT_MAX);
    if (count > (1 << 24)) {
        env->thrown = createRangeError(global, "Maximum BigInt size exceeded"_s);
        return env->set(napi_pending_exception);
    }
    while (count && !words[count - 1])
        count--;
    auto* made = JSBigInt::createWithLength(global, count);
    CAUGHT();
    for (size_t i = 0; i < count; i++)
        made->setDigit(i, words[i]);
    made->setSign(negative && count);
    *result = env->give(made);
    DONE();
}
#define BIGINT() \
    CHECK_ENV(); \
    NEED(value); \
    CHECK(valueOf(value).isBigInt(), napi_bigint_expected); \
    auto* number = valueOf(value).asHeapBigInt()
napi_status napi_get_value_bigint_int64(napi_env env, napi_value value, int64_t* result, bool* lossless)
{
    BIGINT();
    NEED(result);
    NEED(lossless);
    *result = JSBigInt::toBigInt64(number);
    uint64_t size = number->length() ? number->digit(0) : 0;
    *lossless = number->length() <= 1 && (number->sign() ? size <= 1ull << 63 : size < 1ull << 63);
    DONE();
}
napi_status napi_get_value_bigint_uint64(napi_env env, napi_value value, uint64_t* result, bool* lossless)
{
    BIGINT();
    NEED(result);
    NEED(lossless);
    *result = JSBigInt::toBigUInt64(number);
    *lossless = number->length() <= 1 && !number->sign();
    DONE();
}
napi_status napi_get_value_bigint_words(napi_env env, napi_value value, int* negative, size_t* count, uint64_t* words)
{
    BIGINT();
    NEED(count);
    if (negative || words) {
        NEED(negative);
        NEED(words);
        *negative = number->sign();
        for (size_t i = 0; i < std::min<size_t>(*count, number->length()); i++)
            words[i] = number->digit(i);
    }
    *count = number->length();
    DONE();
}

// ---- The addon's own

napi_status napi_get_version(node_api_basic_env env, uint32_t* result)
{
    CHECK_ENV();
    NEED(result);
    *result = bao::kNodeAPI;
    DONE();
}
napi_status napi_set_instance_data(node_api_basic_env env, void* data, napi_finalize run, void* hint)
{
    CHECK_ENV();
    env->instance = { run, data, hint };
    DONE();
}
napi_status napi_get_instance_data(node_api_basic_env env, void** data)
{
    CHECK_ENV();
    NEED(data);
    *data = env->instance.data;
    DONE();
}

} // extern "C"
