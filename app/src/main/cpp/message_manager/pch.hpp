#pragma once

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS) || defined(PACKET_HANDLING_PLATFORM_NONE)
#include <print>
#endif

#include <cstdio>
#include <span>
#include <vector>
#include <format>
#include <algorithm>
#include <variant>
#include <cassert>
#include <mutex>
#include <string>