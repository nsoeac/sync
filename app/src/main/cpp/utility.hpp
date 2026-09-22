#pragma once

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wgcc-compat"

template <android_LogPriority priority, typename... Ts>
__attribute__((format(printf, 1, 2)))
void log_print(const char* format, Ts... args) {
    constexpr const char* tag = "sync_native";
    __android_log_print(priority, tag, format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_error(const char* format, Ts... args) {
    log_print<ANDROID_LOG_DEBUG>(format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_warn(const char* format, Ts... args) {
    log_print<ANDROID_LOG_WARN>(format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_info(const char* format, Ts... args) {
    log_print<ANDROID_LOG_INFO>(format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_debug(const char* format, Ts... args) {
    log_print<ANDROID_LOG_DEBUG>(format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_verbose(const char* format, Ts... args) {
    log_print<ANDROID_LOG_VERBOSE>(format, args...);
}

void throw_jni(JNIEnv* env, std::string_view function_name);
void throw_jni_runtime(JNIEnv* env, std::string_view error_message);
void throw_linux(std::string_view function_name);
JavaVM *get_java_vm(JNIEnv *env);

[[nodiscard]] std::vector<std::string> read_lines(std::span<const char> buffer);
[[nodiscard]] std::string get_media_type_mode_string(uint32_t mode);
[[nodiscard]] std::string stringify_siocgifflags(unsigned flags);

#pragma GCC diagnostic pop