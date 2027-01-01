// node:ffi: calls C functions of shared libraries, and has C call functions of JavaScript. js/node/ffi.js has the module.
//
// No library is needed to call any C function, as the conventions put what is passed in one place by its kind: a function
// that takes all the registers there are, and then words on the stack, can stand for each of them.
#include "host.h"
#include "system.h"

#include <JavaScriptCore/CallFrame.h>
#include <JavaScriptCore/Error.h>
#include <JavaScriptCore/JSArrayBuffer.h>
#include <JavaScriptCore/JSArrayBufferView.h>
#include <JavaScriptCore/JSBigInt.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/JSNativeStdFunction.h>
#include <JavaScriptCore/JSPromise.h>
#include <JavaScriptCore/JSTypedArrays.h>
#include <JavaScriptCore/StrongInlines.h>
#include <JavaScriptCore/TopExceptionScope.h>
#include <array>
#include <cstdarg>
#include <map>
#include <memory>
#include <mutex>
#include <wtf/Scope.h>

using namespace JSC;

namespace bao {

// ---- Values. A type is a letter: v void, c int8, C uint8, k char, s int16, S uint16, i int32, I uint32, l int64, L uint64,
// f float, d double, p what is passed as an address. For functions of Eider only: b bool, and T text and B bytes, which go in
// as an address and a length and come back as a record of both, which is the caller's.

static bool isFloat(char type) { return type == 'f' || type == 'd'; }
static char plain(char type) { return type != 'k' ? type : static_cast<char>(-1) < 0 ? 'c' : 'C'; }
static size_t sizeOf(char type)
{
    switch (type) {
    case 'c': case 'C': case 'b':
        return 1;
    case 's': case 'S':
        return 2;
    case 'i': case 'I': case 'f':
        return 4;
    default:
        return 8;
    }
}
static ASCIILiteral nameOf(char type)
{
    switch (type) {
    case 'c': return "an int8"_s;
    case 'C': return "a uint8"_s;
    case 's': return "an int16"_s;
    case 'S': return "a uint16"_s;
    case 'i': return "an int32"_s;
    case 'I': return "a uint32"_s;
    case 'l': return "an int64"_s;
    case 'L': return "a uint64"_s;
    case 'f': return "a float"_s;
    default: return "a double"_s;
    }
}

// A number as the 64 bits that stand for it in a register or a variable.
static bool numberBits(char type, JSValue value, uint64_t& out)
{
    if (isFloat(type)) {
        if (!value.isNumber())
            return false;
        out = type == 'd' ? std::bit_cast<uint64_t>(value.asNumber()) : std::bit_cast<uint32_t>(static_cast<float>(value.asNumber()));
        return true;
    }
    if (type == 'l' || type == 'L') {
        if (value.isBigInt()) {
            auto* number = value.asHeapBigInt();
            uint64_t size = number->length() ? number->digit(0) : 0;
            if (number->length() > 1 || (type == 'L' ? number->sign() && size : size > (1ull << 63) - !number->sign()))
                return false;
            out = number->sign() ? -size : size;
            return true;
        }
        if (!value.isNumber())
            return false;
        double number = value.asNumber();
        if (number != std::trunc(number) || std::abs(number) > 9007199254740991.0 || (type == 'L' && number < 0))
            return false;
        out = static_cast<uint64_t>(static_cast<int64_t>(number));
        return true;
    }
    if (!value.isNumber())
        return false;
    double number = value.asNumber();
    bool isSigned = type == 'c' || type == 's' || type == 'i';
    double most = std::ldexp(1, static_cast<int>(8 * sizeOf(type)) - isSigned);
    if (!(number >= (isSigned ? -most : 0) && number < most) || number != std::trunc(number))
        return false;
    out = static_cast<uint64_t>(static_cast<int64_t>(number));
    return true;
}

static JSValue valueOfBits(JSGlobalObject* globalObject, char type, uint64_t bits)
{
    switch (type) {
    case 'b': return jsBoolean(bits & 1);
    case 'v': return jsUndefined();
    case 'c': return jsNumber(static_cast<int8_t>(bits));
    case 'C': return jsNumber(static_cast<uint8_t>(bits));
    case 's': return jsNumber(static_cast<int16_t>(bits));
    case 'S': return jsNumber(static_cast<uint16_t>(bits));
    case 'i': return jsNumber(static_cast<int32_t>(bits));
    case 'I': return jsNumber(static_cast<uint32_t>(bits));
    case 'f': return jsNumber(purifyNaN(std::bit_cast<float>(static_cast<uint32_t>(bits))));
    case 'd': return jsNumber(purifyNaN(std::bit_cast<double>(bits)));
    case 'l': return JSBigInt::createFrom(globalObject, static_cast<int64_t>(bits));
    default: return JSBigInt::createFrom(globalObject, bits);
    }
}

// Where the bytes of a buffer are, and stay: small ones are moved out of the engine's own memory first.
static bool bytesOf(JSValue value, std::span<uint8_t>& out)
{
    if (auto* view = dynamicDowncast<JSArrayBufferView>(value)) {
        view->possiblySharedBuffer();
        out = { static_cast<uint8_t*>(view->vector()), view->byteLength() };
        return true;
    }
    if (auto* buffer = dynamicDowncast<JSArrayBuffer>(value)) {
        out = { static_cast<uint8_t*>(buffer->impl()->data()), buffer->impl()->byteLength() };
        return true;
    }
    return false;
}

static EncodedJSValue fail(JSGlobalObject* globalObject, ThrowScope& scope, const String& text, ASCIILiteral code = "ERR_INVALID_ARG_VALUE"_s)
{
    VM& vm = globalObject->vm();
    JSObject* error = code == "ERR_INVALID_ARG_VALUE"_s || code == "ERR_INVALID_ARG_TYPE"_s ? createTypeError(globalObject, text) : createError(globalObject, text);
    error->putDirect(vm, Identifier::fromString(vm, "code"_s), jsString(vm, String(code)));
    throwException(globalObject, scope, error);
    return { };
}

// ---- Calls of C

#if CPU(X86_64) && !OS(WINDOWS)
constexpr size_t kInts = 6, kFloats = 8;
#elif CPU(ARM64)
constexpr size_t kInts = 8, kFloats = 8;
#else // Windows: four places, each for a number of either kind
constexpr size_t kInts = 4, kFloats = 0;
#endif
constexpr size_t kMostWords = 64; // on the stack

struct Registers {
    uint64_t ints[kInts] { };
    double floats[kFloats + 1] { };
    uint64_t stack[kMostWords] { };
};

// Says where each thing that is passed goes: a register, or a place on the stack.
struct Places {
    size_t ints = 0, floats = 0, bytes = 0;
    // -1 for the stack, where it is at `bytes` before the call
    int next(char type, size_t& at)
    {
#if OS(WINDOWS)
        if (ints < kInts)
            return static_cast<int>(ints++);
#else
        size_t& used = isFloat(type) ? floats : ints;
        if (used < (isFloat(type) ? kFloats : kInts))
            return static_cast<int>(used++);
#endif
#if OS(DARWIN) && CPU(ARM64)
        size_t size = sizeOf(type); // packed there
#else
        size_t size = 8;
#endif
        at = (bytes + size - 1) / size * size;
        bytes = at + size;
        return -1;
    }
};

template<typename R, size_t... I> static R invoke(void* function, const Registers& r, std::index_sequence<I...>)
{
#if OS(WINDOWS)
    // What is passed to `...` is in both kinds of registers.
    return reinterpret_cast<R (*)(...)>(function)(std::bit_cast<double>(r.ints[0]), std::bit_cast<double>(r.ints[1]), std::bit_cast<double>(r.ints[2]), std::bit_cast<double>(r.ints[3]), r.stack[I]...);
#elif CPU(ARM64)
    return reinterpret_cast<R (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, double, double, double, double, double, double, double, decltype(uint64_t(I))...)>(function)(
        r.ints[0], r.ints[1], r.ints[2], r.ints[3], r.ints[4], r.ints[5], r.ints[6], r.ints[7],
        r.floats[0], r.floats[1], r.floats[2], r.floats[3], r.floats[4], r.floats[5], r.floats[6], r.floats[7], r.stack[I]...);
#else
    return reinterpret_cast<R (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, double, double, double, double, double, double, double, decltype(uint64_t(I))...)>(function)(
        r.ints[0], r.ints[1], r.ints[2], r.ints[3], r.ints[4], r.ints[5],
        r.floats[0], r.floats[1], r.floats[2], r.floats[3], r.floats[4], r.floats[5], r.floats[6], r.floats[7], r.stack[I]...);
#endif
}
struct Piece { // as Eider's header has it: in two registers, but on Windows at an address that is passed first
    uint8_t* at;
    size_t size;
};

template<typename R> static R invoke(void* function, const Registers& r, size_t words)
{
    if (!words)
        return invoke<R>(function, r, std::make_index_sequence<0>());
    if (words <= 8)
        return invoke<R>(function, r, std::make_index_sequence<8>());
    return invoke<R>(function, r, std::make_index_sequence<kMostWords>());
}

struct Callback;
struct Library {
    std::string path;
    void* handle;
    bool open = true;
    std::vector<Callback*> callbacks;
};

// A call of C that runs in this thread: what a callback throws waits here until C is done.
struct Running {
    JSValue thrown;
    Running* outer;
};
static thread_local Running* running = nullptr;

static EncodedJSValue callC(JSGlobalObject* globalObject, CallFrame* callFrame, const Library& library, void* function, const std::string& types, char result, void (*release)(void*))
{
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    if (!library.open)
        return fail(globalObject, scope, "Library is closed"_s, "ERR_FFI_LIBRARY_CLOSED"_s);
    if (callFrame->argumentCount() != types.size())
        return fail(globalObject, scope, makeString("Invalid argument count: expected "_s, types.size(), ", got "_s, callFrame->argumentCount()));
    Registers registers;
    Places places;
    std::vector<CString> texts; // those that C sees
    auto put = [&](char type, uint64_t bits) {
        size_t at = 0;
        int place = places.next(type, at);
        if (place < 0)
            memcpy(reinterpret_cast<uint8_t*>(registers.stack) + at, &bits, std::min<size_t>(sizeOf(type), 8));
        else if (kFloats && isFloat(type))
            registers.floats[place] = std::bit_cast<double>(bits);
        else
            registers.ints[place] = bits;
    };
    Piece piece { };
    bool pieces = result == 'T' || result == 'B';
#if OS(WINDOWS)
    if (pieces)
        put('L', reinterpret_cast<uintptr_t>(&piece));
#endif
    for (size_t i = 0; i < types.size(); i++) {
        JSValue value = callFrame->uncheckedArgument(i);
        uint64_t bits = 0;
        char type = types[i];
        if (type == 'T') {
            if (!value.isString())
                return fail(globalObject, scope, makeString("Argument "_s, i, " must be a string"_s), "ERR_INVALID_ARG_TYPE"_s);
            String text = value.toWTFString(globalObject);
            RETURN_IF_EXCEPTION(scope, { });
            if (text.contains(char16_t(0))) // Eider would end the process
                return fail(globalObject, scope, makeString("Argument "_s, i, " must not contain null characters"_s));
            texts.push_back(text.utf8(ConversionMode::StrictConversionReplacingUnpairedSurrogatesWithFFFD));
            put('L', reinterpret_cast<uintptr_t>(texts.back().data()));
            bits = texts.back().length();
            type = 'L';
        } else if (type == 'B') {
            std::span<uint8_t> bytes;
            if (!bytesOf(value, bytes))
                return fail(globalObject, scope, makeString("Argument "_s, i, " must be a Uint8Array, a buffer or an ArrayBuffer"_s), "ERR_INVALID_ARG_TYPE"_s);
            put('L', reinterpret_cast<uintptr_t>(bytes.data()));
            bits = bytes.size();
            type = 'L';
        } else if (type == 'b') {
            if (!value.isBoolean())
                return fail(globalObject, scope, makeString("Argument "_s, i, " must be a boolean"_s), "ERR_INVALID_ARG_TYPE"_s);
            bits = value.asBoolean();
        } else if (type == 'p') {
            std::span<uint8_t> bytes;
            if (value.isString()) {
                String text = value.toWTFString(globalObject);
                RETURN_IF_EXCEPTION(scope, { });
                texts.push_back(text.utf8());
                bits = reinterpret_cast<uintptr_t>(texts.back().data());
            } else if (value.isBigInt()) {
                if (!numberBits('L', value, bits))
                    return fail(globalObject, scope, makeString("Argument "_s, i, " must be a non-negative pointer bigint"_s));
            } else if (bytesOf(value, bytes))
                bits = reinterpret_cast<uintptr_t>(bytes.data());
            else if (!value.isUndefinedOrNull())
                return fail(globalObject, scope, makeString("Argument "_s, i, " must be a buffer, an ArrayBuffer, a string, or a bigint"_s));
        } else if (!numberBits(type, value, bits))
            return fail(globalObject, scope, makeString("Argument "_s, i, " must be "_s, nameOf(type)));
        put(type, bits);
    }
    uint64_t bits = 0;
    Running call { { }, running };
    running = &call;
#if !OS(WINDOWS)
    if (pieces)
        piece = invoke<Piece>(function, registers, (places.bytes + 7) / 8);
    else
#else
    if (pieces)
        invoke<uint64_t>(function, registers, (places.bytes + 7) / 8);
    else
#endif
        bits = isFloat(result) ? std::bit_cast<uint64_t>(invoke<double>(function, registers, (places.bytes + 7) / 8)) : invoke<uint64_t>(function, registers, (places.bytes + 7) / 8);
    running = call.outer;
    auto released = makeScopeExit([&] { if (pieces) release(piece.at); });
    RETURN_IF_EXCEPTION(scope, { }); // the thread is to end
    if (call.thrown) {
        throwException(globalObject, scope, call.thrown);
        return { };
    }
    if (result == 'T')
        RELEASE_AND_RETURN(scope, JSValue::encode(jsString(vm, String::fromUTF8ReplacingInvalidSequences(std::span { reinterpret_cast<const char8_t*>(piece.at), piece.size }))));
    if (result == 'B') {
        auto* made = JSUint8Array::createUninitialized(globalObject, globalObject->typedArrayStructure(TypeUint8, false), piece.size);
        RETURN_IF_EXCEPTION(scope, { });
        if (piece.size)
            memcpy(made->typedVector(), piece.at, piece.size);
        return JSValue::encode(made);
    }
    RELEASE_AND_RETURN(scope, JSValue::encode(valueOfBits(globalObject, result, bits)));
}

// ---- Calls from C. Each callback has one of the functions below to itself, as a program may not write code while it runs
// on every system.

struct Callback {
    JSGlobalObject* globalObject;
    Strong<JSObject> function;
    std::string types;
    char result;
    pthread_t thread;
    int place; // in `slots`
};
#if OS(WINDOWS)
constexpr int kKinds = 32, kCallbacks = 32; // a kind for each way to put numbers in the four places, and for the result
#else
constexpr int kKinds = 2, kCallbacks = 256;
#endif
static std::mutex slotsLock;
static std::atomic<Callback*> slots[kKinds * kCallbacks];

static uint64_t answer(Callback& callback, const uint64_t* ints, const double* floats, uint8_t* stack)
{
    if (!pthread_equal(callback.thread, pthread_self())) {
        fputs("Callbacks can only be invoked on the system thread they were created on\n", stderr);
        abort();
    }
    auto* globalObject = callback.globalObject;
    VM& vm = globalObject->vm();
    if (vm.hasPendingTerminationException() || (running && running->thrown))
        return 0;
    auto scope = DECLARE_TOP_EXCEPTION_SCOPE(vm);
    MarkedArgumentBuffer arguments;
    Places places;
    for (char type : callback.types) {
        size_t at = 0;
        uint64_t bits = 0;
        int place = places.next(type, at);
        if (place < 0)
            memcpy(&bits, stack + at, sizeOf(type));
        else
            bits = kFloats && isFloat(type) ? std::bit_cast<uint64_t>(floats[place]) : ints[place];
        arguments.append(valueOfBits(globalObject, type, bits));
    }
    char result = callback.result; // it may be gone after the call
    JSObject* function = callback.function.get();
    JSValue value = call(globalObject, function, getCallData(function), jsUndefined(), arguments);
    uint64_t bits = 0;
    JSValue wrong;
    if (auto* exception = scope.exception()) {
        if (vm.isTerminationException(exception))
            return 0;
        wrong = exception->value();
    } else {
        std::span<uint8_t> bytes;
        bool fits = true;
        if (result == 'v')
            fits = !dynamicDowncast<JSPromise>(value);
        else if (result != 'p')
            fits = numberBits(result, value, bits);
        else if (bytesOf(value, bytes))
            bits = reinterpret_cast<uintptr_t>(bytes.data());
        else if (!value.isUndefinedOrNull())
            fits = value.isBigInt() && numberBits('L', value, bits);
        if (!fits) {
            JSObject* error = createTypeError(globalObject, dynamicDowncast<JSPromise>(value) ? "Callbacks cannot return promises"_s : "Callback returned invalid value for declared FFI type"_s);
            error->putDirect(vm, Identifier::fromString(vm, "code"_s), jsString(vm, String("ERR_INVALID_ARG_VALUE"_s)));
            wrong = error;
        }
    }
    if (!wrong)
        return bits;
    if (running) { // otherwise it is for who called C in another way
        scope.clearException();
        running->thrown = wrong;
    } else if (!scope.exception()) {
        auto outside = DECLARE_THROW_SCOPE(vm);
        throwException(globalObject, outside, wrong);
    }
    return 0;
}

static uint64_t answerAt(int place, const uint64_t* ints, const double* floats, va_list* more)
{
    Callback* callback = slots[place];
    if (!callback)
        return 0;
#if (OS(DARWIN) && CPU(ARM64)) || OS(WINDOWS)
    return answer(*callback, ints, floats, *reinterpret_cast<uint8_t**>(more)); // it is a pointer there
#else
    uint64_t stack[kMostWords];
    Places places;
    for (char type : callback->types) {
        size_t at = 0;
        if (places.next(type, at) < 0)
            stack[at / 8] = va_arg(*more, uint64_t);
    }
    return answer(*callback, ints, floats, reinterpret_cast<uint8_t*>(stack));
#endif
}

template<typename R> static R resultOf(uint64_t bits) { return std::bit_cast<R>(bits); }
#if OS(WINDOWS)
static uint64_t bitsOf(uint64_t value) { return value; }
static uint64_t bitsOf(double value) { return std::bit_cast<uint64_t>(value); }
template<int kind, int bit> using Passed = std::conditional_t<(kind >> bit) & 1, double, uint64_t>;
template<int kind, int number> static Passed<kind, 4> entry(Passed<kind, 0> a, Passed<kind, 1> b, Passed<kind, 2> c, Passed<kind, 3> d, ...)
{
    uint64_t ints[] { bitsOf(a), bitsOf(b), bitsOf(c), bitsOf(d) };
    va_list more;
    va_start(more, d);
    uint64_t bits = answerAt(kind * kCallbacks + number, ints, nullptr, &more);
    va_end(more);
    return resultOf<Passed<kind, 4>>(bits);
}
#else
template<int kind, int number> static std::conditional_t<kind, double, uint64_t> entry(
#if CPU(ARM64)
    uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h,
#else
    uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f,
#endif
    double q, double r, double s, double t, double u, double v, double w, double x, ...)
{
#if CPU(ARM64)
    uint64_t ints[] { a, b, c, d, e, f, g, h };
#else
    uint64_t ints[] { a, b, c, d, e, f };
#endif
    double floats[] { q, r, s, t, u, v, w, x };
    va_list more;
    va_start(more, x);
    uint64_t bits = answerAt(kind * kCallbacks + number, ints, floats, &more);
    va_end(more);
    return resultOf<std::conditional_t<kind, double, uint64_t>>(bits);
}
#endif
template<int... I> static constexpr std::array<void (*)(), sizeof...(I)> entriesOf(std::integer_sequence<int, I...>)
{
    return { reinterpret_cast<void (*)()>(entry<I / kCallbacks, I % kCallbacks>)... };
}
static const auto entries = entriesOf(std::make_integer_sequence<int, kKinds * kCallbacks>());

static int kindOf(const std::string& types, char result)
{
#if OS(WINDOWS)
    int kind = isFloat(result) << 4;
    for (size_t i = 0; i < std::min<size_t>(types.size(), 4); i++)
        kind |= isFloat(types[i]) << i;
    return kind;
#else
    return isFloat(result);
#endif
}
static void drop(Callback* callback)
{
    std::lock_guard hold(slotsLock);
    slots[callback->place] = nullptr;
    delete callback;
}

// ---- What JavaScript calls

struct Libraries {
    std::map<int, std::shared_ptr<Library>> all;
    int last = 0;
};
static thread_local Libraries* mine = nullptr;

// __bao_ffi(what, ...), with an error if the permissions do not allow it
enum What { Open, Symbol, Wrap, Close, Register, Unregister, Read, Write, Address, View, Text, Copy, May };
static JSC_DECLARE_HOST_FUNCTION(ffi);
JSC_DEFINE_HOST_FUNCTION(ffi, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    auto* error = refused(globalObject, FFI, "");
    RETURN_IF_EXCEPTION(scope, { });
    if (error) {
        throwException(globalObject, scope, error);
        return { };
    }
    int what = callFrame->argument(0).asInt32();
    JSValue first = callFrame->argument(1), second = callFrame->argument(2), third = callFrame->argument(3);
    auto text = [&](JSValue value) { return std::string(value.toWTFString(globalObject).utf8().data()); };
    auto address = [&](JSValue value) {
        uint64_t bits = 0;
        numberBits('L', value, bits);
        return bits;
    };
    auto typesOf = [&](JSValue value) {
        std::string types = text(value);
        for (char& type : types)
            type = plain(type);
        return types;
    };

    if (what == May)
        return JSValue::encode(jsUndefined());
    if (what == Open) {
        std::string path = first.isNull() ? "" : text(first), wrong;
        RETURN_IF_EXCEPTION(scope, { });
        void* handle = openLibrary(path, 0, wrong);
        if (!handle)
            return fail(globalObject, scope, makeString("dlopen failed: "_s, String::fromUTF8(wrong.c_str())), "ERR_FFI_CALL_FAILED"_s);
        if (!mine)
            mine = new Libraries;
        mine->all[++mine->last] = std::make_shared<Library>(Library { path, handle });
        return JSValue::encode(jsNumber(mine->last));
    }
    if (what <= Unregister) {
        auto library = mine->all[first.asInt32()];
        if (!library)
            return fail(globalObject, scope, "Library is closed"_s, "ERR_FFI_LIBRARY_CLOSED"_s);
        if (what == Symbol) {
            std::string name = text(second);
            RETURN_IF_EXCEPTION(scope, { });
            void* found = findSymbol(library->handle, name.c_str());
            if (!found)
                return fail(globalObject, scope, makeString("dlsym failed: "_s, String::fromUTF8(library->path.c_str()), library->path.empty() ? ""_s : ": "_s, "undefined symbol: "_s, String::fromUTF8(name.c_str())), "ERR_FFI_CALL_FAILED"_s);
            RELEASE_AND_RETURN(scope, JSValue::encode(JSBigInt::createFrom(globalObject, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(found)))));
        }
        if (what == Close) {
            library->open = false;
            for (auto* callback : library->callbacks)
                drop(callback);
            library->callbacks.clear();
            mine->all.erase(first.asInt32());
            closeLibrary(library->handle);
            return JSValue::encode(jsUndefined());
        }
        if (what == Unregister) {
            uint64_t at = address(second);
            auto found = std::ranges::find_if(library->callbacks, [&](auto* callback) { return reinterpret_cast<uintptr_t>(entries[callback->place]) == at; });
            bool known = found != library->callbacks.end();
            if (known && !third.toBoolean(globalObject)) { // otherwise it was only a question
                drop(*found);
                library->callbacks.erase(found);
            }
            return JSValue::encode(jsBoolean(known));
        }
        std::string types = typesOf(third); // with the result first
        RETURN_IF_EXCEPTION(scope, { });
        char result = types[0];
        types.erase(0, 1);
        Places places;
        size_t at;
        for (char type : types) {
            places.next(type, at);
            if (type == 'T' || type == 'B')
                places.next('L', at);
        }
        if (result == 'T' || result == 'B')
            places.next('L', at);
        if (places.bytes > kMostWords * 8)
            return fail(globalObject, scope, "Too many arguments"_s);
        if (what == Wrap) {
            String name = callFrame->argument(4).toWTFString(globalObject);
            RETURN_IF_EXCEPTION(scope, { });
            auto* function = reinterpret_cast<void*>(address(second));
            unsigned length = types.size();
            auto release = result == 'T' || result == 'B' ? reinterpret_cast<void (*)(void*)>(findSymbol(library->handle, "eider_free")) : nullptr;
            return JSValue::encode(JSNativeStdFunction::create(vm, globalObject, length, name, [library, function, types = WTF::move(types), result, release](JSGlobalObject* globalObject, CallFrame* callFrame) {
                return callC(globalObject, callFrame, *library, function, types, result, release);
            }));
        }
        int from = kindOf(types, result) * kCallbacks, place = from;
        std::lock_guard hold(slotsLock);
        while (place < from + kCallbacks && slots[place])
            place++;
        if (place == from + kCallbacks)
            return fail(globalObject, scope, makeString("There are "_s, kCallbacks, " callbacks like this one already, which is the most there can be at a time"_s), "ERR_FFI_CALL_FAILED"_s);
        auto* callback = new Callback { globalObject, { vm, asObject(second) }, WTF::move(types), result, pthread_self(), place };
        slots[place] = callback;
        library->callbacks.push_back(callback);
        RELEASE_AND_RETURN(scope, JSValue::encode(JSBigInt::createFrom(globalObject, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(entries[place])))));
    }

    if (what == Address || what == Copy) { // where a buffer is; or copies one to an address
        std::span<uint8_t> bytes;
        if (!bytesOf(first, bytes))
            return JSValue::encode(jsUndefined());
        if (what == Copy) {
            if (!bytes.empty())
                memmove(reinterpret_cast<void*>(address(second)), bytes.data(), bytes.size());
            return JSValue::encode(jsUndefined());
        }
        RELEASE_AND_RETURN(scope, JSValue::encode(JSBigInt::createFrom(globalObject, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(bytes.data())))));
    }
    auto* at = reinterpret_cast<uint8_t*>(address(first));
    if (what == Text)
        return JSValue::encode(jsString(vm, String::fromUTF8ReplacingInvalidSequences(std::span { at, strlen(reinterpret_cast<char*>(at)) })));
    if (what == View) { // (address, size, copy)
        std::span<const uint8_t> bytes { at, static_cast<size_t>(second.asNumber()) };
        RefPtr<ArrayBuffer> buffer = third.toBoolean(globalObject) ? ArrayBuffer::tryCreate(bytes) : RefPtr { ArrayBuffer::createFromBytes(bytes, createSharedTask<void(void*)>([](void*) { })) };
        if (!buffer) {
            throwOutOfMemoryError(globalObject, scope);
            return { };
        }
        return JSValue::encode(JSArrayBuffer::create(vm, globalObject->arrayBufferStructure(ArrayBufferSharingMode::Default), WTF::move(buffer)));
    }
    char type = typesOf(second)[0];
    at += static_cast<size_t>(third.asNumber());
    uint64_t bits = 0;
    if (what == Read) {
        memcpy(&bits, at, sizeOf(type));
        RELEASE_AND_RETURN(scope, JSValue::encode(valueOfBits(globalObject, type, bits)));
    }
    if (!numberBits(type, callFrame->argument(4), bits))
        return fail(globalObject, scope, makeString("Value must be "_s, nameOf(type)));
    memcpy(at, &bits, sizeOf(type));
    return JSValue::encode(jsUndefined());
}

void addForeignFunctions(VM& vm, JSGlobalObject* globalObject)
{
    globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, "__bao_ffi"_s), 5, ffi, ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
}

// When this thread ends: nothing may call its functions any more.
void closeLibraries()
{
    if (!mine)
        return;
    for (auto& [number, library] : mine->all) {
        for (auto* callback : library->callbacks)
            drop(callback);
        library->callbacks.clear();
    }
    delete std::exchange(mine, nullptr);
}

} // namespace bao
