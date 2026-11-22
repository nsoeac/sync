#pragma once

namespace lib {

template <typename T, size_t S>
struct buffer {
    constexpr const T *data() const noexcept { return reinterpret_cast<const T *>(buffer_); }
    constexpr T *data() noexcept { return reinterpret_cast<T *>(buffer_); }

    constexpr T *begin() noexcept { return data(); }
    constexpr const T *cbegin() const noexcept { return data(); }
    constexpr const T *begin() const noexcept { return cbegin(); }

    constexpr T *end() noexcept { return data() + S; }
    constexpr const T *cend() const noexcept { return data() + S; }
    constexpr const T *end() const noexcept { return cend(); }

    constexpr T *rbegin() noexcept { return data() + S - 1; }
    constexpr const T *crbegin() const noexcept { return data() + S - 1; }
    constexpr const T *rbegin() const noexcept { return crbegin(); }

    constexpr T *rend() noexcept { return data() - 1; }
    constexpr const T *crend() const noexcept { return data() - 1; }
    constexpr const T *rend() const noexcept { return crend(); }

    static constexpr size_t size() noexcept { return S; }
    static constexpr size_t size_bytes() noexcept { return sizeof(T) * S; }
protected:
    alignas(T) std::byte buffer_[sizeof(T) * S];
};

}