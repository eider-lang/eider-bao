// Native addons: loads them, and has what their own threads do reach JavaScript. The functions that work on values are in
// host/napi.cpp.
#include "addons.h"
#include "system.h"

#include <JavaScriptCore/Error.h>
#include <JavaScriptCore/JSArrayBufferView.h>
#include <JavaScriptCore/MarkingConstraint.h>
#include <JavaScriptCore/ObjectConstructor.h>
#include <wtf/TZoneMallocInlines.h>
#include <wtf/URL.h>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>

using namespace JSC;

// ---- What a thread of ours has of its addons

namespace bao {

// What other threads leave for the one that the addon belongs to. They may outlive that.
struct Mail {
    std::mutex lock; // of all here
    State* state; // nullptr once it has ended
    std::deque<napi_async_work> done;
    std::deque<napi_threadsafe_function> called;
    std::deque<std::pair<napi_env, napi_env__::Later>> later;

    void wake() // with the lock held
    {
        if (state && !state->engineWoken.exchange(true) && !pthread_equal(state->thread, pthread_self()))
            bao::wake(state->engineFd);
    }
};

struct Hook {
    uint64_t id;
    napi_cleanup_hook run; // or else `slow`
    napi_async_cleanup_hook slow;
    void* data;
    napi_async_cleanup_hook_handle handle;
};

struct Addons {
    std::shared_ptr<Mail> mail = std::make_shared<Mail>();
    std::vector<napi_env> all;
    std::vector<Hook> hooks; // the newest last
    std::list<napi_threadsafe_function> functions;
    int working = 0; // pieces of work that are not done
    bool warned = false;
    int held = 0; // thread-safe functions that keep the program alive
};
static thread_local Addons* mine = nullptr;

static void enterInTurn(napi_env env, const std::function<void()>& run)
{
    inTurn([&](JSGlobalObject*) { enter(env, run); });
}
// The same for thread-safe functions. What those throw ends the program only from version 10 of Node-API on,
// or with an option; before it is a warning, as in Node.
static void leniently(napi_env env, const std::function<void()>& run)
{
    if (env->version >= 10 || std::ranges::contains(nodeOptions, "--force-node-api-uncaught-exceptions-policy"))
        return enterInTurn(env, run);
    enterInTurn(env, [&] {
        run();
        if (!std::exchange(env->thrown, JSValue()) || std::exchange(mine->warned, true))
            return;
        napi_value process, warn, arguments[3];
        napi_get_named_property(env, env->give(env->global->globalThis()), "process", &process);
        napi_get_named_property(env, process, "emitWarning", &warn);
        napi_create_string_utf8(env, "Uncaught N-API callback exception detected, please run node with option --force-node-api-uncaught-exceptions-policy=true to handle those exceptions properly.", NAPI_AUTO_LENGTH, &arguments[0]);
        napi_create_string_utf8(env, "DeprecationWarning", NAPI_AUTO_LENGTH, &arguments[1]);
        napi_create_string_utf8(env, "DEP0168", NAPI_AUTO_LENGTH, &arguments[2]);
        napi_call_function(env, process, warn, 3, arguments, nullptr);
    });
}

void wakeAddons()
{
    std::lock_guard hold(mine->mail->lock);
    mine->mail->wake();
}

void release(napi_env env)
{
    if (!--env->users)
        delete env;
}

// The values that C code holds. The world stands still while this runs.
class HeldValues final : public MarkingConstraint {
    WTF_MAKE_TZONE_ALLOCATED_INLINE(HeldValues);

public:
    explicit HeldValues(Addons& addons)
        : MarkingConstraint("Na", "Values of native addons", ConstraintVolatility::GreyedByExecution, ConstraintConcurrency::Sequential)
        , addons(addons)
    {
    }

private:
    template<typename Visitor> void visit(Visitor& visitor)
    {
        for (napi_env env : addons.all) {
            for (auto value : env->handles)
                if (value)
                    visitor.appendUnbarriered(JSValue::decode(value));
            if (env->thrown)
                visitor.appendUnbarriered(env->thrown);
        }
    }
    void executeImpl(AbstractSlotVisitor& visitor) final { visit(visitor); }
    void executeImpl(SlotVisitor& visitor) final { visit(visitor); }
    Addons& addons;
};

} // namespace bao

using bao::Mail;
using bao::mine;

#define CHECK_ENV() \
    if (!env) \
        return napi_invalid_arg
#define CHECK(condition, status) \
    if (!(condition)) \
        return env->set(status)
#define NEED(argument) CHECK(argument, napi_invalid_arg)
#define DONE() return env->set(napi_ok)

// ---- Work on other threads

struct napi_async_work__ {
    napi_env env;
    napi_async_execute_callback execute;
    napi_async_complete_callback complete;
    void* data;
    std::shared_ptr<Mail> mail;
    Strong<Unknown> stores; // what AsyncLocalStorage had
    napi_status status = napi_ok;
};

namespace bao {

// As many threads as Node has by default, and as it lets one say. They are made when there is work, and stay.
static struct {
    std::mutex lock;
    std::condition_variable some, ended;
    std::deque<napi_async_work> queue;
    std::vector<napi_async_work> running;
    unsigned threads = 0, idle = 0;
} pool;

static void* workForEver(void*)
{
    std::unique_lock hold(pool.lock);
    while (true) {
        pool.idle++;
        pool.some.wait(hold, [] { return !pool.queue.empty(); });
        pool.idle--;
        napi_async_work work = pool.queue.front();
        pool.queue.pop_front();
        pool.running.push_back(work);
        hold.unlock();
        work->execute(work->env, work->data);
        {
            std::lock_guard mailed(work->mail->lock);
            work->mail->done.push_back(work);
            work->mail->wake();
        }
        hold.lock();
        std::erase(pool.running, work);
        pool.ended.notify_all();
    }
}

static void queue(napi_async_work work)
{
    std::lock_guard hold(pool.lock);
    pool.queue.push_back(work);
    if (pool.queue.size() > pool.idle) {
        const char* wanted = getenv("UV_THREADPOOL_SIZE");
        unsigned most = wanted && atoi(wanted) > 0 ? std::min(atoi(wanted), 1024) : 4;
        pthread_attr_t attributes;
        pthread_attr_init(&attributes);
        pthread_attr_setstacksize(&attributes, 8 << 20);
        pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
        pthread_t thread;
        if (pool.threads < most && !pthread_create(&thread, &attributes, workForEver, nullptr))
            pool.threads++;
        pthread_attr_destroy(&attributes);
    }
    pool.some.notify_one();
}

static void complete(napi_async_work work)
{
    mine->working--;
    if (!work->complete)
        return;
    JSValue stores = work->stores.get();
    if (stores)
        work->env->vm.setAsyncContext(stores);
    work->complete(work->env, work->status, work->data); // which may delete it
}

} // namespace bao

extern "C" {

napi_status napi_create_async_work(napi_env env, napi_value, napi_value, napi_async_execute_callback execute, napi_async_complete_callback complete, void* data, napi_async_work* result)
{
    CHECK_ENV();
    NEED(execute);
    NEED(result);
    *result = new napi_async_work__ { env, execute, complete, data, mine->mail, { } };
    if (JSValue stores = env->vm.asyncContext())
        (*result)->stores.set(env->vm, stores);
    DONE();
}
napi_status napi_delete_async_work(napi_env env, napi_async_work work)
{
    CHECK_ENV();
    NEED(work);
    delete work;
    DONE();
}
napi_status napi_queue_async_work(node_api_basic_env env, napi_async_work work)
{
    CHECK_ENV();
    NEED(work);
    mine->working++;
    work->status = napi_ok;
    bao::queue(work);
    DONE();
}
napi_status napi_cancel_async_work(node_api_basic_env env, napi_async_work work)
{
    CHECK_ENV();
    NEED(work);
    {
        std::lock_guard hold(bao::pool.lock);
        CHECK(std::erase(bao::pool.queue, work), napi_generic_failure);
    }
    work->status = napi_cancelled;
    std::lock_guard hold(work->mail->lock);
    work->mail->done.push_back(work);
    work->mail->wake();
    DONE();
}

} // extern "C"

// ---- Functions that any thread may call

struct napi_threadsafe_function__ {
    // These never change.
    napi_env env;
    std::shared_ptr<Mail> mail;
    void* context;
    napi_threadsafe_function_call_js callJS;
    size_t most; // in the queue; 0 for no limit
    // And these are its own thread's.
    Strong<Unknown> function, stores;
    napi_finalize finalizer;
    void* finalizerData;
    bool held = true;
    std::list<napi_threadsafe_function>::iterator place;

    std::mutex lock; // of the rest
    std::condition_variable room;
    std::deque<void*> queue;
    size_t threads; // that use it
    bool closing = false, closed = false;
    bool mailed = false;

    void tell() // with the lock held
    {
        if (std::exchange(mailed, true))
            return;
        std::lock_guard hold(mail->lock);
        mail->called.push_back(this);
        mail->wake();
    }
    void call(napi_env env, void* data)
    {
        JSValue value = function.get();
        if (env && stores)
            env->vm.setAsyncContext(stores.get());
        if (callJS)
            callJS(env, env && value ? env->give(value) : nullptr, context, data);
        else if (env && value) {
            napi_status status = napi_call_function(env, nullptr, env->give(value), 0, nullptr, nullptr);
            if (status != napi_ok && status != napi_pending_exception)
                napi_throw_error(env, "ERR_NAPI_TSFN_CALL_JS", "Failed to call JS callback");
        }
    }
};

namespace bao {

// Nobody can call it any more. It is deleted when no thread uses it, and not before the end of this: the finalizer may wait
// for such a thread.
static void closeFunction(napi_threadsafe_function f, const std::function<void(const std::function<void()>&)>& within)
{
    std::deque<void*> left;
    {
        std::lock_guard hold(f->lock);
        f->closing = f->mailed = true;
        left = std::exchange(f->queue, { });
        f->room.notify_all();
        std::lock_guard mailed(f->mail->lock);
        std::erase(f->mail->called, f);
    }
    for (void* data : left)
        f->call(nullptr, data);
    if (f->finalizer)
        within([&] { f->finalizer(f->env, f->finalizerData, f->context); });
    if (f->held)
        mine->held--;
    mine->functions.erase(f->place);
    f->function.clear();
    f->stores.clear();
    f->lock.lock();
    f->closed = true;
    bool unused = !f->threads;
    f->lock.unlock();
    if (unused)
        delete f;
}

// As many calls as there are now; what they lead to waits for the next round.
static void answer(napi_threadsafe_function f)
{
    size_t most;
    {
        std::lock_guard hold(f->lock);
        f->mailed = false;
        most = std::min<size_t>(f->queue.size(), 1000);
    }
    for (size_t i = 0;; i++) {
        void* data;
        {
            std::lock_guard hold(f->lock);
            if (f->closing || f->queue.empty()) {
                if (!f->closing && f->threads)
                    return;
                break;
            }
            if (i == most) {
                f->tell();
                return;
            }
            data = f->queue.front();
            f->queue.pop_front();
            if (f->most)
                f->room.notify_one();
        }
        leniently(f->env, [&] { f->call(f->env, data); });
        if (state().failed || state().stopping)
            return;
    }
    closeFunction(f, [&](auto& run) { leniently(f->env, run); });
}

} // namespace bao

extern "C" {

napi_status napi_create_threadsafe_function(napi_env env, napi_value function, napi_value, napi_value name, size_t most, size_t threads, void* finalizerData, napi_finalize finalizer, void* context, napi_threadsafe_function_call_js callJS, napi_threadsafe_function* result)
{
    CHECK_ENV();
    NEED(name);
    NEED(threads > 0);
    NEED(result);
    if (function) {
        CHECK(valueOf(function).isCallable(), napi_function_expected);
    } else
        NEED(callJS);
    auto* f = new napi_threadsafe_function__ { .env = env, .mail = mine->mail, .context = context, .callJS = callJS, .most = most, .function = { }, .stores = { }, .finalizer = finalizer, .finalizerData = finalizerData, .place = { }, .lock = { }, .room = { }, .queue = { }, .threads = threads };
    if (function)
        f->function.set(env->vm, valueOf(function));
    if (JSValue stores = env->vm.asyncContext())
        f->stores.set(env->vm, stores);
    f->place = mine->functions.insert(mine->functions.begin(), f);
    mine->held++;
    *result = f;
    DONE();
}
napi_status napi_get_threadsafe_function_context(napi_threadsafe_function f, void** result)
{
    *result = f->context;
    return napi_ok;
}
napi_status napi_call_threadsafe_function(napi_threadsafe_function f, void* data, napi_threadsafe_function_call_mode mode)
{
    std::unique_lock hold(f->lock);
    while (f->most && f->queue.size() >= f->most && !f->closing) {
        if (mode == napi_tsfn_nonblocking)
            return napi_queue_full;
        f->room.wait(hold);
    }
    if (!f->closing) {
        f->queue.push_back(data);
        f->tell();
        return napi_ok;
    }
    if (!f->threads)
        return napi_invalid_arg;
    bool last = !--f->threads && f->closed;
    hold.unlock();
    if (last)
        delete f;
    return napi_closing;
}
napi_status napi_acquire_threadsafe_function(napi_threadsafe_function f)
{
    std::lock_guard hold(f->lock);
    if (f->closing)
        return napi_closing;
    f->threads++;
    return napi_ok;
}
napi_status napi_release_threadsafe_function(napi_threadsafe_function f, napi_threadsafe_function_release_mode mode)
{
    std::unique_lock hold(f->lock);
    if (!f->threads)
        return napi_invalid_arg;
    f->threads--;
    if (f->closed) {
        bool last = !f->threads;
        hold.unlock();
        if (last)
            delete f;
        return napi_ok;
    }
    if (!f->threads || mode == napi_tsfn_abort) {
        if (!f->closing) {
            f->closing = mode == napi_tsfn_abort;
            if (f->closing)
                f->room.notify_all();
        }
        f->tell();
    }
    return napi_ok;
}
static napi_status holdFunction(napi_env env, napi_threadsafe_function f, bool held)
{
    CHECK_ENV();
    NEED(f);
    if (f->held != held)
        mine->held += held ? 1 : -1;
    f->held = held;
    DONE();
}
napi_status napi_ref_threadsafe_function(node_api_basic_env env, napi_threadsafe_function f) { return holdFunction(env, f, true); }
napi_status napi_unref_threadsafe_function(node_api_basic_env env, napi_threadsafe_function f) { return holdFunction(env, f, false); }

// ---- Calls that begin in C. What a turn does after its work is done here, too, so these have little to do.

struct napi_async_context__ {
    Strong<Unknown> stores;
};
napi_status napi_async_init(napi_env env, napi_value, napi_value name, napi_async_context* result)
{
    CHECK_ENV();
    NEED(name);
    NEED(result);
    *result = new napi_async_context__;
    if (JSValue stores = env->vm.asyncContext())
        (*result)->stores.set(env->vm, stores);
    DONE();
}
napi_status napi_async_destroy(napi_env env, napi_async_context context)
{
    CHECK_ENV();
    NEED(context);
    delete context;
    DONE();
}
napi_status napi_make_callback(napi_env env, napi_async_context context, napi_value self, napi_value function, size_t count, const napi_value* given, napi_value* result)
{
    CHECK_ENV();
    NEED(self);
    CHECK(!valueOf(self).isUndefinedOrNull(), napi_object_expected);
    JSValue before = env->vm.asyncContext();
    if (context && context->stores)
        env->vm.setAsyncContext(context->stores.get());
    napi_status status = napi_call_function(env, self, function, count, given, result);
    env->vm.setAsyncContext(before);
    return status;
}
napi_status napi_open_callback_scope(napi_env env, napi_value, napi_async_context, napi_callback_scope* result)
{
    CHECK_ENV();
    NEED(result);
    *result = reinterpret_cast<napi_callback_scope>(static_cast<size_t>(++env->callbackScopes));
    DONE();
}
napi_status napi_close_callback_scope(napi_env env, napi_callback_scope scope)
{
    CHECK_ENV();
    NEED(scope);
    if (!env->callbackScopes)
        return napi_callback_scope_mismatch;
    env->callbackScopes--;
    DONE();
}

napi_status napi_fatal_exception(napi_env env, napi_value error)
{
    CHECK_ENV();
    CHECK(!env->thrown, napi_pending_exception);
    NEED(error);
    if (!bao::programHandles(env->global, valueOf(error))) {
        bao::state().failed = true;
        bao::printError(env->global, valueOf(error));
    }
    DONE();
}
void napi_fatal_error(const char* location, size_t locationLength, const char* message, size_t messageLength)
{
    auto text = [](const char* p, size_t n) { return p ? std::string(p, n == NAPI_AUTO_LENGTH ? strlen(p) : n) : std::string(); };
    fprintf(stderr, "FATAL ERROR: %s %s\n", text(location, locationLength).c_str(), text(message, messageLength).c_str());
    bao::abortProgram();
}

// ---- The end

static uint64_t lastHook = 0;
struct napi_async_cleanup_hook_handle__ {
    uint64_t id;
};
napi_status napi_add_env_cleanup_hook(node_api_basic_env env, napi_cleanup_hook run, void* data)
{
    CHECK_ENV();
    NEED(run);
    mine->hooks.push_back({ 0, run, nullptr, data, nullptr });
    return napi_ok;
}
napi_status napi_remove_env_cleanup_hook(node_api_basic_env env, napi_cleanup_hook run, void* data)
{
    CHECK_ENV();
    NEED(run);
    std::erase_if(mine->hooks, [&](auto& hook) { return hook.run == run && hook.data == data; });
    return napi_ok;
}
napi_status napi_add_async_cleanup_hook(node_api_basic_env env, napi_async_cleanup_hook run, void* data, napi_async_cleanup_hook_handle* result)
{
    CHECK_ENV();
    NEED(run);
    auto* handle = new napi_async_cleanup_hook_handle__ { __atomic_add_fetch(&lastHook, 1, __ATOMIC_RELAXED) };
    mine->hooks.push_back({ handle->id, nullptr, run, data, handle });
    if (result)
        *result = handle;
    DONE();
}
napi_status napi_remove_async_cleanup_hook(napi_async_cleanup_hook_handle handle)
{
    if (!handle)
        return napi_invalid_arg;
    if (mine)
        std::erase_if(mine->hooks, [&](auto& hook) { return hook.handle == handle; });
    delete handle;
    return napi_ok;
}

// ---- What they ask of the program

napi_status napi_get_node_version(node_api_basic_env env, const napi_node_version** result)
{
    static const napi_node_version version { 24, 0, 0, "node" }; // as process.version
    CHECK_ENV();
    NEED(result);
    *result = &version;
    DONE();
}
// There is no loop of libuv.
napi_status napi_get_uv_event_loop(node_api_basic_env env, struct uv_loop_s** result)
{
    CHECK_ENV();
    NEED(result);
    return env->set(napi_generic_failure);
}
napi_status node_api_get_module_file_name(node_api_basic_env env, const char** result)
{
    CHECK_ENV();
    NEED(result);
    *result = env->url.c_str();
    DONE();
}

// ---- Loading

// Addons that have no function of the usual name call one of these while they are opened.
static thread_local napi_module* registering = nullptr;
static thread_local bool otherInterface = false;
void napi_module_register(napi_module* module) { registering = module; }
NAPI_EXTERN void node_module_register(void*) { otherInterface = true; }

} // extern "C"

namespace bao {

static napi_env newEnvironment(JSGlobalObject* globalObject, const std::string& path)
{
    VM& vm = globalObject->vm();
    if (!mine) {
        mine = new Addons;
        mine->mail->state = &state();
        vm.heap.addMarkingConstraint(makeUnique<HeldValues>(*mine));
    }
    auto* env = new napi_env__ { .vm = vm, .global = globalObject };
    env->mail = mine->mail;
    env->url = URL::fileURLWithFileSystemPath(makeStringByReplacingAll(String::fromUTF8(path.c_str()), '%', "%25"_s)).string().utf8().data();
    mine->all.push_back(env);
    return env;
}

// __bao_addon(path, exports, flags): what the addon exports
static JSC_DECLARE_HOST_FUNCTION(loadAddon);
JSC_DEFINE_HOST_FUNCTION(loadAddon, (JSGlobalObject* globalObject, CallFrame* callFrame))
{
    VM& vm = globalObject->vm();
    auto scope = DECLARE_THROW_SCOPE(vm);
    auto fail = [&](const String& text, ASCIILiteral code = "ERR_DLOPEN_FAILED"_s) -> EncodedJSValue {
        JSObject* error = createError(globalObject, text);
        error->putDirect(vm, Identifier::fromString(vm, "code"_s), jsString(vm, String(code)));
        throwException(globalObject, scope, error);
        return { };
    };
    std::string path = slashed(callFrame->argument(0).toWTFString(globalObject).utf8().data());
    RETURN_IF_EXCEPTION(scope, { });
    JSValue exports = callFrame->argument(1);
    if (std::ranges::contains(nodeOptions, "--no-addons") || refused(globalObject, Addon, path)) {
        RETURN_IF_EXCEPTION(scope, { });
        return fail("Cannot load native addon because loading addons is disabled."_s, "ERR_DLOPEN_DISABLED"_s);
    }
    RETURN_IF_EXCEPTION(scope, { });

    // Only the first opening of a file runs what registers it, so that is kept for other threads and times.
    static std::mutex lock;
    static std::map<void*, napi_module*> registered;
    void* library;
    napi_module* module;
    {
        std::lock_guard hold(lock);
        registering = nullptr;
        otherInterface = false;
        std::string wrong;
        library = openLibrary(native(path), callFrame->argument(2).isInt32() ? callFrame->argument(2).asInt32() : 0, wrong);
        if (!library)
            return fail(String::fromUTF8(wrong.c_str()));
        if (registering)
            registered[library] = registering;
        auto found = registered.find(library);
        module = found == registered.end() ? nullptr : found->second;
    }
    auto begin = reinterpret_cast<napi_addon_register_func>(findSymbol(library, "napi_register_module_v1"));
    if (!begin && module)
        begin = module->nm_register_func;
    if (!begin && module)
        return fail("Module has no declared entry point."_s);
    if (!begin)
        return fail(makeString(String::fromUTF8(native(path).c_str()), otherInterface || findSymbol(library, "node_register_module_v137") ? " uses V8 or Node itself. bao loads native addons that use only Node-API."_s : ": Module did not self-register, so it is no native addon."_s));
    auto* env = newEnvironment(globalObject, path);
    if (auto version = reinterpret_cast<node_api_addon_get_api_version_func>(findSymbol(library, "node_api_module_get_api_version_v1")))
        env->version = version();
    if (env->version > static_cast<int32_t>(kNodeAPI) && env->version != NAPI_VERSION_EXPERIMENTAL)
        return fail(makeString(String::fromUTF8(native(path).c_str()), " needs version "_s, env->version, " of Node-API, and bao has version "_s, kNodeAPI, "."_s));
    JSValue result;
    enter(env, [&] { result = valueOf(begin(env, env->give(exports))); });
    RETURN_IF_EXCEPTION(scope, { });
    return JSValue::encode(result && !result.isUndefined() ? result : exports);
}

// __bao_external(value): the address that an external value has, undefined for any other value
static JSC_DECLARE_HOST_FUNCTION(external);
JSC_DEFINE_HOST_FUNCTION(external, (JSGlobalObject*, CallFrame* callFrame))
{
    void** data = externalData(callFrame->argument(0));
    return JSValue::encode(data ? jsNumber(static_cast<double>(reinterpret_cast<uintptr_t>(*data))) : jsUndefined());
}

void addAddonFunctions(VM& vm, JSGlobalObject* globalObject)
{
    globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, "__bao_addon"_s), 3, loadAddon, ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
    globalObject->putDirectNativeFunction(vm, globalObject, Identifier::fromString(vm, "__bao_external"_s), 1, external, ImplementationVisibility::Public, NoIntrinsic, static_cast<unsigned>(PropertyAttribute::DontEnum));
}

// ---- The turns

void callLater(napi_env env, napi_env__::Later what)
{
    if (!what.run)
        return;
    auto mail = env->mail;
    {
        std::lock_guard hold(mail->lock);
        if (mail->state) {
            mail->later.push_back({ env, what });
            mail->wake();
            return;
        }
    }
    what.run(env, what.data, what.hint);
}

bool addonsWait() { return mine && (mine->working || mine->held); }

void runAddons()
{
    if (!mine)
        return;
    auto stop = [] { return state().failed || state().stopping; };
    Mail& mail = *mine->mail;
    decltype(mail.later) later;
    decltype(mail.done) done;
    decltype(mail.called) called;
    {
        std::lock_guard hold(mail.lock);
        later.swap(mail.later);
        done.swap(mail.done);
        called.swap(mail.called);
    }
    bool dead = false;
    for (napi_env env : mine->all)
        dead |= !env->dead.empty();
    if (dead || !later.empty()) {
        for (size_t i = 0; i < mine->all.size(); i++) { // one of them may load another
            napi_env env = mine->all[i];
            while (!env->dead.empty() && !stop()) {
                auto* reference = env->dead.front();
                env->dead.pop_front();
                reference->waits = false;
                enterInTurn(env, [&] { reference->end(); });
            }
        }
    }
    while (!later.empty() && !stop()) {
        auto [env, what] = later.front();
        later.pop_front();
        enterInTurn(env, [&] { what.run(env, what.data, what.hint); });
    }
    while (!done.empty() && !stop()) {
        auto* work = done.front();
        done.pop_front();
        enterInTurn(work->env, [&] { complete(work); });
    }
    while (!called.empty() && !stop()) {
        auto* f = called.front();
        called.pop_front();
        answer(f);
    }
    // For closeAddons, if the program ends here.
    std::lock_guard hold(mail.lock);
    mail.later.insert(mail.later.begin(), later.begin(), later.end());
    mail.done.insert(mail.done.begin(), done.begin(), done.end());
    mail.called.insert(mail.called.begin(), called.begin(), called.end());
}

void closeAddons()
{
    if (!mine)
        return;
    JSLockHolder lock(*state().vm);
    for (napi_env env : mine->all)
        env->closing = true;
    // None of them may have JavaScript run, so nothing is thrown.
    auto plainly = [](napi_env env, const std::function<void()>& run) {
        size_t mark = env->handles.size();
        run();
        env->handles.resize(mark);
        env->thrown = JSValue();
    };
    while (!mine->hooks.empty()) {
        auto hook = mine->hooks.back();
        mine->hooks.pop_back();
        if (hook.run)
            hook.run(hook.data);
        else
            hook.slow(hook.handle, hook.data); // and removes itself when it is done
    }
    while (!mine->functions.empty()) {
        auto* f = mine->functions.front();
        closeFunction(f, [&](auto& run) { plainly(f->env, run); });
    }
    {
        // Work that has not begun does not begin, and what has is waited for.
        std::unique_lock hold(pool.lock);
        auto ours = [](napi_async_work work) { return work->mail == mine->mail; };
        for (auto it = pool.queue.begin(); it != pool.queue.end();) {
            if (!ours(*it)) {
                ++it;
                continue;
            }
            (*it)->status = napi_cancelled;
            std::lock_guard mailed(mine->mail->lock);
            mine->mail->done.push_back(*it);
            it = pool.queue.erase(it);
        }
        pool.ended.wait(hold, [&] { return std::none_of(pool.running.begin(), pool.running.end(), ours); });
    }
    decltype(mine->mail->later) later;
    decltype(mine->mail->done) done;
    {
        std::lock_guard hold(mine->mail->lock);
        mine->mail->state = nullptr;
        later.swap(mine->mail->later);
        done.swap(mine->mail->done);
        mine->mail->called.clear();
    }
    for (auto* work : done)
        plainly(work->env, [&] { complete(work); });
    for (auto& [env, what] : later)
        plainly(env, [&] { what.run(env, what.data, what.hint); });
    while (!mine->all.empty()) {
        napi_env env = mine->all.back();
        while (!env->references.empty()) {
            auto* reference = env->references.front();
            plainly(env, [&] { reference->close(); });
        }
        if (env->instance.run)
            plainly(env, [&] { env->instance.run(env, env->instance.data, env->instance.hint); });
        env->carriers.clear();
        env->functions.clear();
        mine->all.pop_back();
        release(env);
    }
}

} // namespace bao
