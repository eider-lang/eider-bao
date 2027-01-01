// What host/napi.cpp (the functions of Node-API on values) and host/addons.cpp (loading, threads and the end) share.
#pragma once
#include "host.h"

#define NAPI_EXPERIMENTAL
#define NODE_API_EXPERIMENTAL_NO_WARNING
#define NODE_API_EXPERIMENTAL_NOGC_ENV_OPT_OUT // all functions take the same kind of napi_env here
#ifdef _WIN32
#define NAPI_EXTERN __declspec(dllexport)
#else
#define NAPI_EXTERN __attribute__((visibility("default")))
#endif
#include "node-api/node_api.h"

#include <JavaScriptCore/CallFrame.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/StrongInlines.h>
#include <JavaScriptCore/TopExceptionScope.h>
#include <JavaScriptCore/Weak.h>
#include <functional>
#include <list>
#include <memory>

struct napi_ref__;
namespace bao {
struct Mail; // host/addons.cpp
}

// One addon in one thread. All of it is used by that thread alone.
struct napi_env__ {
    JSC::VM& vm;
    JSC::JSGlobalObject* global;
    std::string url; // of the addon's file
    int32_t version = 8; // of Node-API that the addon asks for
    bool closing = false; // no JavaScript runs any more
    std::atomic<unsigned> users { 1 }; // what may still call one of its finalizers

    // The values that C code holds: a napi_value is the value itself, and is here for the collector to see.
    std::vector<JSC::EncodedJSValue> handles;
    int scopes = 0, callbackScopes = 0;

    JSC::JSValue thrown; // and not caught yet; empty for none
    napi_extended_error_info last { };

    std::list<napi_ref__*> references; // the newest first
    std::deque<napi_ref__*> dead; // their finalizers are to be called
    struct Later {
        napi_finalize run;
        void *data, *hint;
    };
    Later instance { };
    JSC::Strong<JSC::Structure> carriers, functions; // of the objects in host/napi.cpp
    int64_t outside = 0; // bytes, as the addon says
    std::shared_ptr<bao::Mail> mail;
    std::list<napi_ref__*> ended; // those of `references` that the addon has not deleted at its end

    ~napi_env__();

    napi_status set(napi_status status)
    {
        last = { nullptr, nullptr, 0, status };
        return status;
    }
    napi_value give(JSC::JSValue value)
    {
        auto encoded = JSC::JSValue::encode(value);
        if (value.isCell())
            handles.push_back(encoded);
        return reinterpret_cast<napi_value>(encoded);
    }
    bool mayRun() const { return !closing && !vm.hasPendingTerminationException(); }
    // Whether the last call of the engine threw; what it threw waits in `thrown` then.
    bool caught(JSC::TopExceptionScope&);
};

inline JSC::JSValue valueOf(napi_value value) { return JSC::JSValue::decode(reinterpret_cast<JSC::EncodedJSValue>(value)); }

// A reference, and what else is called when a value is gone: wraps, finalizers, externals.
struct napi_ref__ final : JSC::WeakHandleOwner {
    WTF_DEPRECATED_MAKE_FAST_ALLOCATED(napi_ref__);

public:
    napi_ref__(napi_env, JSC::JSValue, uint32_t count, bool addons, napi_finalize, void* data, void* hint);
    ~napi_ref__();
    void finalize(JSC::Handle<JSC::Unknown>, void*) final; // of the WeakHandleOwner: during a collection
    void hold(); // `count` has changed
    JSC::JSValue value() const;
    void end(); // within `enter`: calls the finalizer, and is no more unless it is the addon's
    void close(); // the same when no JavaScript runs any more

    napi_env env;
    uint32_t count;
    bool addons; // the addon deletes it
    napi_finalize run;
    void *data, *hint;
    bool waits = false; // in `dead`
    bool closed = false; // in `ended`
    JSC::Strong<JSC::Unknown> strong;
    JSC::Weak<JSC::JSCell> weak;
    std::list<napi_ref__*>::iterator place;
};

namespace bao {

// Calls what an addon gave, outside of all JavaScript or within a function of it; what it throws is thrown in the engine.
void enter(napi_env, const std::function<void()>&);
void wakeAddons(); // some of them has something in `dead`
// Has the finalizer called in a turn of its own, or now if the addon's thread has ended. For any thread.
void callLater(napi_env, napi_env__::Later);
void release(napi_env);

void** externalData(JSC::JSValue); // nullptr if it is no external value

constexpr uint32_t kNodeAPI = 10; // the version that Node 24 has

} // namespace bao
