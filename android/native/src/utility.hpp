#pragma once

#include <jni.h>
#include <android/log.h>
#include <media/NdkMediaCodecStore.h>
#include <sys/ioctl.h>
#include <net/if.h>

#include <string>
#include <span>
#include <format>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wgcc-compat"

void logcat_print(android_LogPriority priority, std::string_view string);
void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);

void throw_jni(JNIEnv* env, std::string_view function_name);
void throw_jni_runtime(JNIEnv* env, std::string_view error_message);
void throw_linux(std::string_view function_name);
JavaVM *get_java_vm(JNIEnv *env);

[[nodiscard]] std::vector<std::string> read_lines(std::span<const char> buffer);
[[nodiscard]] std::string get_media_type_mode_string(uint32_t mode);
[[nodiscard]] std::string stringify_siocgifflags(unsigned flags);

template<typename T, typename U>
timespec get_timespec(std::chrono::duration<T, U> duration) {
    timespec ts = {};
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(duration);
    auto s = std::chrono::duration_cast<std::chrono::seconds>(duration);
    auto ns_only = ns - std::chrono::duration_cast<std::chrono::nanoseconds>(s);
    ts.tv_sec = s.count();
    ts.tv_nsec = ns_only.count();
    return ts;
}

#pragma GCC diagnostic pop