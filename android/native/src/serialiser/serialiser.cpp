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

template <Arithmetic_Not_Bool T>
Arithmetic_Serialiser<T>::Arithmetic_Serialiser(T value) : value(value) {}

template <Arithmetic_Not_Bool T>
void Arithmetic_Serialiser<T>::write(Serialisation_State &state) {
    assert(!complete());
    const std::byte *copy_src = reinterpret_cast<std::byte *>(&value) + bytes_written;
    size_t remaining = sizeof(T) - bytes_written;
    size_t count = state.copy(copy_src, remaining);
    bytes_written += count;
}

template <Arithmetic_Not_Bool T>
bool Arithmetic_Serialiser<T>::complete() const {
    assert(bytes_written <= sizeof(T));
    return bytes_written == sizeof(T);
}

static_assert(Serialiser<Arithmetic_Serialiser<uint64_t>>);

String_Serialiser::String_Serialiser(std::string_view string_view) : view(string_view), size_serialiser(string_view.size()) {}

void String_Serialiser::write(Serialisation_State &state) {
    assert(!complete());

    if (!size_serialiser.complete()) {
        size_serialiser.write(state);
        if (!size_serialiser.complete()) {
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

    if (!size_serialiser.complete()) {
        return false;
    }
    
    return bytes_written == view.size();
}

static_assert(Serialiser<String_Serialiser>);