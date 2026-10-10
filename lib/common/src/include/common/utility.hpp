#pragma once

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

template <typename T>
void add_flag_string_and_unset(T& flags, std::string& string, T flag, std::string_view flag_text) {
    if (flags & flag) {
        if (string.empty()) {
            string += flag_text;
        } else {
            string += std::format(", {}", flag_text);
        }
        flags = static_cast<T>(flags & ~flag);
    }
}