#pragma once
#include <string>
#include <vector>

namespace bao {

// What a program keeps when the kernel holds the permission model, too.
struct Wish {
    bool readAll = false, writeAll = false, netAll = false;
    bool names = false; // whether it may reach anything of the network
    std::vector<std::string> reads, writes; // folders and files, also some that are not there yet
    std::vector<std::string> runtimeReads; // what bao reads for itself
    std::vector<int> ports;
};
struct Confined {
    std::vector<std::string> what; // the permissions that the kernel holds, named as the options are
    std::string why; // or why it holds none
};
// For good, for this thread and all that it starts, so it has to be the only one.
Confined confine(const Wish&);

} // namespace bao
