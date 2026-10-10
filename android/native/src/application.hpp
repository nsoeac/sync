#pragma once

#include "connection.hpp"
#include "frame_manager.hpp"
#include "declaration.hpp"

#include <common/message_manager.hpp>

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

enum Service : uint8_t {
    SERVICE_VIDEO = 1,
    SERVICE_FILES = 2,
};

enum Message_Type : uint8_t {
    MESSAGE_TYPE_REQUEST = 0x1,
    MESSAGE_TYPE_RESPONSE = 0x2,
    FILES_FLAG_HOME_DIRECTORY = 0x4,
};

struct Application_Header {
    Service service;
    Message_Type message_type;
};

struct Application {
    Wrapper* wrapper = nullptr;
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
    std::string external_storage_path;

    void post_and_await(Jvm_Thread_Message message);

    AAssetManager *aasset_manager = nullptr;
    JavaVM *java_vm = nullptr;
    std::thread thread;

    Application(Wrapper* wrapper, JNIEnv *env, jobject sync_application, jobject application, Application_Parameters parameters, const char *external_storage_path);
    ~Application();
    void init_aasset_manager(JNIEnv *env);
    [[nodiscard]] std::vector<std::string> read_config_asset(JNIEnv *env);
    void thread_function();
    void stop();
    void send(Application_Header header, std::span<const std::byte> payload);

    void receive(std::span<const std::byte> buffer);
    void on_connected();
    void on_disconnected();
    void on_initial_video_frames();
};

struct Wrapper {
    Connection_Manager connection_manager;
    Application application;
    Frame_Manager frame_manager;
    Message_Manager<Application, Connection> message_manager;

    Wrapper(JNIEnv *env, jobject sync_application, jobject application_object, Application_Parameters parameters, const char *external_storage_path):
        connection_manager(this),
        application(this, env, sync_application, application_object, parameters, external_storage_path),
        frame_manager(&application),
        message_manager(&this->application, &connection_manager.connection) {

    }
};