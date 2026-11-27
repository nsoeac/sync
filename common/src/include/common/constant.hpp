#pragma once

namespace lib {

#if defined(_DEBUG)
inline constexpr bool DEBUG = true;
#else
inline constexpr bool DEBUG = false;
#endif

inline constexpr size_t PACKET_SIZE = 1'384;

}