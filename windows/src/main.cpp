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
        otf::Font_Resource resource{ std::move(segoe_ui) };
        std::vector<uint32_t> code_points = utf::code_points("Hello, World!"sv);
        otf::Map<uint32_t, uint32_t> code_point_to_glyph_index;
        for (uint32_t code_point : code_points) {
            code_point_to_glyph_index[code_point] = resource.font.get_glyph_index(code_point);
        }
        for (auto [code_point, glyph_index] : code_point_to_glyph_index) {
            std::println("Rasterising glyph index {} for code point {}", glyph_index, code_point);
            std::ignore = otf::rasterise_glyph(resource, 10, 96, glyph_index);
        }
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