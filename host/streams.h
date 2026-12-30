// What host/direct.cpp, which waits for all connections of an event loop, and host/streams.cpp share.
#pragma once
#include <cstdint>

namespace bao {
constexpr uint64_t kStream = uint64_t(1) << 62; // in what a poller says of a socket: it is a stream's
void openStreams(int poller);
void closeStreams();
void streamHappened(uint64_t which, bool readable, bool hung);
bool streamsReady();
int stepStreams(); // 0: nothing to do, 1: a turn has run, 2: and bao_stream_gone knows a stream that is closed
}
