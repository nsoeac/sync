#include "log.hpp"

#include <print>

namespace lib {

namespace logging {

void print(std::string_view string) {
    std::print("{}", string);
}

}

}

void print_error(std::string_view string) {
    std::println("\x1B[31m{}\x1B[m", string);
}

void print_warn(std::string_view string) {
    std::println("\x1B[33m{}\x1B[m", string);
}

void print_info(std::string_view string) {
    std::println("\x1B[32m{}\x1B[m", string);
}

void print_debug(std::string_view string) {
    std::println("\x1B[34m{}\x1B[m", string);
}

void print_verbose(std::string_view string) {
    std::println("{}", string);
}