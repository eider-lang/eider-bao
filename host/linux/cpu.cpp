// What bao does with one CPU, or with the time of one.
#include "system.h"

#include <cstdio>
#include <cstdlib>
#include <sched.h>
#include <string>

extern "C" void eider_start_tasks();

namespace bao {

extern bool oneCPU; // host/direct.cpp

// Whether a control group lets this process use the time of one CPU at most, as `docker run --cpus=1` does:
// it sees all CPUs then, but has to stop when its threads have used that up together.
static bool hasQuotaOfOne()
{
    std::string groups = systemText("/proc/self/cgroup");
    for (size_t at = 0; at < groups.size();) {
        // number:controllers:path; version 2 has the number 0 and no controllers.
        std::string line = groups.substr(at, groups.find('\n', at) - at);
        at += line.size() + 1;
        size_t first = line.find(':'), second = line.find(':', first + 1);
        if (first == line.npos || second == line.npos)
            continue;
        std::string controllers = "," + line.substr(first + 1, second - first - 1) + ",", path = line.substr(second + 1);
        bool two = controllers == ",,";
        if (!two && controllers.find(",cpu,") == controllers.npos)
            continue;
        // The limits of the groups around it hold too. In a container only the last may be there, which is its own.
        for (;;) {
            if (path == "/")
                path.clear();
            long long quota = -1, period = 0;
            if (two)
                sscanf(systemText("/sys/fs/cgroup" + path + "/cpu.max").c_str(), "%lld %lld", &quota, &period); // or "max"
            else {
                sscanf(systemText("/sys/fs/cgroup/cpu" + path + "/cpu.cfs_quota_us").c_str(), "%lld", &quota);
                sscanf(systemText("/sys/fs/cgroup/cpu" + path + "/cpu.cfs_period_us").c_str(), "%lld", &period);
            }
            if (quota > 0 && quota <= period)
                return true;
            if (path.empty() || path.rfind('/') == path.npos)
                break;
            path.resize(path.rfind('/'));
        }
    }
    return false;
}

// With one CPU, JavaScript and the tasks of the server take turns on it. By default a
// thread that is woken interrupts the one that woke it, so each request costs two switches;
// SCHED_BATCH leaves that one its turn, and work is handed over in batches. Eider's four workers
// would only wake each other: a worker that blocks still gets a replacement.
void suitCPUs()
{
    cpu_set_t cpus;
    bool one = !sched_getaffinity(0, sizeof cpus, &cpus) && CPU_COUNT(&cpus) == 1;
    oneCPU = one || hasQuotaOfOne();
    if (!one) // the threads can run at the same time then, and the rest gains nothing
        return;
    sched_param none { };
    if (sched_getscheduler(0) == SCHED_OTHER)
        sched_setscheduler(0, SCHED_BATCH, &none); // the threads that follow have it too
    if (getenv("EIDER_WORKERS"))
        return;
    setenv("EIDER_WORKERS", "1", 1);
    eider_start_tasks();
    unsetenv("EIDER_WORKERS"); // it is not for the programs that this one starts
}

} // namespace bao
