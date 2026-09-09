#include <jni.h>
#include <media/NdkMediaCodec.h>
#include <android/log.h>

#define TAG "native_sync"

extern "C"
JNIEXPORT void JNICALL
Java_sync_sync_SyncApplication_initEncoder(JNIEnv *env, jobject thiz) {
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Creating encoder");
    AMediaCodec_createEncoderByType("video/hevc");
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Encoder created");
}