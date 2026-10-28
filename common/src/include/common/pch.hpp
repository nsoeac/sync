#pragma once

#if defined(_MSC_VER)
#include <windows.h>
#include <comdef.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <byteswap.h>
#include <android/log.h>
#include <jni.h>
#endif

#include <vector>
#include <format>
#include <span>
#include <cassert>
#include <chrono>
#include <mutex>
#include <algorithm>