#include "ndk.hpp"

#include <android/log.h>

#include <format>

static void logcat_print(android_LogPriority priority, std::string_view string) {
    constexpr const char* tag = "sync_native";
    __android_log_print(priority, tag, "%s", string.data());
}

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

namespace ndk {

namespace {

static jclass get_runtime_exception_class(JNIEnv* env) {
    jclass clazz = env->FindClass("java/lang/RuntimeException");

    if (clazz == jclass{}) {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }

    return clazz;
}

}

void error_jni(JNIEnv *env, std::string_view function_name) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("{} failed", function_name);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void error_jni_runtime(JNIEnv* env, std::string_view reason) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("Runtime error occurred: {}", reason);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void error_linux(std::string_view function_name) {
    throw std::runtime_error(std::format("Linux error {} occurred while calling {}: {}", errno, function_name, strerror(errno)));
}

JavaVM *get_java_vm(JNIEnv *env) {
    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        jclass runtime_exception_class = get_runtime_exception_class(env);
        env->ThrowNew(runtime_exception_class, "Could not get JavaVM");
    }

    return java_vm;
}

}