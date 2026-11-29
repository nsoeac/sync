#pragma once

namespace lib {

#if defined(_DEBUG)
inline constexpr bool DEBUG = true;
#else
inline constexpr bool DEBUG = false;
#endif

template <size_t N>
concept even = std::has_single_bit(N);

template <typename T>
std::span<const std::byte> wrap(const T &object) {
    std::span<const std::byte> span{ reinterpret_cast<const std::byte *>(&object), sizeof(object) };
    return span;
}

template <typename T>
std::span<std::byte> writable_wrap(T &object) {
    std::span<std::byte> span{ reinterpret_cast<std::byte *>(&object), sizeof(object) };
    return span;
}

}

template <typename Range, typename Value_Type, typename Projection>
auto binary_find(Range &range, const Value_Type &value, Projection projection) -> std::ranges::iterator_t<Range> {
    auto it = std::ranges::lower_bound(range, value, {}, projection);

    if (it != range.end() && (std::invoke(projection, *it) == value)) {
        return it;
    } else {
        return range.end();
    }
}

template <typename Range, typename Value_Type>
auto binary_find(Range &range, const Value_Type &value) -> std::ranges::iterator_t<Range> {
    auto it = std::ranges::lower_bound(range, value);

    if (it != range.end() && (*it == value)) {
        return it;
    } else {
        return range.end();
    }
}