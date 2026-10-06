#pragma once

template <typename T>
concept Arithmetic_Not_Bool = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

struct Serialisation_State {
    size_t bytes_written = 0;
    std::span<std::byte> span;
    Serialisation_State(std::span<std::byte> span);
    size_t copy(const std::byte *copy_src, size_t copy_src_remaining);
    bool complete() const;
};

struct Deserialisation_State {
    size_t bytes_read = 0;
    std::span<std::byte> span;
    Deserialisation_State(std::span<std::byte> span);
    size_t copy(std::byte *copy_dst, size_t copy_dst_remaining);
    bool complete() const;
};

template <Arithmetic_Not_Bool T>
struct Arithmetic_Serialiser {
    size_t bytes_written = 0;
    T value;

    Arithmetic_Serialiser(T value) : value(value) {}

    void write(Serialisation_State &state) {
        assert(!complete());
        const std::byte *copy_src = reinterpret_cast<std::byte *>(&value) + bytes_written;
        size_t remaining = sizeof(T) - bytes_written;
        size_t count = state.copy(copy_src, remaining);
        bytes_written += count;
    }

    bool complete() const {
        assert(bytes_written <= sizeof(T));
        return bytes_written == sizeof(T);
    }
};

template <Arithmetic_Not_Bool T>
struct Arithmetic_Deserialiser {
    size_t bytes_read = 0;
    T value = 0;

    void read(Deserialisation_State &state) {
        assert(!complete());
        std::byte *copy_dst = reinterpret_cast<std::byte *>(&value) + bytes_read;
        size_t remaining = sizeof(T) - bytes_read;
        size_t count = state.copy(copy_dst, remaining);
        bytes_read += count;
    }

    bool complete() const {
        assert(bytes_read <= sizeof(T));
        return bytes_read == sizeof(T);
    }
};

struct String_Serialiser {
    Arithmetic_Serialiser<size_t> size;
    size_t bytes_written = 0;
    std::string_view view;
    String_Serialiser(std::string_view string_view);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct String_Deserialiser {
    Arithmetic_Deserialiser<size_t> size;
    size_t bytes_read = 0;
    std::string string;

    void read(Deserialisation_State &state);
    bool complete() const;
};