#include "application/application.hpp"

#include "lib/lib.hpp"

#include <common/meta.hpp>

static void init_libraries() {
    constexpr bool PRINT_DEBUG_STRINGS = false;

    {
        if (PRINT_DEBUG_STRINGS) {
            std::println("Initialising COM");
        }

        w32::hresult(CoInitialize(NULL));
    }

    {
        if (PRINT_DEBUG_STRINGS) {
            std::println("Initialising WSA");
        }

        WSADATA wsa_data = {};
        if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
            w32::error_wsa("WSAStartup");
        }
    }
}

static Config read_config(std::string_view config_path) {
    std::vector<std::byte> buffer = read_file(config_path);
    std::span<const char> buffer_span{ reinterpret_cast<char *>(buffer.data()), buffer.size() };
    return parse_config(buffer_span);
}

template <template <typename, typename> typename M, typename K, typename V, typename... Vs>
struct map_composition {
    M<K, V> item;
    map_composition<M, K, Vs...> rest;

    auto lookup_and_do(size_t type_index, size_t lookup, auto overloads) {
        if (type_index == 0) {
            return overloads(item[lookup]);
        } else {
            return rest.lookup_and_do(type_index - 1, lookup, overloads);
        }
    }
};

template <template <typename, typename> typename M, typename K, typename V>
struct map_composition<M, K, V> {
    M<K, V> item;

    auto lookup_and_do(size_t type_index, size_t lookup, auto overloads) {
        if (type_index == 0) {
            return overloads(item[lookup]);
        } else {
            throw std::runtime_error("Invalid lookup");
        }
    }
};

template <typename... Ts>
struct Map_Composition_Storage {
    using types = lib::pack<Ts...>;

    std::map<size_t, size_t> index_to_type_index;
    map_composition<std::map, size_t, Ts...> map_composition;

    template <size_t N>
    auto &get_map_composition(auto &current_map_composition) {
        if constexpr (N > 0) {
            return get_map_composition<N - 1>(current_map_composition.rest);
        } else {
            return current_map_composition;
        }
    }

    template <typename T, typename T_>
    void emplace_object_in_map(size_t index, T_ &&object) {
        assert(!index_to_type_index.contains(index)); // We shouldn't ever need to replace values.
        // First find the index of the type we want to add.
        static constexpr size_t type_index = lib::pack_index<T, Ts...>;
        // Then find the relevant map.
        auto &current_map_composition = get_map_composition<type_index>(map_composition);
        current_map_composition.item[index] = std::forward<T_>(object);
        index_to_type_index[index] = type_index;
    }

    auto lookup(size_t index, auto overloads) {
        if (!index_to_type_index.contains(index)) {
            throw std::runtime_error("Invalid index");
        }
        size_t type_index = index_to_type_index[index];
        return map_composition.lookup_and_do(type_index, index, overloads);
    }
};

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

template <typename... Ts>
struct Test_Chamber;

// F takes value as a template argument and maps object to N types.
// G maps N types back to one type.
template <typename F, typename G, size_t N>
auto do_lookup(auto &object, size_t value, auto &argument);

template <typename... Ts>
struct Test_Chamber {
    using types = lib::pack<Ts...>;

    std::map<size_t, size_t> index_to_type_index;
    std::tuple<std::map<size_t, Ts>...> maps;
    static constexpr size_t template_pack_size = lib::pack_size<Ts...>;

    template <typename T>
    void add(size_t index, T object) {
        static constexpr size_t type_index = lib::pack_index<T, Ts...>;
        index_to_type_index[index] = type_index;
        std::map<size_t, T> &map = std::get<type_index>(maps);
        map[index] = object;
    }

    auto lookup(size_t index, auto overloads) {
        auto use_std_get = []<size_t I>(auto &tuple, size_t index) -> auto & {
            auto &map = std::get<I>(tuple);
            return map[index];
        };

        if constexpr (template_pack_size == 1) {
            return overloads(std::get<0>(maps)[index]);
        } else {
            size_t type_index = index_to_type_index[index];

            return do_lookup<decltype(use_std_get), decltype(overloads), template_pack_size>(maps, type_index, index);
        }
    }
};

// F takes value as a template argument and maps object to N types.
// G maps N types back to one type.
template <typename F, typename G, size_t N>
auto do_lookup(auto &object, size_t type_index, auto &argument) {
    auto f = F{};
    auto g = G{};

#define TEST_CHAMBER_DO_LOOKUP_CASE_STAMPER(index)                    \
    case index: {                                                     \
        if constexpr (index < N) {                                    \
            return g(f.template operator()<index>(object, argument)); \
        }                                                             \
    }

    switch (type_index) {
        STAMP_256(0, TEST_CHAMBER_DO_LOOKUP_CASE_STAMPER);
    }
#undef TEST_CHAMBER_DO_LOOKUP_CASE_STAMPER
}

#define CASE_STAMP(index) \
    case index: std::println("{}", ##index); break;

int main(int argc, char *argv[]) {
    auto overloads = Overloads{
        [](float &a_float) {
            std::println("Looked up a float: {}", a_float);
        },
        [](int &an_int) {
            std::println("Looked up an int: {}", an_int);
        },
        [](std::string &a_string) {
            std::println("Looked up a string: {}", a_string);
        }
    };

    Test_Chamber<int, float, std::string> test_chamber;
    test_chamber.add(5, std::string("hello"));
    test_chamber.add(6, std::string("bye"));
    test_chamber.add(7, 8.0f);
    test_chamber.add(8, 9.0f);

    test_chamber.lookup(7, overloads);
    test_chamber.lookup(5, overloads);
    test_chamber.lookup(6, overloads);

    Map_Composition_Storage<int, float, std::string> composition_storage;
    composition_storage.emplace_object_in_map<float>(5, 5.0f);
    composition_storage.emplace_object_in_map<float>(10, 20.0f);
    composition_storage.emplace_object_in_map<int>(static_cast<size_t>(INT_MAX) + 30, 30);
    composition_storage.emplace_object_in_map<int>(static_cast<size_t>(INT_MAX) + 40, 40);
    composition_storage.emplace_object_in_map<std::string>(30, std::string("hello"));
    composition_storage.emplace_object_in_map<std::string>(40, std::string("bye"));

    composition_storage.lookup(5, overloads);
    composition_storage.lookup(30, overloads);

    assert(argc == 2);

    init_libraries();

    Config config = read_config(argv[1]);

    {
        Wrapper app(config);
    }

    std::println("Calling WSACleanup");
    if (WSACleanup() == SOCKET_ERROR) {
        w32::error_wsa("WSACleanup");
    }

    CoUninitialize();
}