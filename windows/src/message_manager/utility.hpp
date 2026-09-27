#pragma once

#include <format>
#include <span>
#include <vector>
#include <algorithm>
#include <mutex>
#include <cassert>

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS) || defined(PACKET_HANDLING_PLATFORM_NONE)
#include <print>
void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);
#elif defined(PACKET_HANDLING_PLATFORM_ANDROID)
#include <utility.hpp>
#else
#error "Expected a packet handling platform define
#endif

struct Writer {
private:
    std::span<std::byte> buffer;
    std::span<std::byte>::iterator head;
public:
    Writer(std::span<std::byte> buffer);
    void put(void *data, size_t byte_count);
    size_t remaining() const;
    bool can_put(size_t byte_count) const;
    size_t position() const;

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    void put(T arithmetic_value) {
        if (!can_put(sizeof(T))) {
            throw std::runtime_error(std::format("Writer::put: Can't put value {} ({} bytes) in buffer with {} bytes remaining", arithmetic_value, sizeof(T), remaining()));
        }

        std::memcpy(head.operator->(), &arithmetic_value, sizeof(T));
        head += sizeof(T);
    }
};

struct Reader {
private:
    std::span<const std::byte> buffer;
    std::span<const std::byte>::iterator head;
public:
    Reader(std::span<const std::byte> buffer);
    void get(void *data, size_t byte_count);
    void advance(size_t byte_count);
    size_t position() const;
    size_t remaining() const;
    bool can_get(size_t byte_count) const;
    std::span<const std::byte> remaining_span() const;

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    T get() {
        if (!can_get(sizeof(T))) {
            throw std::runtime_error(std::format("Reader::get: Can't get {} in buffer with {} bytes remaining", sizeof(T), remaining()));
        }

        T value = 0;
        std::memcpy(&value, head.operator->(), sizeof(T));
        head += sizeof(T);
        return value;
    }
};