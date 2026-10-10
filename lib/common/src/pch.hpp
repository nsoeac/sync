#pragma once

#if defined(_MSC_VER)
#include <win32/win32.hpp>
#else
#include <ndk/ndk.hpp>
#endif

#include <span>
#include <format>
#include <string>
#include <cassert>
#include <mutex>