#include "utility.h"

#include <android/log.h>

void throw_jni(JNIEnv *env, std::string_view function_name) {
    jclass runtime_exception = env->FindClass("java/lang/RuntimeException");

    if (runtime_exception == NULL) {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }

    std::string message = format_string("%s failed", function_name);
    env->ThrowNew(runtime_exception, message.c_str());
}

JavaVM *get_java_vm(JNIEnv *env) {
    print_debug("Getting JavaVM object");

    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        jclass exception_class = env->FindClass("java/lang/RuntimeException");

        if (exception_class == NULL) {
            throw std::runtime_error("JNIEnv::FindClass failed");
        }

        env->ThrowNew(exception_class, "Could not get JavaVM");
    }

    return java_vm;
}