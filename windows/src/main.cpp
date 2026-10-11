#include "fixed_point.hpp"

#include "application.hpp"

#include "lib/lib.hpp"

constexpr bool print_debug_strings = false;

int main(int argc, char *argv[]) {
    Fixed_Point one_and_a_half = Fixed_Point{ 3 } / 2;
    Fixed_Point one_and_a_half_again = Fixed_Point{ 3 } / Fixed_Point{ 2 };
    Fixed_Point should_be_three = one_and_a_half * Fixed_Point{ 2 };
    Fixed_Point should_be_three_again = one_and_a_half * 2;
    Fixed_Point negative_one_and_three_quarters = Fixed_Point{ -7 } / 4;
    Fixed_Point should_be_neg_5_and_quarter = negative_one_and_three_quarters * should_be_three;
    Fixed_Point should_be_seven = negative_one_and_three_quarters / (Fixed_Point{ -1 } / 4);
    Fixed_Point should_be_third = Fixed_Point{ 1 } / 3;
    Fixed_Point should_be_one = should_be_third * 3;

    std::println("Should be 1.5: {}", one_and_a_half.to_float());
    std::println("Should be 1.5: {}", one_and_a_half_again.to_float());
    std::println("Should be 3: {}", should_be_three.to_float());
    std::println("Should be 3: {}", should_be_three_again.to_float());
    std::println("Should be -1.75: {}", negative_one_and_three_quarters.to_float());
    std::println("Should be -5.25: {}", should_be_neg_5_and_quarter.to_float());
    std::println("Should be 7: {}", should_be_seven.to_float());
    std::println("Should be 1 / 3: {}", should_be_third.to_float());
    std::println("Should be 1: {}", should_be_one.to_float());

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