#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

template <typename... Ts>
struct type_list;

template <typename T>
struct type_list<T> {
    using type = T;
    static constexpr bool has_rest = false;
};

template <typename T, typename... Ts>
struct type_list<T, Ts...> {
    using type = T;
    using rest = type_list<Ts...>;
    static constexpr bool has_rest = true;
};

template <typename T, typename Type_List, size_t N = 0>
constexpr size_t get_pack_index() {
    if constexpr (std::same_as<T, typename Type_List::type>) {
        return N;
    } else {
        static_assert(Type_List::has_rest); // If this is not true, then the type is not in this type list.
        return get_pack_index<T, typename Type_List::rest, N + 1>();
    }
}

template <typename... Ts>
constexpr size_t pack_size;

template <typename T>
constexpr size_t pack_size<T> = 1;

template <typename T, typename... Ts>
constexpr size_t pack_size<T, Ts...> = pack_size<Ts...> + 1;

template <typename Type_List>
struct variant_helper;

template <typename... Ts>
struct variant_helper<type_list<Ts...>> {
    using type = std::variant<Ts...>;

    template <typename T>
    static consteval bool contains_type() {
        return (std::is_same_v<std::remove_cvref_t<T>, Ts> || ...);
    }
};

namespace lib {

template <size_t N>
concept even = std::has_single_bit(N);

#if defined(_DEBUG)
inline constexpr bool DEBUG = true;
#else
inline constexpr bool DEBUG = false;
#endif

#if defined(_MSC_VER)
using handle_type = HANDLE;
#else
using handle_type = int;
#endif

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

inline constexpr size_t PACKET_SIZE = 1'384;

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

template <typename Range, typename Value_Type, typename Projection>
auto binary_find(Range &range, const Value_Type &value) -> std::ranges::iterator_t<Range> {
    auto it = std::ranges::lower_bound(range, value);

    if (it != range.end() && (*it == value)) {
        return it;
    } else {
        return range.end();
    }
}

struct Connection;