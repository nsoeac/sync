#pragma once

#include <android/log.h>

#include <jni.h>

#include <string>

template <typename... Ts>
std::string format_string(const char* format, Ts... args) {
    int length = snprintf(nullptr, 0, format, args...);
    std::string string(length, 0);
    snprintf(string.data(), length, format, args...);
    return string;
}

template <typename... Ts>
__attribute__((format(printf, 2, 3)))
void log_print(android_LogPriority priority, const char* format, Ts... args) {
    constexpr const char* tag = "sync";
    __android_log_print(priority, tag, format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_error(const char* format, Ts... args) {
    log_print(ANDROID_LOG_DEBUG, format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_warn(const char* format, Ts... args) {
    log_print(ANDROID_LOG_WARN, format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_info(const char* format, Ts... args) {
    log_print(ANDROID_LOG_INFO, format, args...);
}

template <typename... Ts>
__attribute__((format(printf, 1, 2)))
void print_debug(const char* format, Ts... args) {
    log_print(ANDROID_LOG_DEBUG, format, args...);
}

void throw_jni(JNIEnv* env, std::string_view function_name);
JavaVM *get_java_vm(JNIEnv *env);