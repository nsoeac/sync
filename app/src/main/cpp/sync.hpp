#pragma once

#include <android/asset_manager_jni.h>

#include <jni.h>

#include "connection.hpp"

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

    Networking::Connection connection;

    Sync_Native(JNIEnv *env, jobject sync_application_, jobject application_);
    ~Sync_Native();
    void init_aasset_manager(JNIEnv *env);
    [[nodiscard]] std::vector<std::string> read_config_asset() const;
    void thread_function();
    void stop();
};