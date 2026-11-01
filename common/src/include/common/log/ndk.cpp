#include "log.hpp"

#include <android/log.h>

static void logcat_print(android_LogPriority priority, std::string_view string) {
    static constexpr const char *TAG = "sync";
    __android_log_print(priority, TAG, "%s", string.data());
}

static void logcat_print(android_LogPriority priority, std::string_view tag, std::string_view string) {
    __android_log_print(priority, tag.data(), "%s", string.data());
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

void print_error(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_ERROR, tag, string);
}

void print_warn(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_WARN, tag, string);
}

void print_info(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_INFO, tag, string);
}

void print_debug(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_DEBUG, tag, string);
}

void print_verbose(std::string_view string, std::string_view tag) {
    logcat_print(ANDROID_LOG_VERBOSE, tag, string);
}

}

}