#pragma once

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS)

#include <cstdio>

template <typename... Ts>
void print_any(const char *colour, const char *format, Ts... args) {
    printf("\x1B[%sm", colour);
    printf(format, args...);
    printf("\x1B[m\n");
}

template <typename... Ts>
void print_error(const char *format, Ts... args) {
    print_any("31", format, args...);
}

template <typename... Ts>
void print_warn(const char *format, Ts... args) {
    print_any("33", format, args...);
}

template <typename... Ts>
void print_info(const char *format, Ts... args) {
    print_any("32", format, args...);
}

template <typename... Ts>
void print_debug(const char *format, Ts... args) {
    print_any("34", format, args...);
}

template <typename... Ts>
void print_verbose(const char *format, Ts... args) {
    printf(format, args...);
    printf("\n");
}
#elif defined(PACKET_HANDLING_PLATFORM_ANDROID)
#include "utility.hpp"
#elif defined(PACKET_HANDLING_PLATFORM_NONE)
template <typename... Ts>
void print_error(const char *format, Ts... args) {
    std::ignore = format;
    ((std::ignore = args), ...);
}

template <typename... Ts>
void print_warn(const char *format, Ts... args) {
    std::ignore = format;
    ((std::ignore = args), ...);
}

template <typename... Ts>
void print_info(const char *format, Ts... args) {
    std::ignore = format;
    ((std::ignore = args), ...);
}

template <typename... Ts>
void print_debug(const char *format, Ts... args) {
    std::ignore = format;
    ((std::ignore = args), ...);
}

template <typename... Ts>
void print_verbose(const char *format, Ts... args) {
    std::ignore = format;
    ((std::ignore = args), ...);
}
#elif
#error "Expected a packet handling platform define
#endif