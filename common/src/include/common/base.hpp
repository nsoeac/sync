#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

namespace lib {

#if defined(_MSC_VER)
using handle_type = HANDLE;
#else
using handle_type = int;
#endif

}