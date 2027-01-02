// The asynchronous work of node:fs: a few threads do it, and each event loop takes what is done for it. To start a task
// for each operation, and to pass it and its result through channels, takes longer than most of them.
#include "host.h"
#include "system.h"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <pthread.h>

namespace bao {
namespace {

constexpr size_t kThreads = 4, kMostThreads = 256;
// More than the first few are only started when nothing has been taken up for so long: one that reads from a pipe
// waits for as long as nobody writes to it.
constexpr int64_t kHeldUp = 10000000;

// Of one event loop.
struct Desk {
    std::mutex lock;
    std::vector<Work> done;
    int waker = -1;
    bool asleep = false, closed = false;
};

struct Job {
    std::shared_ptr<Desk> desk;
    Work work;
    std::string path, data;
};

struct Pool {
    std::mutex lock;
    std::condition_variable some;
    std::deque<Job> jobs;
    size_t threads = 0, idle = 0;
    int64_t taken = 0; // when one was last taken up
};
Pool& pool = *new Pool; // its threads outlive everything

struct Mine {
    std::shared_ptr<Desk> desk;
    std::vector<Work> done; // in turn, from `next`
    size_t next = 0;
    int64_t left = 0;
    ~Mine() { closeWork(); }
};
thread_local Mine mine;

int64_t now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// For a worker that has ended: nobody else closes the file.
void forget(const Work& work)
{
    if (work.operation != kOpenFile || work.result < 0)
        return;
    std::string nothing, answer;
    fileCall(kCloseFile, nothing, std::to_string(work.result), answer);
}

void finish(Job& job)
{
    job.work.result = fileNow(job.work.operation, job.path, job.data, job.work.answer);
    if (job.work.operation < kOpenFile)
        job.work.path = std::move(job.path);
    Desk& desk = *job.desk;
    std::lock_guard at(desk.lock);
    if (!desk.closed) {
        desk.done.push_back(std::move(job.work));
        if (std::exchange(desk.asleep, false))
            wake(desk.waker);
    } else
        forget(job.work);
}

void* workForEver(void*)
{
    std::unique_lock hold(pool.lock);
    for (;;) {
        pool.idle++;
        pool.some.wait(hold, [] { return !pool.jobs.empty(); });
        pool.idle--;
        Job job = std::move(pool.jobs.front());
        pool.jobs.pop_front();
        pool.taken = now();
        hold.unlock();
        finish(job);
        job = { };
        hold.lock();
    }
}

void hire()
{
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 1 << 20);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    if (!pthread_create(&thread, &attributes, workForEver, nullptr))
        pool.threads++;
    pthread_attr_destroy(&attributes);
}

} // namespace

bool isFileNow(int64_t operation)
{
    return kFilesHere && (operation == 1 || operation == kReadWhole || (operation >= kOpenFile && operation <= 45) || operation == 52 || operation == 56 || operation == 57);
}

int64_t fileNow(int operation, std::string& path, const std::string& data, std::string& answer)
{
    bool whole = operation == kReadWhole || operation == 1;
    return fileCall(whole ? 63 : operation, path, !whole ? data : operation == 1 ? "0" : "2147483647", answer);
}

void startWork(int64_t id, int operation, std::string&& path, std::string&& data)
{
    if (!mine.desk)
        mine.desk = std::make_shared<Desk>();
    mine.left++;
    std::lock_guard hold(pool.lock);
    if (pool.jobs.empty())
        pool.taken = now();
    pool.jobs.push_back({ mine.desk, { id, operation, 0, { }, { } }, std::move(path), std::move(data) });
    if (pool.jobs.size() > pool.idle && pool.threads < kThreads)
        hire();
    if (pool.threads) {
        pool.some.notify_one();
        return;
    }
    Job job = std::move(pool.jobs.back()); // the system allows no thread
    pool.jobs.pop_back();
    finish(job);
}

bool nextWork(Work& work)
{
    if (!mine.left)
        return false;
    if (mine.next == mine.done.size()) {
        mine.done.clear();
        mine.next = 0;
        std::lock_guard at(mine.desk->lock);
        mine.done.swap(mine.desk->done);
    }
    if (mine.done.empty())
        return false;
    work = std::move(mine.done[mine.next++]);
    mine.left--;
    return true;
}

void closeWork()
{
    if (!mine.desk)
        return;
    std::vector<Work> done;
    {
        std::lock_guard at(mine.desk->lock);
        mine.desk->closed = true;
        done.swap(mine.desk->done);
    }
    for (auto& work : done)
        forget(work);
    for (; mine.next < mine.done.size(); mine.next++)
        forget(mine.done[mine.next]);
    mine.done.clear();
    mine.next = 0;
    mine.desk = nullptr;
    mine.left = 0;
}

} // namespace bao

extern "C" {

// How much this event loop waits for.
int64_t bao_work_left() { return bao::mine.left; }

// When it is to call this again, if it waits: there are more threads then, if all are held up.
int64_t bao_work_due()
{
    using namespace bao;
    if (!mine.left)
        return INT64_MAX;
    std::lock_guard hold(pool.lock);
    if (pool.jobs.empty() || pool.threads >= kMostThreads)
        return INT64_MAX;
    int64_t at = now();
    if (at - pool.taken >= kHeldUp) {
        hire();
        pool.taken = at;
    }
    return pool.taken + kHeldUp;
}

// Before it sleeps, until bao_work_awake: what is done then wakes it. Not if something is done already.
bool bao_work_asleep(int32_t waker)
{
    using namespace bao;
    if (!mine.left)
        return true;
    std::lock_guard at(mine.desk->lock);
    if (!mine.desk->done.empty() || mine.next < mine.done.size())
        return false;
    mine.desk->waker = waker;
    mine.desk->asleep = true;
    return true;
}

void bao_work_awake()
{
    using namespace bao;
    if (!mine.desk)
        return;
    std::lock_guard at(mine.desk->lock);
    mine.desk->asleep = false;
}

void bao_work_close() { bao::closeWork(); }

}
