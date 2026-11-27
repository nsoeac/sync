#include "application/application.hpp"

#include "lib/lib.hpp"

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
            w32::wsa_error("WSAStartup");
        }
    }
}

static Config read_config(std::string_view config_path) {
    std::vector<std::byte> buffer = read_file(config_path);
    std::span<const char> buffer_span{ reinterpret_cast<char *>(buffer.data()), buffer.size() };
    return parse_config(buffer_span);
}

int main(int argc, char *argv[]) {
    assert(argc == 2);

    init_libraries();

    Config config = read_config(argv[1]);

    {
        Application app{ config };
    }

    std::println("Calling WSACleanup");
    if (WSACleanup() == SOCKET_ERROR) {
        w32::wsa_error("WSACleanup");
    }

    CoUninitialize();
}