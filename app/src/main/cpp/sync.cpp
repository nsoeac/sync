#include <android/asset_manager_jni.h>

#include <jni.h>

#include <thread>

#include "utility.h"

jobject get_application_from_native_wrapper(JNIEnv *env, jobject native_wrapper) {
    print_debug("Getting native wrapper class");
    jclass native_wrapper_class = env->GetObjectClass(native_wrapper);
    print_debug("Getting native wrapper class application field");
    jfieldID application_field = env->GetFieldID(native_wrapper_class, "application", "Lsync/sync/SyncApplication;");
    print_debug("Getting native wrapper application");
    jobject application = env->GetObjectField(native_wrapper, application_field);
    jobject application_ref = env->NewGlobalRef(application);
    return application_ref;
}

struct Sync {
    // These objects are given global references.

    jobject wrapper = {}; // sync/sync/NativeWrapper
    jobject application = {}; // sync/sync/SyncApplication
    jobject asset_manager = {};

    AAssetManager *aasset_manager = nullptr;

    JavaVM *java_vm = nullptr;
    std::thread thread;
    bool thread_attached = false;
    JNIEnv *thread_env = nullptr;

    Sync(JNIEnv *env, jobject wrapper_) {
        java_vm = get_java_vm(env);
        wrapper = env->NewGlobalRef(wrapper_);
        application = get_application_from_native_wrapper(env, wrapper);
        thread = std::thread(&Sync::thread_function, this);
        print_debug("Sync constructor completed");
    }

    ~Sync() {
        print_debug("Deleting global references");

        JNIEnv *env = nullptr;
        java_vm->GetEnv((void **) &env, JNI_VERSION_1_6);
        env->DeleteGlobalRef(wrapper);
        env->DeleteGlobalRef(application);
        env->DeleteGlobalRef(asset_manager);

        print_debug("Sync destructor completed");
    }

    void init_aasset_manager(JNIEnv *env) {
        print_debug("Getting Application class");
        jclass application_class = env->FindClass("android/app/Application");
        print_debug("Getting getAssets method");
        jmethodID get_assets_method = env->GetMethodID(application_class, "getAssets", "()Landroid/content/res/AssetManager;");
        print_debug("Getting DalvikAssetManager");
        jobject local_asset_manager = env->CallObjectMethod(application, get_assets_method);
        print_debug("Adding reference");
        asset_manager = env->NewGlobalRef(local_asset_manager);
        print_debug("Getting AAssetManager object");
        aasset_manager = AAssetManager_fromJava(env, asset_manager);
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

        init_aasset_manager(thread_env);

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
    print_debug("Allocating Sync struct");
    Sync *sync = new Sync(env, native_wrapper);
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_stop(JNIEnv *env, jobject native_wrapper) {
    Sync *sync = get_sync_pointer(env, native_wrapper);
    sync->stop();
    sync->~Sync();
    free(sync);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_callIntoManagedCode(JNIEnv *env, jobject native_wrapper) {
    print_error("Accessing object class");
    auto object_class = env->GetObjectClass(native_wrapper);
    print_error("Getting managed code method ID");
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    print_error("Calling into managed code");
    env->CallVoidMethod(native_wrapper, managed_code_method);
    print_error("Returning");
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_NativeWrapper_start(JNIEnv *env, jobject native_wrapper) {}