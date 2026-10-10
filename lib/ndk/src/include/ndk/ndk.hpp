#pragma once

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wgcc-compat"

#include <jni.h>

namespace ndk {

void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);

void error_jni(JNIEnv* env, std::string_view function_name);
void error_jni_runtime(JNIEnv* env, std::string_view error_message);
void error_linux(std::string_view function_name);
JavaVM *get_java_vm(JNIEnv *env);

}

#pragma GCC diagnostic pop