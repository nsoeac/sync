#pragma once

#if defined(_MSC_VER)
#include <windows.h>
#include <comdef.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <print>
#else
#include <jni.h>

#include <arpa/inet.h>
#include <byteswap.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/timerfd.h>
#include <unistd.h>
#endif

#include <vector>
#include <format>
#include <span>
#include <cassert>
#include <chrono>
#include <mutex>
#include <algorithm>
#include <iostream>
#include <ranges>
#include <bit>
#include <concepts>
#include <variant>
#include <map>
#include <queue>
#include <list>