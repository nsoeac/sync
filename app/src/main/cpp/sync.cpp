#include <android/asset_manager.h>

#include <jni.h>

#include <thread>

#include "utility.h"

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
        print_debug("Thread created");

        if (java_vm->AttachCurrentThread(&thread_env, nullptr) == JNI_OK) {
            print_debug("Thread attached");
            thread_attached = true;
        } else {
            print_error("Failed to attach thread");
            throw_jni(thread_env, "JavaVM::AttachCurrentThread");
        }

        // TODO: Do stuff here...

        if (java_vm->DetachCurrentThread() == JNI_OK) {
            print_debug("Thread detached");
            thread_attached = false;
        } else {
            print_error("Failed to detach thread");
            throw_jni(thread_env, "JavaVM::DetachCurrentThread");
        }

        print_error("Thread finished");
    }

    void stop() {
        print_debug("Joining thread");

        if (thread.joinable()) {
            thread.join();
        }

        print_debug("Thread joined");
    }

    Sync(JavaVM *java_vm) : java_vm(java_vm) {
        thread = std::thread(&Sync::thread_function, this);

        print_debug("Sync object constructor completed");
    }
};

Sync *get_sync_pointer(JNIEnv *env, jobject native_wrapper) {
    print_debug("Getting pointer to Sync struct");
    jclass object_class = env->GetObjectClass(native_wrapper);
    jfieldID field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(native_wrapper, field_id);
    Sync *sync = reinterpret_cast<Sync *>(pointer);
    return sync;
}

extern "C" JNIEXPORT jlong JNICALL Java_sync_sync_NativeWrapper_init(JNIEnv *env, jobject native_wrapper) {
    JavaVM *java_vm = get_java_vm(env);
    print_debug("Allocating Sync struct");
    Sync *sync = new Sync(java_vm);
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_stop(JNIEnv *env, jobject thiz) {
    Sync *sync = get_sync_pointer(env, thiz);
    sync->stop();
    free(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_callIntoManagedCode(JNIEnv *env, jobject thiz) {
    print_error("Accessing object class");
    auto object_class = env->GetObjectClass(thiz);
    print_error("Getting managed code method ID");
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    print_error("Calling into managed code");
    env->CallVoidMethod(thiz, managed_code_method);
    print_error("Returning");
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_start(JNIEnv *env, jobject thiz) {

}