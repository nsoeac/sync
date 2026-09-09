#include <android/asset_manager_jni.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaCodecStore.h>
#include <android/looper.h>
#include <android/native_window.h>

#include <thread>
#include <format>

#include "connection.hpp"
#include "utility.hpp"

static std::string get_media_type_mode_string(uint32_t mode) {
    switch (mode) {
        case AMediaCodecSupportedMediaType::FLAG_ENCODER | AMediaCodecSupportedMediaType::FLAG_DECODER:
            return "Codec";
        case AMediaCodecSupportedMediaType::FLAG_DECODER:
            return "Decoder";
        case AMediaCodecSupportedMediaType::FLAG_ENCODER:
            return "Encoder";
        case 0:
            return "None";
        default:
            return std::format("Unexpected value {}", mode);
    }
}

struct Sync_Native {
    static constexpr const char *config_asset_path = "config.txt";

    // These objects are given global references.

    jobject sync_application = nullptr; // sync/sync/SyncApplication
    jobject application = nullptr; // android/app/Application
    jobject asset_manager = nullptr; // android/content/res/AssetManager

    AAssetManager *aasset_manager = nullptr;

    JavaVM *java_vm = nullptr;
    std::thread thread;
    JNIEnv *thread_env = nullptr;

    Connection connection;

    Sync_Native(JNIEnv *env, jobject sync_application_, jobject application_) {
        java_vm = get_java_vm(env);
        sync_application = env->NewGlobalRef(sync_application_);
        application = env->NewGlobalRef(application_);
        thread = std::thread(&Sync_Native::thread_function, this);
        print_debug("Sync constructor completed");
    }

    ~Sync_Native() {
        print_debug("Deleting global references");

        JNIEnv *env = nullptr;
        java_vm->GetEnv((void **) &env, JNI_VERSION_1_6);
        env->DeleteGlobalRef(sync_application);
        env->DeleteGlobalRef(application);
        env->DeleteGlobalRef(asset_manager);

        print_debug("Sync destructor completed");
    }

    void init_aasset_manager(JNIEnv *env) {
        print_debug("Getting Application class");
        jclass application_class = env->GetObjectClass(application);
        print_debug("Getting getAssets method");
        jmethodID get_assets_method = env->GetMethodID(application_class, "getAssets", "()Landroid/content/res/AssetManager;");
        print_debug("Getting DalvikAssetManager");
        jobject local_asset_manager = env->CallObjectMethod(application, get_assets_method);
        print_debug("Adding reference");
        asset_manager = env->NewGlobalRef(local_asset_manager);
        print_debug("Getting AAssetManager object");
        aasset_manager = AAssetManager_fromJava(env, asset_manager);
    }

    [[nodiscard]] std::vector<std::string> read_config_asset() const {
        print_debug("Opening asset");
        AAsset *config_asset = AAssetManager_open(aasset_manager, config_asset_path, AASSET_MODE_BUFFER);

        if (config_asset == nullptr) {
            print_error("Failed to open asset");
            throw_jni(thread_env, "AAssetManager_open");
        }

        print_debug("Getting asset buffer");
        const void *config_buffer = AAsset_getBuffer(config_asset);

        if (config_buffer == nullptr) {
            print_error("Failed to get asset buffer");
            throw_jni(thread_env, "AAsset_getBuffer");
        }

        print_debug("Getting asset buffer size");
        size_t config_buffer_size = AAsset_getLength64(config_asset);

        print_debug("Parsing asset");
        std::span<const char> config_data = {static_cast<const char *>(config_buffer), config_buffer_size};
        std::vector<std::string> config_lines = read_lines(config_data);

        print_debug("Closing asset");
        AAsset_close(config_asset);

        return config_lines;
    }

    void thread_function() {
        print_debug("Thread created");

        if (java_vm->AttachCurrentThread(&thread_env, nullptr) == JNI_OK) {
            print_debug("Thread attached");
        } else {
            print_error("Failed to attach thread");
            throw_jni(thread_env, "JavaVM::AttachCurrentThread");
        }

        init_aasset_manager(thread_env);
        std::vector<std::string> config_lines = read_config_asset();
        long port_long = std::strtol(config_lines[0].c_str(), nullptr, 10);
        std::string port;
        if ((port_long > 0) && (port_long < 65536)) {
            port = config_lines[0];
            print_debug("Configured port is %s", port.c_str());
        } else {
            throw_jni_runtime(thread_env, std::format("Unexpected port {}", port));
        }

        connection.start(port);

        if (java_vm->DetachCurrentThread() == JNI_OK) {
            print_debug("Thread detached");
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

Sync_Native *get_sync_pointer(JNIEnv *env, jobject wrapper) {
    print_debug("Getting pointer to Sync struct");
    jclass object_class = env->GetObjectClass(wrapper);
    jfieldID field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(wrapper, field_id);
    Sync_Native *sync = reinterpret_cast<Sync_Native *>(pointer);
    return sync;
}

// TODO: Repurpose this when making the first call into managed code.
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_callIntoManagedCode(JNIEnv *env, jobject wrapper) {
    auto object_class = env->GetObjectClass(wrapper);
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    env->CallVoidMethod(wrapper, managed_code_method);
}

extern "C" JNIEXPORT jlong JNICALL Java_sync_sync_SyncApplication_createObject(JNIEnv *env, jobject sync_application) {
    print_info("Creating Sync_Native object");

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_field = env->GetFieldID(sync_application_class, "application", "Landroid/app/Application;");
    jobject application = env->GetObjectField(sync_application, application_field);
    Sync_Native *sync = new Sync_Native(env, sync_application, application);
    return reinterpret_cast<int64_t>(sync);
}