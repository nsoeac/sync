#pragma once

namespace ndk {

void error_jni(JNIEnv* env, std::string_view function_name);
void error_jni_runtime(JNIEnv* env, std::string_view error_message);
void error_linux(std::string_view function_name);
JavaVM *get_java_vm(JNIEnv *env);

}