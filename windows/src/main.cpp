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

template <typename K, typename... Ts>
struct variant_map {
    template <typename T>
    void set(const K &key, T &&object) {
        static constexpr size_t type_index = lib::pack_index<T, Ts...>;
        type_indices[key] = type_index;
        std::map<K, T> &map = std::get<type_index>(maps);
        map.emplace(key, std::forward<T>(object));
    }

    auto get(const K &key, auto overloads) -> decltype(auto) {
        if constexpr (type_count == 1) {
            return overloads(std::get<0>(maps)[key]);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_at), decltype(overloads), type_count>(maps, key, type_index);
        }
    }

    template <typename T>
    T &get(const K &key) {
        auto overloads = Overloads{
            [](T &value) -> T & { return value; },
            [](auto &) -> T & { throw std::runtime_error("Incorrect type or missing value"); }
        };

        if constexpr (type_count == 1) {
            return overloads(std::get<0>(maps)[key]);
        } else {
            const size_t type_index = type_indices[key];
            return lib::dispatch<decltype(do_at), decltype(overloads), type_count>(maps, key, type_index);
        }
    }

    void erase(const K &key) {
        static constexpr auto do_erase = []<size_t I>(auto &tuple, const K &key) {
            auto &map = std::get<I>(tuple);
            map.erase(key);
        };

        if constexpr (type_count == 1) {
            do_erase<0>(maps, key);
        } else {
            const size_t type_index = type_indices[key];
            lib::dispatch<decltype(do_erase), type_count>(maps, key, type_index);
        }
    }
private:
    std::map<K, size_t> type_indices;
    std::tuple<std::map<K, Ts>...> maps;
    static constexpr size_t type_count = lib::pack_size<Ts...>;

    static constexpr auto do_at = []<size_t I>(auto &tuple, const K &key) -> auto & {
        auto &map = std::get<I>(tuple);
        return map.at(key);
    };
};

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

    variant_map<size_t, int, float, std::string> test_chamber;
    test_chamber.set(5, std::string("hello"));
    test_chamber.set(6, std::string("bye"));
    test_chamber.set(7, 8.0f);
    test_chamber.set(8, 9.0f);

    test_chamber.get(7, overloads);
    test_chamber.get(5, overloads);
    test_chamber.get(6, overloads);

    float &my_float = test_chamber.get(7, Overloads{ [](float &value) -> float & { return value; }, [](auto &) -> float & { throw std::runtime_error("No value"); } });
    std::string &my_string = test_chamber.get<std::string>(5);
    test_chamber.erase(6);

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