#include <android/asset_manager_jni.h>

#include <jni.h>

#include <thread>
#include <span>
#include <string>

#include "utility.hpp"

jobject get_application_from_wrapper(JNIEnv *env, jobject wrapper) {
    print_debug("Getting native wrapper class");
    jclass wrapper_class = env->GetObjectClass(wrapper);
    print_debug("Getting native wrapper class application field");
    jfieldID application_field = env->GetFieldID(wrapper_class, "application", "Lnotsync/notsync/Application;");
    print_debug("Getting native wrapper application");
    jobject application = env->GetObjectField(wrapper, application_field);
    jobject application_ref = env->NewGlobalRef(application);
    return application_ref;
}

struct Sync {
    static constexpr char *config_asset_path = "config.txt";

    // These objects are given global references.

    jobject wrapper = {}; // notsync/notsync/Wrapper
    jobject application = {}; // notsync/notsync/Application
    jobject asset_manager = {}; // android/content/res/AssetManager

    AAssetManager *aasset_manager = nullptr;

    JavaVM *java_vm = nullptr;
    std::thread thread;
    JNIEnv *thread_env = nullptr;

    Sync(JNIEnv *env, jobject wrapper_) {
        java_vm = get_java_vm(env);
        wrapper = env->NewGlobalRef(wrapper_);
        application = get_application_from_wrapper(env, wrapper);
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

    [[nodiscard]] std::vector<std::string> read_config_lines(std::span<const char> config_data) const {
        std::span<const char>::iterator read_head = config_data.begin();
        std::vector<std::string> lines;

        while (read_head != config_data.end()) {
            std::span<const char>::iterator line_read_head = read_head;
            for (; line_read_head != config_data.end(); ++line_read_head) {
                if (line_read_head == config_data.end()) {
                    break;
                }

                char character = *line_read_head;
                if (character == '\r') {
                    throw_jni_runtime(thread_env, "Config file should not have CR");
                }

                if (character == '\n') {
                    ++line_read_head;
                    break;
                }

                bool is_alphanumeric = ((character >= 'a') && (character <= 'z')) || ((character >= 'A') && (character <= 'Z')) || ((character >= '0') && (character <= '9'));
                if (!(is_alphanumeric || (character == ' '))) {
                    throw_jni_runtime(thread_env, std::format("Config file should not have unicode character 0x{:02X}", static_cast<unsigned>(character)));
                }
            }

            std::string line = {read_head, line_read_head};

            print_debug("Config line %zu: %s", lines.size() + 1, line.data());

            lines.push_back(std::move(line));

            read_head = line_read_head;
        }

        return lines;
    }

    void read_config_asset() {
#ifdef DEBUG
        print_debug("In debug mode");
#endif
        print_debug("Opening asset directory");

        AAssetDir *asset_dir = AAssetManager_openDir(aasset_manager, "");

        if (asset_dir == nullptr) {
            throw_jni(thread_env, "AAssetManager_openDir");
        }

        int asset_count = 0;
        for (const char *asset_name = AAssetDir_getNextFileName(asset_dir); asset_name != nullptr; asset_name = AAssetDir_getNextFileName(asset_dir)) {
            print_debug("%s", std::format("Asset directory item found: {}", asset_name).c_str());
            asset_count++;
        }

        print_debug("%d assets found", asset_count);

        AAssetDir_close(asset_dir);

        print_debug("Opening asset");

        AAsset *config_asset = AAssetManager_open(aasset_manager, config_asset_path, AASSET_MODE_BUFFER);

        if (config_asset == nullptr) {
            throw_jni(thread_env, "AAssetManager_open");
        }

        print_debug("Getting asset buffer");

        const void *config_buffer = AAsset_getBuffer(config_asset);

        if (config_buffer == nullptr) {
            print_debug("Failed to get asset buffer");

            throw_jni(thread_env, "AAsset_getBuffer");
        }

        print_debug("Getting asset buffer size");

        size_t config_buffer_size = AAsset_getLength64(config_asset);

        std::span<const char> config_data = {static_cast<const char *>(config_buffer), config_buffer_size};

        print_debug("Reading config lines");

        std::vector<std::string> config_lines = read_config_lines(config_data);

        print_debug("Closing asset");

        AAsset_close(config_asset);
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
        read_config_asset();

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

Sync *get_sync_pointer(JNIEnv *env, jobject wrapper) {
    print_debug("Getting pointer to Sync struct");
    jclass object_class = env->GetObjectClass(wrapper);
    jfieldID field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(wrapper, field_id);
    Sync *sync = reinterpret_cast<Sync *>(pointer);
    return sync;
}

extern "C" JNIEXPORT jlong JNICALL Java_notsync_notsync_Wrapper_init(JNIEnv *env, jobject wrapper) {
    print_debug("Allocating Sync struct");
    Sync *sync = new Sync(env, wrapper);
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_Wrapper_stop(JNIEnv *env, jobject wrapper) {
    Sync *sync = get_sync_pointer(env, wrapper);
    sync->stop();
    sync->~Sync();
    free(sync);
}

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_Wrapper_callIntoManagedCode(JNIEnv *env, jobject wrapper) {
    print_error("Accessing object class");
    auto object_class = env->GetObjectClass(wrapper);
    print_error("Getting managed code method ID");
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    print_error("Calling into managed code");
    env->CallVoidMethod(wrapper, managed_code_method);
    print_error("Returning");
}