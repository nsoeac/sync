#include <android/log.h>
#include <android/asset_manager.h>

#include <jni.h>

#include <thread>

#define TAG "sync"

struct Sync {
    int i = 5;

    jobject asset_manager = NULL;

    void read_assets() {

    }

    void print_some_strings() {
        for (; i > 0; i--) {
            __android_log_print(ANDROID_LOG_ERROR, TAG, "This is a string being printed");
        }
    }

    Sync() {
        print_some_strings();
    }
};

Sync* get_sync_pointer(JNIEnv *env, jobject native_wrapper) {
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Getting pointer to Sync struct");
    auto object_class = env->GetObjectClass(native_wrapper);
    auto field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(native_wrapper, field_id);
    Sync *sync = reinterpret_cast<Sync *>(pointer);
    return sync;
}

JavaVM* get_java_vm(JNIEnv* env) {
    JavaVM* java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        auto exception_class = env->FindClass("java/lang/RuntimeException");
        env->ThrowNew(exception_class, "Could not get JavaVM");
    }

    return java_vm;
}

extern "C" JNIEXPORT jlong JNICALL Java_sync_sync_NativeWrapper_init(JNIEnv *env, jobject native_wrapper) {
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Allocating Sync struct");
    Sync *sync = new Sync();
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_stop(JNIEnv *env, jobject thiz) {
    Sync *sync = get_sync_pointer(env, thiz);
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Accessing contents");
    int expected_i = sync->i;
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Expected i is %d", expected_i);
    free(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_callIntoManagedCode(JNIEnv *env, jobject thiz) {
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Accessing object class");
    auto object_class = env->GetObjectClass(thiz);
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Getting managed code method ID");
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Calling into managed code");
    env->CallVoidMethod(thiz, managed_code_method);
    __android_log_print(ANDROID_LOG_ERROR, TAG, "Returning");
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_start(JNIEnv *env, jobject thiz) {

}