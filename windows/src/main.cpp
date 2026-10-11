#include "application.hpp"

#include "font.hpp"

#include "lib/lib.hpp"

constexpr bool print_debug_strings = false;

int main(int argc, char *argv[]) {
    otf::parse_system_fonts();

    assert(argc == 2);

    {
        if (print_debug_strings) {
            std::println("Initialising COM");
        }

        w32::hresult(CoInitialize(NULL));
    }

    {
        if (print_debug_strings) {
            std::println("Initialising WSA");
        }

        WSADATA wsa_data = {};
        if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
            w32::error_wsa("WSAStartup");
        }
    }

    Config config = read_config(argv[1]);

    Wrapper app(config);

    std::println("Calling WSACleanup");
    if (WSACleanup() == SOCKET_ERROR) {
        w32::error_wsa("WSACleanup");
    }

    CoUninitialize();
}