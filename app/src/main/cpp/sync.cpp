#include <android/log.h>
#include <android/asset_manager.h>

#include <jni.h>

#include <thread>

#define TAG "sync"

template <typename... Ts>
std::string format_string(const char* format, Ts... args) {
    int length = snprintf(nullptr, 0, format, args...);
    std::string string(length, 0);
    snprintf(string.data(), length, format, args...);
    return string;
}

void throw_jni(JNIEnv* env, std::string_view function_name) {
    jclass runtime_exception = env->FindClass("java/lang/RuntimeException");
    if (runtime_exception != NULL) {
        std::string message = format_string("%s failed", function_name);
        env->ThrowNew(runtime_exception, message.c_str());
    } else {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }
}

struct Sync {
    jobject asset_manager = NULL;
    JavaVM *java_vm = nullptr;
    std::thread thread;
    bool thread_attached = false;
    JNIEnv *thread_env = nullptr;

    void read_assets() {
        // TODO.
    }

    void thread_function() {
        __android_log_print(ANDROID_LOG_DEBUG, TAG, "Thread created");

        if (java_vm->AttachCurrentThread(&thread_env, nullptr) == JNI_OK) {
            __android_log_print(ANDROID_LOG_DEBUG, TAG, "Thread attached");
            thread_attached = true;
        } else {
            __android_log_print(ANDROID_LOG_ERROR, TAG, "Failed to attach thread");
            throw_jni(thread_env, "JavaVM::AttachCurrentThread");
        }

        // TODO: Do stuff here...

        if (java_vm->DetachCurrentThread() == JNI_OK) {
            __android_log_print(ANDROID_LOG_DEBUG, TAG, "Thread detached");
            thread_attached = false;
        } else {
            __android_log_print(ANDROID_LOG_ERROR, TAG, "Failed to detach thread");
            throw_jni(thread_env, "JavaVM::DetachCurrentThread");
        }

        __android_log_print(ANDROID_LOG_ERROR, TAG, "Thread finished");
    }

    void stop() {
        __android_log_print(ANDROID_LOG_DEBUG, TAG, "Joining thread");

        if (thread.joinable()) {
            thread.join();
        }

        __android_log_print(ANDROID_LOG_DEBUG, TAG, "Thread joined");
    }

    Sync(JavaVM *java_vm) : java_vm(java_vm) {
        thread = std::thread(&Sync::thread_function, this);

        __android_log_print(ANDROID_LOG_DEBUG, TAG, "Sync object constructor completed");
    }
};

Sync *get_sync_pointer(JNIEnv *env, jobject native_wrapper) {
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Getting pointer to Sync struct");
    jclass object_class = env->GetObjectClass(native_wrapper);
    jfieldID field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(native_wrapper, field_id);
    Sync *sync = reinterpret_cast<Sync *>(pointer);
    return sync;
}

JavaVM *get_java_vm(JNIEnv *env) {
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Getting JavaVM object");

    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        auto exception_class = env->FindClass("java/lang/RuntimeException");
        env->ThrowNew(exception_class, "Could not get JavaVM");
    }

    return java_vm;
}

extern "C" JNIEXPORT jlong JNICALL Java_sync_sync_NativeWrapper_init(JNIEnv *env, jobject native_wrapper) {
    JavaVM *java_vm = get_java_vm(env);
    __android_log_print(ANDROID_LOG_DEBUG, TAG, "Allocating Sync struct");
    Sync *sync = new Sync(java_vm);
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_stop(JNIEnv *env, jobject thiz) {
    Sync *sync = get_sync_pointer(env, thiz);
    sync->stop();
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