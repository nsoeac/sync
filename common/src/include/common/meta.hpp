#pragma once

#define STAMP_2(index, stamper) \
    stamper(index);             \
    stamper(index + 1)

#define STAMP_4(index, stamper) \
    STAMP_2(index, stamper)     \
    STAMP_2(index + 2, stamper)

#define STAMP_8(index, stamper) \
    STAMP_4(index, stamper)     \
    STAMP_4(index + 4, stamper)

#define STAMP_16(index, stamper) \
    STAMP_8(index, stamper)      \
    STAMP_8(index + 8, stamper)

#define STAMP_32(index, stamper) \
    STAMP_16(index, stamper)     \
    STAMP_16(index + 16, stamper)

#define STAMP_64(index, stamper) \
    STAMP_32(index, stamper)     \
    STAMP_32(index + 32, stamper)

#define STAMP_128(index, stamper) \
    STAMP_64(index, stamper)      \
    STAMP_64(index + 64, stamper)

#define STAMP_256(index, stamper) \
    STAMP_128(index, stamper)     \
    STAMP_128(index + 128, stamper)

namespace lib {

template <typename... Ts>
struct overloads : Ts... {
    using Ts::operator()...;
};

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
constexpr size_t pack_size = 0;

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

template <typename F, typename G, size_t N>
auto dispatch(auto &object, auto &argument, size_t n) -> decltype(auto) {
#define DISPATCH_STAMPER(index)                                       \
    case index: {                                                     \
        if constexpr (index < N) {                                    \
            return g(f.template operator()<index>(object, argument)); \
        }                                                             \
    }

    auto f = F{};
    auto g = G{};

    // TODO: Conditionally reduce number of cases stamped.

    switch (n) {
        STAMP_256(0, DISPATCH_STAMPER);
    }

    // TODO: This silences 'not all control paths return a value' more safely than disabling.
    // There's probably a better way of handling this.
    throw std::runtime_error("Invalid state");

#undef DISPATCH_STAMPER
}

template <typename F, size_t N>
auto dispatch(auto &object, auto &argument, size_t n, auto &&g) -> decltype(auto) {
#define DISPATCH_STAMPER(index)                                       \
    case index: {                                                     \
        if constexpr (index < N) {                                    \
            return g(f.template operator()<index>(object, argument)); \
        }                                                             \
    }

    auto f = F{};

    // TODO: Conditionally reduce number of cases stamped.

    switch (n) {
        STAMP_256(0, DISPATCH_STAMPER);
    }

    // TODO: This silences 'not all control paths return a value' more safely than disabling.
    // There's probably a better way of handling this.
    throw std::runtime_error("Invalid state");

#undef DISPATCH_STAMPER
}

template <typename F, size_t N>
auto dispatch(auto &object, auto &argument, size_t n) -> decltype(auto) {
#define DISPATCH_STAMPER(index)                                    \
    case index: {                                                  \
        if constexpr (index < N) {                                 \
            return f.template operator()<index>(object, argument); \
        }                                                          \
    }

    auto f = F{};

    switch (n) {
        STAMP_256(0, DISPATCH_STAMPER);
    }

    throw std::runtime_error("Invalid state");

#undef DISPATCH_STAMPER
}

}

#undef STAMP_2
#undef STAMP_4
#undef STAMP_8
#undef STAMP_16
#undef STAMP_32
#undef STAMP_64
#undef STAMP_128
#undef STAMP_256