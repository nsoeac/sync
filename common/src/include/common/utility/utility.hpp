#pragma once

struct Writer {
protected:
    std::span<std::byte> buffer;
    std::span<std::byte>::iterator head;
public:
    Writer(std::span<std::byte> buffer);
    void put(const void *data, size_t byte_count);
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
    Reader(std::span<const std::byte> buffer);
    void advance(size_t byte_count);
    size_t position() const;
    size_t remaining() const;
    std::span<const std::byte> remaining_span() const;
    operator bool() const;
    void set_position(size_t offset);
    std::string read_utf16be_string(size_t size);
    std::span<const std::byte> get_span() const;

    template <typename T>
        requires(sizeof(T) > 3)
    [[nodiscard]] T read_3() {
        auto new_head = offset_head(3);
        uint32_t value;
        std::memcpy(&value, head.operator->(), sizeof(uint32_t));
        T adjusted_value = static_cast<T>(value & 0x00FF'0000);
        head = new_head;
        return adjusted_value;
    }

    template <typename T>
        requires(sizeof(T) > 3)
    [[nodiscard]] T read_3_bs() {
        auto new_head = offset_head(3);
        uint32_t value;
        std::memcpy(&value, head.operator->(), sizeof(uint32_t));
        T adjusted_value = static_cast<T>(((value & 0x00FF'0000) >> 16) | (value & 0x0000'FF00) | ((value & 0x0000'00FF) << 16));
        head = new_head;
        return adjusted_value;
    }

    template <typename T>
    void read(T *value) {
        auto new_head = offset_head(sizeof(T));
        std::memcpy(value, head.operator->(), sizeof(T));
        head = new_head;
    }

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    [[nodiscard]] T get() {
        T value;
        read(&value);
        return value;
    }

    template <typename T>
        requires(std::is_arithmetic_v<T>)
    [[nodiscard]] T get_bs() {
#if defined(__llvm__)
        if constexpr (sizeof(T) == 1) {
            return get<T>();
        } else if constexpr (sizeof(T) == 2) {
            return static_cast<T>(bswap_16(static_cast<uint16_t>(get<T>())));
        } else if constexpr (sizeof(T) == 4) {
            return static_cast<T>(bswap_32(static_cast<uint32_t>(get<T>())));
        } else {
            static_assert(sizeof(T) == 8);
            return static_cast<T>(bswap_64(static_cast<uint64_t>(get<T>())));
        }
#else
        return std::byteswap(get<T>());
#endif
    }

    template <typename... Types>
    void ensure_can_read(size_t byte_count, const std::format_string<Types...> &failure_format_string, Types &&...format_arguments) const {
        if (remaining() < byte_count) {
            std::string format = std::format(failure_format_string, std::forward<Types>(format_arguments)...);
            throw std::runtime_error(format);
        }
    }
private:
    std::span<const std::byte> buffer;
    std::span<const std::byte>::iterator head;
    [[nodiscard]] std::span<const std::byte>::iterator offset_head(ptrdiff_t offset);
};

template <typename T>
void add_flag_string_and_unset(T &flags, std::string &string, T flag, std::string_view flag_text) {
    if (flags & flag) {
        if (string.empty()) {
            string += flag_text;
        } else {
            string += std::format(", {}", flag_text);
        }
        flags = static_cast<T>(flags & ~flag);
    }
}

template <typename... Ts>
struct Overloads : Ts... {
    using Ts::operator()...;
};