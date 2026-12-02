#pragma once

#include <common/application/config.hpp>
#include <common/queue.hpp>
#include <common/connection/connection.hpp>
#include <common/application/header.hpp>
#include <common/application/request.hpp>

#include "frame_manager.hpp"

static constexpr const char *CONFIG_ASSET_PATH = "config.txt";

struct Application_Parameters {
    int width;
    int height;
    int dpi;
    Application_Parameters(int width, int height, int dpi);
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
    std::map<Stream::Descriptor, Directory_Listing_Response> responses;

    Application(JNIEnv *env, jobject sync_application, jobject application, Application_Parameters parameters, const Config &config, const char *external_storage_path);
    ~Application();
    void send_error_message(Application_Header::Service service, std::string_view error_message);
    void thread_function();
    void stop();
    void send(Application_Header header, std::span<const std::byte> payload);
    void handle_change_working_directory_request(std::span<const std::byte> request_payload);

    ndk::epoll epoll;
    lib::event stop_event;

    void on_initial_video_frames();
private:
    void on_message_received(Connection_Data &event);
    void send_directory_contents(std::string_view path);

    enum class Event {
        Shutdown,
        Connection,
    };
};