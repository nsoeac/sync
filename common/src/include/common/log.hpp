#pragma once

enum class Log_Level {
    Everything,
    Verbose,
    Debug,
    Info,
    Warn,
    Error,
    Nothing,
};

namespace lib {

namespace logging {

template <size_t N>
struct fixed_string {
    constexpr fixed_string(const char (&string)[N]) {
        for (size_t i = 0; i < N; ++i) {
            buffer[i] = string[i];
        }
    }

    constexpr std::string_view view() const {
        return buffer;
    }

    char buffer[N];
};

#if defined(_MSC_VER)
void print(std::string_view string);
inline constexpr std::string_view ANSI_RED = "\x1B[31m";
inline constexpr std::string_view ANSI_YELLOW = "\x1B[33m";
inline constexpr std::string_view ANSI_GREEN = "\x1B[32m";
inline constexpr std::string_view ANSI_BLUE = "\x1B[34m";
inline constexpr std::string_view ANSI_RESET = "\x1B[m";

template <typename... Types>
std::string format(std::string_view preamble, std::string_view postamble, const std::format_string<Types...> format_string, Types &&...arguments) {
    std::string string;
    string.resize(
        std::formatted_size("{}", preamble)
        + std::formatted_size(format_string, std::forward<Types>(arguments)...)
        + std::formatted_size("{}\n", postamble));
    auto it = string.begin();
    it = std::format_to(it, "{}", preamble);
    it = std::format_to(it, format_string, std::forward<Types>(arguments)...);
    std::format_to(it, "{}\n", postamble);
    return string;
}

template <typename... Types>
std::string format_with_module_name(std::string_view module_name, std::string_view preamble, std::string_view postamble, const std::format_string<Types...> format_string, Types &&...arguments) {
    static constexpr std::format_string<std::string_view &> MODULE_NAME_FORMAT_STRING = "\x1B[1m[ {} ] \x1B[22m";
    std::string string;
    string.resize(
        std::formatted_size("{}", preamble) + std::formatted_size(MODULE_NAME_FORMAT_STRING, module_name) + std::formatted_size(format_string, std::forward<Types>(arguments)...) + std::formatted_size("{}\n", postamble));
    auto it = string.begin();
    it = std::format_to(it, "{}", preamble);
    it = std::format_to(it, MODULE_NAME_FORMAT_STRING, module_name);
    it = std::format_to(it, format_string, std::forward<Types>(arguments)...);
    std::format_to(it, "{}\n", postamble);
    return string;
}

template <typename... Types>
void format_with_module_name_and_print(std::string_view module_name, std::string_view preamble, std::string_view postamble, const std::format_string<Types...> format_string, Types &&...arguments) {
    std::string string = format_with_module_name(module_name, preamble, postamble, format_string, std::forward<Types>(arguments)...);
    print(string);
}

template <typename... Types>
void format_and_print(std::string_view preamble, std::string_view postamble, const std::format_string<Types...> format_string, Types &&...arguments) {
    std::string string = format(preamble, postamble, format_string, std::forward<Types>(arguments)...);
    print(string);
}
#else
void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);
void print_error(std::string_view string, std::string_view tag);
void print_warn(std::string_view string, std::string_view tag);
void print_info(std::string_view string, std::string_view tag);
void print_debug(std::string_view string, std::string_view tag);
void print_verbose(std::string_view string, std::string_view tag);
#endif

}

}

#if defined(_MSC_VER)
template <typename... Types>
void print_error(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print(lib::logging::ANSI_RED, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_warn(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print(lib::logging::ANSI_YELLOW, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_info(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print(lib::logging::ANSI_GREEN, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_debug(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print(lib::logging::ANSI_BLUE, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
}

template <typename... Types>
void print_verbose(const std::format_string<Types...> format_string, Types &&...arguments) {
    lib::logging::format_and_print("", lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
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

template <lib::logging::fixed_string MODULE_NAME, Log_Level LEVEL = Log_Level::Verbose>
struct Logger {
#if defined(_MSC_VER)
    template <typename... Types>
    static void print_error(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Error) {
            lib::logging::format_with_module_name_and_print(MODULE_NAME.view(), lib::logging::ANSI_RED, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
        }
    }

    template <typename... Types>
    static void print_warn(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Warn) {
            lib::logging::format_with_module_name_and_print(MODULE_NAME.view(), lib::logging::ANSI_YELLOW, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
        }
    }

    template <typename... Types>
    static void print_info(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Info) {
            lib::logging::format_with_module_name_and_print(MODULE_NAME.view(), lib::logging::ANSI_GREEN, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
        }
    }

    template <typename... Types>
    static void print_debug(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Debug) {
            lib::logging::format_with_module_name_and_print(MODULE_NAME.view(), lib::logging::ANSI_BLUE, lib::logging::ANSI_RESET, format_string, std::forward<Types>(arguments)...);
        }
    }

    template <typename... Types>
    static void print_verbose(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Verbose) {
            lib::logging::format_with_module_name_and_print(MODULE_NAME.view(), "", "", format_string, std::forward<Types>(arguments)...);
        }
    }
#else
    template <typename... Types>
    static void print_error(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Error) {
            lib::logging::print_error(std::format(format_string, std::forward<Types>(arguments)...), MODULE_NAME.view());
        }
    }

    template <typename... Types>
    static void print_warn(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Warn) {
            lib::logging::print_warn(std::format(format_string, std::forward<Types>(arguments)...), MODULE_NAME.view());
        }
    }

    template <typename... Types>
    static void print_info(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Info) {
            lib::logging::print_info(std::format(format_string, std::forward<Types>(arguments)...), MODULE_NAME.view());
        }
    }

    template <typename... Types>
    static void print_debug(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Debug) {
            lib::logging::print_debug(std::format(format_string, std::forward<Types>(arguments)...), MODULE_NAME.view());
        }
    }

    template <typename... Types>
    static void print_verbose(const std::format_string<Types...> format_string, Types &&...arguments) {
        if constexpr (LEVEL <= Log_Level::Verbose) {
            lib::logging::print_verbose(std::format(format_string, std::forward<Types>(arguments)...), MODULE_NAME.view());
        }
    }
#endif
};