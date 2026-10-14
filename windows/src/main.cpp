#include "application.hpp"

#include "font.hpp"

#include "lib/lib.hpp"

void init_libraries() {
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

int main(int argc, char *argv[]) {
    assert(argc == 2);

    init_libraries();

    auto variant = otf::parse_system_font("segoeui.ttf");
    if (std::holds_alternative<otf::Font>(variant)) {
        otf::Font &segoe_ui = std::get<otf::Font>(variant);
    } else {
        throw std::runtime_error("Unexpected variant");
    }

    Config config = read_config(argv[1]);

    Wrapper app(config);

    std::println("Calling WSACleanup");
    if (WSACleanup() == SOCKET_ERROR) {
        w32::error_wsa("WSACleanup");
    }

    CoUninitialize();
}