#include <android/log.h>
#include <jni.h>

#include <format>

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_MainActivity_doSomething(JNIEnv *env, jobject thiz) {
    std::string format_string = std::format("this is a format string {}", 0);
    __android_log_print(ANDROID_LOG_DEBUG, "sync", "test %s",  format_string.c_str());
    __android_log_print(ANDROID_LOG_DEBUG, "sync", "test");
}