#include "stream.hpp"

#include <common/meta.hpp>
#include <common/encoding/encoding.hpp>

namespace lib {

std::byte bitstream_reader::get_current_byte() {
    size_t byte_index = byte_offset();
    assert(byte_index < buffer.size());
    std::byte byte_value = buffer[byte_index];
    return byte_value;
}

unsigned bitstream_reader::get_zero_bit_count() {
    unsigned zero_bit_count = 0;
    while (read_bits(1) == 0) {
        zero_bit_count += 1;
    }

    return zero_bit_count;
}

bitstream_reader::bitstream_reader(std::span<const std::byte> buffer, size_t byte_offset) :
    buffer(buffer),
    bit_offset_(byte_offset * 8) {}

bool bitstream_reader::is_aligned() const {
    bool is_aligned = (bit_offset_ % 8) == 0;
    return is_aligned;
}

void bitstream_reader::align() {
    if (!is_aligned()) {
        bit_offset_ = (bit_offset_ / 8) * 8;
    }
}

bool bitstream_reader::can_read_bytes(size_t count) const {
    size_t requested_byte_index = byte_offset() + count;
    bool within_bounds = requested_byte_index <= buffer.size();
    return within_bounds;
}

uint64_t bitstream_reader::read_bytes(unsigned byte_count) {
    assert(byte_count <= sizeof(uint64_t));
    assert(is_aligned());

    unsigned bytes_read = 0;
    uint64_t result = 0;
    while (bytes_read < byte_count) {
        size_t byte_value = std::to_integer<size_t>(get_current_byte());
        bit_offset_ += CHAR_BIT;
        bytes_read += 1;
        unsigned left_shift = (byte_count - bytes_read) * CHAR_BIT;
        uint64_t value_to_add = byte_value << left_shift;
        result += value_to_add;
    }

    return result;
}

uint64_t bitstream_reader::read_bits(unsigned bit_count) {
    assert(bit_count <= (sizeof(uint64_t) * CHAR_BIT));

    unsigned bits_read = 0;
    uint64_t result = 0;
    while (bits_read < bit_count) {
        unsigned remaining_bit_count = bit_count - bits_read;
        unsigned offset_in_byte = bit_offset_ % CHAR_BIT;
        unsigned remaining_bit_count_in_byte = CHAR_BIT - offset_in_byte;
        unsigned bit_count_to_read = std::min<unsigned>(remaining_bit_count, remaining_bit_count_in_byte);
        unsigned right_shift = CHAR_BIT - bit_count_to_read;
        unsigned left_shift = right_shift - offset_in_byte;

        uint8_t right_shifted = UCHAR_MAX >> right_shift;
        uint8_t left_shifted = right_shifted << left_shift;
        uint8_t byte_value = std::to_integer<uint8_t>(get_current_byte());
        uint8_t masked_unshifted_byte = byte_value & left_shifted;
        uint8_t byte = masked_unshifted_byte >> left_shift;

        bits_read += bit_count_to_read;
        bit_offset_ += bit_count_to_read;
        unsigned result_shift = bit_count - bits_read;
        uint64_t value_to_add = (uint64_t)byte << result_shift;
        result += value_to_add;
    }

    return result;
}

size_t bitstream_reader::find_byte_sequence(std::byte byte_sequence...) const {
    bitstream_reader inner_reader = *this;

    while (inner_reader.can_read_bytes(lib::pack_size<decltype(byte_sequence)>)) {
        size_t start_byte_offset = inner_reader.byte_offset();

        bool all_match = true;
        for (std::byte requested_byte : { byte_sequence }) {
            uint8_t actual_byte = static_cast<uint8_t>(inner_reader.read_bytes(1));
            if (std::to_integer<uint8_t>(requested_byte) != actual_byte) {
                all_match = false;
                break;
            }

            if (all_match) {
                return start_byte_offset;
            }
        }
    }

    return buffer.size();
}

uint64_t bitstream_reader::read_exponential_golomb() {
    unsigned zero_bit_count = get_zero_bit_count();
    uint64_t result = 1llu << zero_bit_count;
    if (zero_bit_count > 0) {
        unsigned left_shift = zero_bit_count - 1;

        while (left_shift > 0) {
            uint64_t bit = read_bits(1);
            uint64_t shifted_bit = bit << left_shift;
            left_shift -= 1;
            result += shifted_bit;
        }
    }

    return result;
}

int64_t bitstream_reader::read_signed_exponential_golomb() {
    uint64_t unsigned_result = read_exponential_golomb();
    if ((unsigned_result % 2) == 0) {
        int64_t result = -(int64_t)(unsigned_result / 2);
        return result;
    } else {
        int64_t result = (unsigned_result + 1) / 2;
        return result;
    }
}

void bitstream_reader::discard(unsigned bit_count) {
    bit_offset_ += bit_count;
}

size_t bitstream_reader::bit_offset() const {
    return bit_offset_;
}

size_t bitstream_reader::byte_offset() const {
    return bit_offset_ / 8;
}

void bitstream_reader::set_byte_offset(size_t new_byte_offset) {
    size_t new_bit_offset = new_byte_offset * CHAR_BIT;
    bit_offset_ = new_bit_offset;
}

bool bitstream_reader::finished() const {
    assert(byte_offset() <= buffer.size());
    return byte_offset() == buffer.size();
}

writer::writer(std::span<std::byte> buffer) :
    buffer(buffer),
    head(buffer.begin()) {}

void writer::put(const void *data, size_t byte_count) {
    if (!can_put(byte_count)) {
        throw std::runtime_error(std::format("Writer::put: Can't put {} bytes in buffer with {} bytes remaining", byte_count, remaining()));
    }

    std::memcpy(head.operator->(), data, byte_count);
    head += byte_count;
}

size_t writer::remaining() const {
    size_t bytes_remaining = buffer.end() - head;
    return bytes_remaining;
}

bool writer::can_put(size_t byte_count) const {
    size_t bytes_remaining = remaining();
    bool valid = bytes_remaining >= byte_count;
    return valid;
}

size_t writer::position() const {
    return head - buffer.begin();
}

reader::reader(std::span<const std::byte> buffer) :
    buffer(buffer),
    head(buffer.begin()) {}

void reader::advance(size_t byte_count) {
    head += byte_count;
}

size_t reader::position() const {
    return head - buffer.begin();
}

size_t reader::remaining() const {
    return std::distance(head, buffer.end());
}

std::span<const std::byte> reader::remaining_span() const {
    std::span<const std::byte> remaining_span = { head, buffer.end() };
    return remaining_span;
}

reader::operator bool() const {
    assert(head <= buffer.end());
    return head < buffer.end();
}

void reader::set_position(size_t offset) {
    auto new_head = std::next(buffer.begin(), offset);
    assert(new_head >= buffer.begin());
    assert(new_head <= buffer.end());
    head = new_head;
}

std::string reader::read_utf16be_string(size_t size) {
    assert((size % sizeof(wchar_t)) == 0);

    auto new_head = offset_head(size);

    size_t count = size / sizeof(wchar_t);

    std::wstring utf16;
    utf16.resize(count);
    std::span<const uint16_t> span{ reinterpret_cast<const uint16_t *>(head.operator->()), count };
    for (size_t i = 0; i < count; i++) {
#if defined(_MSC_VER)
        utf16[i] = std::byteswap(span[i]);
#else
        utf16[i] = bswap_16(static_cast<uint16_t>(span[i]));
#endif
    }

    std::string utf8 = utf::convert(utf16);
    head = new_head;
    return utf8;
}

std::span<const std::byte> reader::get_span() const {
    return buffer;
}

[[nodiscard]] std::span<const std::byte>::iterator reader::offset_head(ptrdiff_t offset) {
    auto new_head = std::next(head, offset);
    assert(new_head >= buffer.begin());
    assert(new_head <= buffer.end());
    return new_head;
}

}