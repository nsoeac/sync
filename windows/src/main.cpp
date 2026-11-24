#include "application/application.hpp"

#include "lib/lib.hpp"

#include <common/variant_map.hpp>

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

    lib::variant_map<size_t, int, float, std::string> map;
    map.set(5, std::string("hello"));
    map.set(6, std::string("bye"));
    map.set(7, 8.0f);
    map.set(8, 9.0f);

    map.get(7, overloads);
    map.get(5, overloads);
    map.get(6, overloads);

    float &my_float = map.get(7, Overloads{ [](float &value) -> float & { return value; }, [](auto &) -> float & { throw std::runtime_error("No value"); } });
    std::string &my_string = map.get<std::string>(5);
    map.erase(6);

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