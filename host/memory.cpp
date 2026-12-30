// How much memory the engine may use: `--max-old-space-size`, and what a container leaves it. The engine lets its
// heap grow by a share that depends on how much memory it thinks there is.
#include "config.h"
#include "baocore.h"
#include "host.h"
#include <csignal>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <unordered_set>
#include <JavaScriptCore/ArrayBuffer.h>
#include <JavaScriptCore/HeapIterationScope.h>
#include <JavaScriptCore/HeapObserver.h>
#include <JavaScriptCore/JSArrayBuffer.h>
#include <JavaScriptCore/JSArrayBufferView.h>
#include <JavaScriptCore/JSCInlines.h>
#include <JavaScriptCore/MarkedSpaceInlines.h>
#include <JavaScriptCore/Options.h>
#include <wtf/RAMSize.h>

using namespace JSC;

namespace bao {

static constexpr double kMB = 1024 * 1024;
static size_t limit = 0; // that `--max-old-space-size` gives; set before there is a second thread
static size_t available = 0; // of a container

static constexpr std::string_view kSize = "--max-old-space-size=", kShare = "--max-old-space-size-percentage=";

static double numberIn(std::string_view text)
{
    if (text.empty() || text.find_first_not_of("0123456789.eE-") != text.npos) // strtod would also take spaces, "inf" and hexadecimal
        return -1;
    std::string all(text);
    char* end = nullptr;
    double n = strtod(all.c_str(), &end);
    return end == all.c_str() + all.size() ? n : -1;
}

std::string wrongMemoryOption(std::string_view option)
{
    if (!option.starts_with(kShare))
        return "";
    std::string_view value = option.substr(kShare.size());
    if (value.empty())
        return std::string(kShare) + " requires an argument";
    double share = numberIn(value);
    return share > 0 && share <= 100 ? "" : std::string(kShare.substr(0, kShare.size() - 1)) + " must be greater than 0 and up to 100. Got: " + std::string(value);
}

// Before the engine starts.
void limitMemory()
{
    available = static_cast<size_t>(eider_memory_limit());
    if (available >= WTF::ramSize())
        available = 0;
    bool shared = false; // a share goes before a size
    for (std::string_view option : nodeOptions) {
        double n = -1;
        if (option.starts_with(kSize) && !shared)
            n = numberIn(option.substr(kSize.size())) * kMB;
        else if (option.starts_with(kShare)) {
            n = numberIn(option.substr(kShare.size())) / 100 * static_cast<double>(available ? available : WTF::ramSize());
            shared = true;
        }
        if (n >= 0)
            limit = static_cast<size_t>(n); // 0 is none
    }
    if (size_t most = limit && available ? std::min(limit, available) : limit + available)
        Options::forceRAMSize() = most;
    // While it collects beside the program, the heap can grow to several times of what is in use, and in a small
    // container the system ends the program for it. So the program waits there: its pauses are longer, but it goes on.
    if (available && available < 2048 * static_cast<size_t>(kMB))
        Options::useConcurrentGC() = false;
}

size_t memoryLimit() { return limit ? limit : available; }

[[noreturn]] static void outOfMemory(size_t kept)
{
    char text[320];
    int n = snprintf(text, sizeof text,
        "\nFATAL ERROR: Reached heap limit Allocation failed - JavaScript heap out of memory\n"
        "The program still uses %.0f MB after a garbage collection, and --max-old-space-size allows %.0f MB.\n",
        std::ceil(static_cast<double>(kept) / kMB), static_cast<double>(limit) / kMB);
    [[maybe_unused]] ssize_t written = write(STDERR_FILENO, text, static_cast<size_t>(n));
    signal(SIGABRT, SIG_DFL);
    abort();
}

// Told on whatever thread ends a collection, while no JavaScript runs.
class Watcher final : public HeapObserver {
public:
    explicit Watcher(JSC::Heap& heap)
        : m_heap(heap)
    {
    }
    void willGarbageCollect() final { }
    void didGarbageCollect(CollectionScope scope) final
    {
        if (scope != CollectionScope::Full)
            return;
        size_t all = m_heap.size(), outside = std::min(all, m_heap.extraMemorySize());
        if (all - outside > limit)
            outOfMemory(all - outside);
        state().heapFull = all > limit;
    }

private:
    JSC::Heap& m_heap;
};

void watchMemory(VM& vm)
{
    if (limit)
        vm.heap.addObserver(new Watcher(vm.heap)); // as long as the engine
}

// Of what is outside of the heap, long texts count, but buffers do not, as in Node: so they are added up, when it matters.
void checkMemory(VM& vm)
{
    if (!state().heapFull)
        return;
    state().heapFull = false;
    JSLockHolder lock(vm);
    size_t buffers = 0;
    std::unordered_set<const ArrayBuffer*> seen; // several views can have one
    auto add = [&](const ArrayBuffer* buffer) {
        if (buffer && seen.insert(buffer).second)
            buffers += buffer->byteLength();
    };
    {
        HeapIterationScope scope(vm.heap);
        vm.heap.objectSpace().forEachLiveCell(scope, [&](HeapCell* cell, HeapCell::Kind kind) {
            if (isJSCellKind(kind)) {
                auto* one = static_cast<JSCell*>(cell);
                if (auto* buffer = dynamicDowncast<JSArrayBuffer>(one))
                    add(buffer->impl());
                else if (auto* view = dynamicDowncast<JSArrayBufferView>(one)) {
                    if (view->hasArrayBuffer())
                        add(view->possiblySharedBuffer());
                    else if (view->mode() == OversizeTypedArray)
                        buffers += view->byteLength();
                }
            }
            return IterationStatus::Continue;
        });
    }
    size_t all = vm.heap.sizeAfterLastFullCollection();
    if (all > buffers && all - buffers > limit)
        outOfMemory(all - buffers);
}

}
