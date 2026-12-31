// Running package.json's scripts, and a program again when its files change: not on Windows yet.
#include "host.h"
#include "system.h"

#include <cstdio>

namespace bao {

[[noreturn]] static void missing(const char* what)
{
    fprintf(stderr, "error: bao does not have %s on Windows yet\n", what);
    finish(1);
}

bool runScript(const std::string&, const std::vector<std::string>&) { missing("scripts of package.json"); }
void runAsNode(const std::string&, const std::vector<std::string>&) { missing("--run"); }
void listScripts() { missing("scripts of package.json"); }
bool setWatchSignal(const std::string&) { return false; }
void watch(std::vector<std::string>, bool) { missing("--watch"); }
void loaded(const std::string&) { }

} // namespace bao

extern "C" void bao_loaded(const uint8_t*, uint64_t, bool) { }
