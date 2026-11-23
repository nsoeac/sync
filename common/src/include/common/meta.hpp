#pragma once

namespace lib {

template <typename... Ts>
struct pack;

template <typename T>
struct pack<T> {
    using type = T;
    static constexpr bool has_rest = false;
};

template <typename T, typename... Ts>
struct pack<T, Ts...> {
    using type = T;
    using rest = pack<Ts...>;
    static constexpr bool has_rest = true;
};

namespace detail {

template <typename T, typename Pack, size_t N = 0>
consteval size_t get_pack_index() {
    if constexpr (std::same_as<T, typename Pack::type>) {
        return N;
    } else if constexpr (Pack::has_rest) {
        return get_pack_index<T, typename Pack::rest, N + 1>();
    } else {
        static_assert(false, "Type not in pack");
    }
}

}

template <typename T, typename... Ts>
constexpr size_t pack_index = detail::get_pack_index<T, pack<Ts...>>();

template <typename... Ts>
constexpr size_t pack_size;

template <typename T>
constexpr size_t pack_size<T> = 1;

template <typename T, typename... Ts>
constexpr size_t pack_size<T, Ts...> = pack_size<Ts...> + 1;

template <typename T>
struct variant_helper;

template <typename... Ts>
struct variant_helper<pack<Ts...>> {
    using type = std::variant<Ts...>;

    template <typename T>
    static consteval bool contains() {
        return (std::is_same_v<std::remove_cvref_t<T>, Ts> || ...);
    }
};

}