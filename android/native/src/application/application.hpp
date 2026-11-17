#pragma once

#include <common/wrapper.hpp>
#include <common/application/config.hpp>
#include <common/queue.hpp>

#include "../connection.hpp"
#include "../frame_manager.hpp"
#include "../declaration.hpp"

static constexpr const char *CONFIG_ASSET_PATH = "config.txt";

struct Application_Parameters {
    int width;
    int height;
    int dpi;
    Application_Parameters(int width, int height, int dpi);
};

enum Service : uint8_t {
    SERVICE_VIDEO = 1,
    SERVICE_FILES = 2,
};

enum Message_Type : uint8_t {
    MESSAGE_TYPE_REQUEST = 0x1,
    MESSAGE_TYPE_RESPONSE = 0x2,
    FILES_FLAG_HOME_DIRECTORY = 0x4,
    FILES_FLAG_CHANGE_WORKING_DIRECTORY = 0x8,
};

struct Application_Header {
    Service service;
    Message_Type message_type;
};

struct Application {
    Wrapper *wrapper = nullptr;
    Application_Parameters parameters;

    // These objects are given global references.

    jobject sync_application = nullptr; // sync/sync/SyncApplication
    jobject application = nullptr; // android/app/Application

    std::string external_storage_path;
    JavaVM *java_vm = nullptr;
    std::thread thread;

    Application(Wrapper *wrapper, JNIEnv *env, jobject sync_application, jobject application, Application_Parameters parameters, const char *external_storage_path);
    ~Application();
    void thread_function();
    void stop();
    void send(Application_Header header, std::span<const std::byte> payload);

    ndk::epoll epoll{ 0 };
    lib::event stop_event;

    void on_initial_video_frames();
private:
    void on_message_received(Message_Received &event);
    void send_directory_contents(std::string_view path, Message_Type message_type);

    enum class Event {
        Shutdown,
        Connection,
    };
};

struct Wrapper : Wrapper_Base {
    Connection_Manager connection_manager;
    Application application;
    Frame_Manager frame_manager;

    Wrapper(JNIEnv *env, jobject sync_application, jobject application_object, Application_Parameters parameters, Config config, const char *external_storage_path) :
        connection_manager{ create_connection_manager_init_state(this, config.port) },
        application(this, env, sync_application, application_object, parameters, external_storage_path),
        frame_manager(&application) {}
};