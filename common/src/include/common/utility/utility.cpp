#include "utility.hpp"

#include <common/encoding/encoding.hpp>

Writer::Writer(std::span<std::byte> buffer) :
    buffer(buffer),
    head(buffer.begin()) {}

void Writer::put(const void *data, size_t byte_count) {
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

void Reader::advance(size_t byte_count) {
    head += byte_count;
}

size_t Reader::position() const {
    return head - buffer.begin();
}

size_t Reader::remaining() const {
    return std::distance(head, buffer.end());
}

std::span<const std::byte> Reader::remaining_span() const {
    std::span<const std::byte> remaining_span = { head, buffer.end() };
    return remaining_span;
}

Reader::operator bool() const {
    assert(head <= buffer.end());
    return head < buffer.end();
}

void Reader::set_position(size_t offset) {
    auto new_head = std::next(buffer.begin(), offset);
    assert(new_head >= buffer.begin());
    assert(new_head <= buffer.end());
    head = new_head;
}

std::string Reader::read_utf16be_string(size_t size) {
    assert((size % sizeof(wchar_t)) == 0);

    auto new_head = offset_head(size);

    size_t count = size / sizeof(wchar_t);

    std::wstring utf16;
    utf16.resize(count);
    std::span<const uint16_t> span{ reinterpret_cast<const uint16_t *>(head.operator->()), count };
    for (size_t i = 0; i < count; i++) {
#if defined(__llvm__)
        utf16[i] = bswap_16(static_cast<uint16_t>(span[i]));
#else
        utf16[i] = std::byteswap(span[i]);
#endif
    }

    std::string utf8 = utf::convert(utf16);
    head = new_head;
    return utf8;
}

std::span<const std::byte> Reader::get_span() const {
    return buffer;
}

[[nodiscard]] std::span<const std::byte>::iterator Reader::offset_head(ptrdiff_t offset) {
    auto new_head = std::next(head, offset);
    assert(new_head >= buffer.begin());
    assert(new_head <= buffer.end());
    return new_head;
}