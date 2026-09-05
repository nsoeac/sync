#include <android/log.h>
#include <jni.h>

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_MainActivity_doSomething(JNIEnv *env, jobject thiz) {
    __android_log_print(ANDROID_LOG_DEBUG, "sync", "test");
    __android_log_print(ANDROID_LOG_DEBUG, "sync", "test");
}