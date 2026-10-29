#pragma once

namespace lib {

namespace logging {

#if defined(_MSC_VER)
template <typename... Types>
void format_and_print(std::string_view preamble, std::string_view postamble, const std::format_string<Types...> format_string, Types &&...arguments) {
    std::format_to(std::ostreambuf_iterator<char>(std::cout), "{}", preamble);
    std::format_to(std::ostreambuf_iterator<char>(std::cout), format_string, std::forward<Types>(arguments)...);
    std::format_to(std::ostreambuf_iterator<char>(std::cout), "{}\n", postamble);
}
#else
void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);
#endif

}

}

#if defined(_MSC_VER)
template <typename... Types>
void print_error(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("\x1B[31m", "\x1B[m", format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_warn(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("\x1B[33m", "\x1B[m", format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_info(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("\x1B[32m", "\x1B[m", format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_debug(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("\x1B[34m", "\x1B[m", format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_verbose(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("", "", format_string, std::forward<Types>(arguments)...);
}
#else
template <typename... Types>
void print_error(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::print_error(std::format(format_string, std::forward<Types>(arguments)...));
}

template <typename... Types>
void print_warn(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::print_warn(std::format(format_string, std::forward<Types>(arguments)...));
}

template <typename... Types>
void print_info(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::print_info(std::format(format_string, std::forward<Types>(arguments)...));
}

template <typename... Types>
void print_debug(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::print_debug(std::format(format_string, std::forward<Types>(arguments)...));
}

template <typename... Types>
void print_verbose(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::print_verbose(std::format(format_string, std::forward<Types>(arguments)...));
}
#endif