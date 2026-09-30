#pragma once

#include <jni.h>

#include <android/asset_manager_jni.h>

#include "connection.hpp"
#include "frame_manager.hpp"

#include "message_manager/message_manager.hpp"

struct Application_Parameters {
    int width;
    int height;
    int dpi;

    Application_Parameters(int width, int height, int dpi);
};

enum class Jvm_Thread_Message {
    Call_On_Connected,
    Call_On_Disconnected,
};

struct Jvm_Thread_Waitable {
    size_t index = SIZE_MAX;
    Jvm_Thread_Message message = {};

    bool operator==(const Jvm_Thread_Waitable &) const = default;
};

struct Application {
    Application_Parameters parameters;

    static constexpr const char *config_asset_path = "config.txt";

    // These objects are given global references.

    jobject sync_application = nullptr; // sync/sync/SyncApplication
    jobject application = nullptr; // android/app/Application
    jobject asset_manager = nullptr; // android/content/res/AssetManager

    std::mutex jvm_thread_mutex;
    std::condition_variable jvm_thread_cv;
    std::vector<Jvm_Thread_Waitable> jvm_thread_waitables;
    std::atomic<size_t> next_jvm_thread_waitable_index = 0;

    void post_and_await(Jvm_Thread_Message message);

    AAssetManager *aasset_manager = nullptr;
    JavaVM *java_vm = nullptr;
    std::thread thread;

    Connection_Manager connection_manager;
    Frame_Manager frame_manager;

    Application(JNIEnv *env, jobject sync_application_, jobject application_, Application_Parameters parameters);
    ~Application();
    void init_aasset_manager(JNIEnv *env);
    [[nodiscard]] std::vector<std::string> read_config_asset(JNIEnv *env);
    void thread_function();
    void stop();

    // Packet_Handling::Message_Manager interface.
    Message_Manager message_manager;
    void receive(std::span<const std::byte> buffer);
    void on_connected();
    void on_disconnected();
    void on_initial_video_frames();
};