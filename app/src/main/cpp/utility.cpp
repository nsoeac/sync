#include "utility.hpp"

#include <android/log.h>

#include <format>

static jclass get_runtime_exception_class(JNIEnv* env) {
    jclass clazz = env->FindClass("java/lang/RuntimeException");

    if (clazz == jclass{}) {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }

    return clazz;
}

void throw_jni(JNIEnv *env, std::string_view function_name) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("{} failed", function_name);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void throw_jni_runtime(JNIEnv* env, std::string_view reason) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("Runtime error occurred: {}", reason);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void throw_linux(JNIEnv* env, std::string_view function_name) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    const char* error_string = strerror(errno);
    std::string message = std::format("Linux error occurred while calling {}: {}", function_name, error_string);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

JavaVM *get_java_vm(JNIEnv *env) {
    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        jclass runtime_exception_class = get_runtime_exception_class(env);
        env->ThrowNew(runtime_exception_class, "Could not get JavaVM");
    }

    return java_vm;
}