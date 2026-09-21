#pragma once

#include "connection.hpp"
#include "frame_manager.hpp"

#include "message_manager/message_manager.hpp"
#include "message_manager/concepts.hpp"

#include <android/asset_manager_jni.h>

#include <jni.h>

struct Application_Parameters {
    int width;
    int height;
    int dpi;

    Application_Parameters(int width, int height, int dpi);
};

struct Application {
    Application_Parameters parameters;

    static constexpr const char *config_asset_path = "config.txt";

    // These objects are given global references.

    jobject sync_application = nullptr; // sync/sync/SyncApplication
    jobject application = nullptr; // android/app/Application
    jobject asset_manager = nullptr; // android/content/res/AssetManager

    AAssetManager *aasset_manager = nullptr;
    JavaVM *java_vm = nullptr;
    std::thread thread;
    JNIEnv *thread_env = nullptr;

    Connection_Manager connection_manager;
    Frame_Manager frame_manager;

    Application(JNIEnv *env, jobject sync_application_, jobject application_, Application_Parameters parameters);
    ~Application();
    void init_aasset_manager(JNIEnv *env);
    [[nodiscard]] std::vector<std::string> read_config_asset() const;
    void thread_function();
    void stop();

    // Packet_Handling::Message_Manager interface.
    Message_Manager message_manager;
    void receive(std::span<const std::byte> buffer);
    void on_connect();
};

static_assert(Application_Type<Application>);
static_assert(Connection_Type<Connection_Manager>);