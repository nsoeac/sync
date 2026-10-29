#include "log.hpp"

static void logcat_print(android_LogPriority priority, std::string_view string) {
    constexpr const char *tag = "sync_native";
    __android_log_print(priority, tag, "%s", string.data());
}

namespace lib {

namespace logging {

void print_error(std::string_view string) {
    logcat_print(ANDROID_LOG_ERROR, string);
}

void print_warn(std::string_view string) {
    logcat_print(ANDROID_LOG_WARN, string);
}

void print_info(std::string_view string) {
    logcat_print(ANDROID_LOG_INFO, string);
}

void print_debug(std::string_view string) {
    logcat_print(ANDROID_LOG_DEBUG, string);
}

void print_verbose(std::string_view string) {
    logcat_print(ANDROID_LOG_VERBOSE, string);
}

}

}