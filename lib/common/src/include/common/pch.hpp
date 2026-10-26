#pragma once

#if defined(__llvm__)
#include <byteswap.h>
#endif

#include <encoding/encoding.hpp>
#include <logging/logging.hpp>

#include <span>
#include <format>
#include <optional>
#include <cassert>
#include <bit>
#include <algorithm>
#include <mutex>