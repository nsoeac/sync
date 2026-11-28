#pragma once

namespace lib {

#if defined(_DEBUG)
inline constexpr bool DEBUG = true;
#else
inline constexpr bool DEBUG = false;
#endif

}