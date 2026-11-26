#pragma once

#include <common/application/config.hpp>
#include <common/queue.hpp>
#include <common/connection/connection.hpp>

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
    Application_Events events;
    Application_Parameters parameters;

    // These objects are given global references.

    jobject sync_application = nullptr; // sync/sync/SyncApplication
    jobject application = nullptr; // android/app/Application

    std::string external_storage_path;
    JavaVM *java_vm = nullptr;
    Frame_Manager frame_manager{ this };
    Connection_Manager connection_manager;
    std::optional<Connection> connection;
    std::thread thread;

    Application(JNIEnv *env, jobject sync_application, jobject application, Application_Parameters parameters, const Config &config, const char *external_storage_path);
    ~Application();
    void thread_function();
    void stop();
    void send(Application_Header header, std::span<const std::byte> payload);

    ndk::epoll epoll;
    lib::event stop_event;

    void on_initial_video_frames();
private:
    void on_message_received(Connection_Data &event);
    void send_directory_contents(std::string_view path, Message_Type message_type);

    enum class Event {
        Shutdown,
        Connection,
    };
};