#include "utility.hpp"

#if defined(PACKET_HANDLING_PLATFORM_WINDOWS)
#include <print>

void print_error(std::string_view string) {
    std::println("\x1B[31m{}\x1B[m", string);
}

void print_warn(std::string_view string) {
    std::println("\x1B[33m{}\x1B[m", string);
}

void print_info(std::string_view string) {
    std::println("\x1B[32m{}\x1B[m", string);
}

void print_debug(std::string_view string) {
    std::println("\x1B[34m{}\x1B[m", string);
}

void print_verbose(std::string_view string) {
    std::println("{}", string);
}
#elif defined(PACKET_HANDLING_PLATFORM_NONE)
void print_error(std::string_view string) { std::ignore = string; }
void print_warn(std::string_view string) { std::ignore = string; }
void print_info(std::string_view string) { std::ignore = string; }
void print_debug(std::string_view string) { std::ignore = string; }
void print_verbose(std::string_view string) { std::ignore = string; }
#endif

Writer::Writer(std::span<std::byte> buffer) :
    buffer(buffer),
    head(buffer.begin()) {}

void Writer::put(void *data, size_t byte_count) {
    if (!can_put(byte_count)) {
        throw std::runtime_error(std::format("Writer::put: Can't put {} bytes in buffer with {} bytes remaining", byte_count, remaining()));
    }

    std::memcpy(head.operator->(), data, byte_count);
    head += byte_count;
}

size_t Writer::remaining() const {
    size_t bytes_remaining = buffer.end() - head;
    return bytes_remaining;
}

bool Writer::can_put(size_t byte_count) const {
    size_t bytes_remaining = remaining();
    bool valid = bytes_remaining >= byte_count;
    return valid;
}

size_t Writer::position() const {
    return head - buffer.begin();
}

Reader::Reader(std::span<const std::byte> buffer) :
    buffer(buffer),
    head(buffer.begin()) {}

void Reader::get(void *data, size_t byte_count) {
    if (!can_get(byte_count)) {
        throw std::runtime_error(std::format("Reader::get: Can't get {} bytes in buffer with {} bytes remaining", byte_count, remaining()));
    }

    std::memcpy(data, head.operator->(), byte_count);
    head += byte_count;
}

void Reader::advance(size_t byte_count) {
    head += byte_count;
}

size_t Reader::position() const {
    return head - buffer.begin();
}

size_t Reader::remaining() const {
    size_t bytes_remaining = buffer.end() - head;
    return bytes_remaining;
}

bool Reader::can_get(size_t byte_count) const {
    size_t bytes_remaining = remaining();
    bool valid = bytes_remaining >= byte_count;
    return valid;
}

std::span<const std::byte> Reader::remaining_span() const {
    std::span<const std::byte> remaining_span = { head, buffer.end() };
    return remaining_span;
}