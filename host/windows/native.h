// What the shared code needs of Windows by its own names: addresses, and turning them into text.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#ifndef NOMINMAX
#define NOMINMAX 1
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
// Words that the engine and AWS-LC use as well.
#undef DELETE
#undef ERROR
#undef IN
#undef OUT
#undef X509_NAME
#undef X509_EXTENSIONS
