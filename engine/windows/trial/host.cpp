// The C++ half of the trial: JavaScriptCore started as host/main.cpp does, with functions in both directions between JavaScript
// and Eider. Prints what the checks in trial.js found, and ends with 1 if one failed.
#include <cmakeconfig.h>
#include <cstddef> // the headers of the engine need these first
#include <JavaScriptCore/Completion.h>
#include <JavaScriptCore/InitializeThreading.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/ObjectConstructor.h>
#include <JavaScriptCore/Options.h>
#include <JavaScriptCore/SourceCode.h>
#include <wtf/MainThread.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "trial.h"

using namespace JSC;

static VM* theVM;
static JSGlobalObject* theGlobal;
static bool failed;

JSC_DECLARE_HOST_FUNCTION(sumInEider);
JSC_DEFINE_HOST_FUNCTION(sumInEider, (JSGlobalObject*, CallFrame* frame))
{
    return JSValue::encode(jsNumber(static_cast<double>(eider_sum(static_cast<int64_t>(frame->argument(0).asNumber())))));
}

JSC_DECLARE_HOST_FUNCTION(print);
JSC_DEFINE_HOST_FUNCTION(print, (JSGlobalObject* global, CallFrame* frame))
{
    puts(frame->argument(0).toWTFString(global).utf8().data());
    return JSValue::encode(jsUndefined());
}

static JSValue run(const std::string& text, const char* name)
{
    NakedPtr<Exception> exception;
    JSValue value = evaluate(theGlobal, makeSource(String::fromUTF8(text.c_str()), SourceOrigin(), SourceTaintedOrigin::Untainted, String::fromUTF8(name)), JSValue(), exception);
    if (!exception)
        return value;
    printf("FAIL %s: %s\n", name, exception->value().toWTFString(theGlobal).utf8().data());
    failed = true;
    return jsNumber(0);
}

extern "C" int64_t trial_turn(int64_t n)
{
    JSLockHolder lock(*theVM);
    JSValue answer = run("turn(" + std::to_string(n) + ")", "turn");
    return static_cast<int64_t>(answer.asNumber());
}

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    std::ifstream file(argv[1], std::ios::binary);
    std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    WTF::initializeMainThread();
    JSC::initialize([] { Options::useSharedArrayBuffer() = true; });
    VM& vm = VM::create(HeapType::Large).leakRef();
    theVM = &vm;
    {
        JSLockHolder lock(vm);
        theGlobal = JSGlobalObject::create(vm, JSGlobalObject::createStructure(vm, jsNull()));
        gcProtect(theGlobal);
        theGlobal->putDirectNativeFunction(vm, theGlobal, Identifier::fromString(vm, "sumInEider"_s), 1, sumInEider, ImplementationVisibility::Public, NoIntrinsic, 0);
        theGlobal->putDirectNativeFunction(vm, theGlobal, Identifier::fromString(vm, "print"_s), 1, print, ImplementationVisibility::Public, NoIntrinsic, 0);
        run(source, argv[1]);
    }
    // As in bao, Eider has the main thread, and the engine's lock is free between turns.
    int64_t turns = eider_run_loop(100000);
    printf("%s 100000 turns from Eider: %lld\n", turns == 100000 ? "ok  " : "FAIL", static_cast<long long>(turns));
    failed |= turns != 100000;
    {
        JSLockHolder lock(vm);
        failed |= run("failures", "failures").asNumber() != 0;
    }
    fflush(stdout);
    _Exit(failed);
}
