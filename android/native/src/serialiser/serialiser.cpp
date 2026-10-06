#include "serialiser.hpp"

Serialisation_State::Serialisation_State(std::span<std::byte> span) : span(span) {}

size_t Serialisation_State::copy(const std::byte *copy_src, size_t copy_src_remaining) {
    assert(!complete());
    size_t span_remaining = span.size() - bytes_written;
    size_t count = std::min(copy_src_remaining, span_remaining);
    std::byte *copy_dst = span.data() + bytes_written;
    std::memcpy(copy_dst, copy_src, count);
    bytes_written += count;
    return count;
}

bool Serialisation_State::complete() const {
    assert(bytes_written <= span.size());
    return bytes_written == span.size();
}

Deserialisation_State::Deserialisation_State(std::span<std::byte> span) : span(span) {}

size_t Deserialisation_State::copy(std::byte *copy_dst, size_t copy_dst_remaining) {
    assert(!complete());
    size_t span_remaining = span.size() - bytes_read;
    size_t count = std::min(copy_dst_remaining, span_remaining);
    const std::byte *copy_src = span.data() + bytes_read;
    std::memcpy(copy_dst, copy_src, count);
    bytes_read += count;
    return count;
}

bool Deserialisation_State::complete() const {
    assert(bytes_read <= span.size());
    return bytes_read == span.size();
}

String_Serialiser::String_Serialiser(std::string_view string_view) : size(string_view.size()), view(string_view) {}

void String_Serialiser::write(Serialisation_State &state) {
    assert(!complete());

    if (!size.complete()) {
        size.write(state);
        if (!size.complete()) {
            return;
        }
    }

    const std::byte *copy_src = reinterpret_cast<const std::byte *>(view.data()) + bytes_written;
    size_t remaining = view.size() - bytes_written;
    size_t count = state.copy(copy_src, remaining);
    bytes_written += count;
}

bool String_Serialiser::complete() const {
    assert(bytes_written <= view.size());

    if (!size.complete()) {
        return false;
    }

    return bytes_written == view.size();
}

void String_Deserialiser::read(Deserialisation_State &state) {
    assert(!complete());

    if (!size.complete()) {
        size.read(state);
        if (size.complete()) {
            string.resize(size.value);
        } else {
            return;
        }
    }

    std::byte *copy_dst = reinterpret_cast<std::byte *>(string.data()) + bytes_read;
    size_t remaining = size.value - bytes_read;
    size_t count = state.copy(copy_dst, remaining);
    bytes_read += count;
}

bool String_Deserialiser::complete() const {
    assert(bytes_read <= size.value);
    return bytes_read == size.value;
}