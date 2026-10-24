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

    [[nodiscard]] std::span<const std::byte>::iterator offset_head(ptrdiff_t offset) {
        auto new_head = std::next(head, offset);
        assert(new_head >= buffer.begin());
        assert(new_head <= buffer.end());
        return new_head;
    }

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

    operator bool() const {
        assert(head <= buffer.end());
        return head < buffer.end();
    }

    // otf::Reader aliases

    void set_offset(size_t offset) {
        auto new_head = std::next(buffer.begin(), offset);
        assert(new_head >= buffer.begin());
        assert(new_head <= buffer.end());
        head = new_head;
    }

    size_t offset() const {
        return position();
    }

    std::string read_utf16be_string(size_t size) {
        assert((size % sizeof(wchar_t)) == 0);

        auto new_head = offset_head(size);

        size_t count = size / sizeof(wchar_t);

        std::wstring utf16;
        utf16.resize(count);
        std::span<const uint16_t> span{ reinterpret_cast<const uint16_t *>(head.operator->()), count };
        for (size_t i = 0; i < count; i++) {
            utf16[i] = std::byteswap(span[i]);
        }

        std::string utf8 = utf::convert(utf16);
        head = new_head;
        return utf8;
    }

    std::span<const std::byte> get_span() const {
        return buffer;
    }

    template <typename T>
        requires(sizeof(T) > 3)
    T read_3() {
        auto new_head = offset_head(3);
        uint32_t value;
        std::memcpy(&value, head->operator(), sizeof(uint32_t));
        T adjusted_value = static_cast<T>(value & 0x00FF'0000);
        head = new_head;
        return adjusted_value;
    }

    template <typename T>
        requires(sizeof(T) > 3)
    T read_3_bs() {
        auto new_head = offset_head(3);
        uint32_t value;
        std::memcpy(&value, head.operator->(), sizeof(uint32_t));
        T adjusted_value = (T)(((value & 0x00FF'0000) >> 16) | (value & 0x0000'FF00) | ((value & 0x0000'00FF) << 16));
        head = new_head;
        return adjusted_value;
    }

    template <typename T>
    T read() {
        auto new_head = offset_head(sizeof(T));
        T value;
        std::memcpy(&value, head.operator->(), sizeof(T));
        head = new_head;
        return value;
    }

    template <typename T>
    T read_bs() {
        T value = std::byteswap(read<T>());
        return value;
    }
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