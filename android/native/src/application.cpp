#include "application.hpp"

#include <common/serialiser/serialiser.hpp>
#include <common/meta.hpp>
#include <common/stream.hpp>

#include "frame_manager.hpp"

[[nodiscard]] static Application *get_application(JNIEnv *env, jobject &sync_application) {
    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID wrapper_pointer_field_id = env->GetFieldID(sync_application_class, "wrapperPointer", "J");
    Application *application = reinterpret_cast<Application *>(env->GetLongField(sync_application, wrapper_pointer_field_id));

    if (application == nullptr) {
        throw std::runtime_error("Application is null");
    }

    return application;
}

[[nodiscard]] static Config read_config(JNIEnv *env, jobject application) {
    print_debug("Getting Application class");
    jclass application_class = env->GetObjectClass(application);
    print_debug("Getting getAssets method");
    jmethodID get_assets_method = env->GetMethodID(application_class, "getAssets", "()Landroid/content/res/AssetManager;");
    print_debug("Getting DalvikAssetManager");
    jobject asset_manager = env->CallObjectMethod(application, get_assets_method); // android/content/res/AssetManager

    print_debug("Getting AAssetManager object");
    AAssetManager *aasset_manager = AAssetManager_fromJava(env, asset_manager);
    AAsset *config_asset = AAssetManager_open(aasset_manager, CONFIG_ASSET_PATH, AASSET_MODE_BUFFER);
    if (config_asset == nullptr) {
        print_error("Failed to open asset");
        ndk::error_jni(env, "AAssetManager_open");
    }

    print_debug("Getting asset buffer");
    const void *config_buffer = AAsset_getBuffer(config_asset);

    if (config_buffer == nullptr) {
        print_error("Failed to get asset buffer");
        ndk::error_jni(env, "AAsset_getBuffer");
    }

    print_debug("Getting asset buffer size");
    size_t config_buffer_size = AAsset_getLength64(config_asset);

    print_debug("Parsing asset");
    std::span<const char> config_data = { static_cast<const char *>(config_buffer), config_buffer_size };
    Config config = parse_config(config_data);

    print_debug("Closing asset");
    AAsset_close(config_asset);
    env->DeleteLocalRef(asset_manager);

    return config;
}

Application_Parameters::Application_Parameters(int width, int height, int dpi) :
    width{ width },
    height{ height },
    dpi{ dpi } {
    if (width <= 0) {
        throw std::runtime_error(std::format("Invalid width {}", width));
    }

    if (height <= 0) {
        throw std::runtime_error(std::format("Invalid width {}", height));
    }

    if (dpi <= 0) {
        throw std::runtime_error(std::format("Invalid DPI {}", dpi));
    }
}

Application::Application(JNIEnv *env, jobject sync_application_, jobject application_, Application_Parameters parameters_, const Config &config, const char *external_storage_path_) :
    parameters{ parameters_ },
    external_storage_path(external_storage_path_),
    connection_manager{ Connection_Manager::create_init(config.port), &events } {
    epoll.add(stop_event.base(), EPOLLIN, { .u32 = static_cast<std::underlying_type_t<Event>>(Event::Shutdown) });
    epoll.add(events.synchronisation_handle(), EPOLLIN, { .u32 = static_cast<std::underlying_type_t<Event>>(Event::Connection) });

    java_vm = ndk::get_java_vm(env);
    sync_application = env->NewGlobalRef(sync_application_);
    application = env->NewGlobalRef(application_);
    thread = std::thread(&Application::thread_function, this);
    print_debug("Sync constructor completed");
}

Application::~Application() {
    print_debug("Deleting global references");

    JNIEnv *env = nullptr;
    java_vm->GetEnv((void **)&env, JNI_VERSION_1_6);
    env->DeleteGlobalRef(sync_application);
    env->DeleteGlobalRef(application);

    print_debug("Native application destructor completed");
}

void Application::send_directory_contents(std::string_view path, Message_Type message_type) {
    lib::mm::Response_Handle &response_handle = connection.value().get_response_stream_handle();

    static constexpr size_t BUFFER_SIZE_INCREMENT = 4'096;

    print_info("Sending contents of directory: {}", path);

    Directory_Serialiser path_serialiser{ path };
    std::vector<std::byte> buffer{ BUFFER_SIZE_INCREMENT };
    size_t bytes_written = 0;
    while (!path_serialiser.complete()) {
        print_debug("Doing iteration in path serialiser");

        if (bytes_written == buffer.size()) {
            buffer.resize(buffer.size() + BUFFER_SIZE_INCREMENT);
        }
        Serialisation_State state{ { buffer.begin() + bytes_written, buffer.end() } };
        path_serialiser.write(state);
        bytes_written += state.bytes_written;

        print_debug("Bytes written is now {}", bytes_written);
    }
    std::span<std::byte> payload{ buffer.begin(), bytes_written };
    print_debug("Payload is {}", payload.size());
    Application_Header header;
    header.service = SERVICE_FILES;
    header.message_type = static_cast<Message_Type>(MESSAGE_TYPE_RESPONSE | message_type);
    send(header, payload);
}

void Application::on_message_received(Connection_Data &event) {
    std::vector<std::byte> &buffer = event.buffer;

    print_info("Application received payload of {} bytes", buffer.size());
    lib::reader reader(buffer);
    Application_Header header;
    reader.read(&header);
    switch (header.service) {
    case SERVICE_VIDEO:
        throw std::logic_error("Unimplemented: receiving video frames on Android");
    case SERVICE_FILES: {
        print_info("Received files service message");
        if (header.message_type & MESSAGE_TYPE_REQUEST) {
            if (header.message_type & FILES_FLAG_HOME_DIRECTORY) {
                send_directory_contents(external_storage_path, FILES_FLAG_HOME_DIRECTORY);
            } else if (header.message_type & FILES_FLAG_CHANGE_WORKING_DIRECTORY) {
                String_Deserialiser deserialiser;
                Deserialisation_State deserialisation_state{ reader.remaining_span() };
                deserialiser.read(deserialisation_state);
                if (!deserialiser.complete()) {
                    throw std::runtime_error("Path was too long");
                }

                print_info("Received request to change working directory to {}", deserialiser.string);

                send_directory_contents(deserialiser.string, FILES_FLAG_CHANGE_WORKING_DIRECTORY);
            } else {
                throw std::logic_error("Unimplemented");
            }
        } else {
            throw std::logic_error("Unimplemented");
        }
        break;
    }
    default:
        throw std::logic_error("Unrecognised service type");
    }
}

void Application::thread_function() {
    print_debug("Thread created");

    JNIEnv *env = nullptr;
    if (java_vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
        print_debug("Thread attached");
    } else {
        print_error("Failed to attach thread");
        ndk::error_jni(env, "JavaVM::AttachCurrentThread");
    }

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jmethodID on_connected_method = env->GetMethodID(sync_application_class, "onConnected", "()V");
    jmethodID on_disconnected_method = env->GetMethodID(sync_application_class, "onDisconnected", "()V");

    while (true) {
        epoll_event event = epoll.wait();
        switch (static_cast<Event>(event.data.u32)) {
        case Event::Shutdown:
            print_debug("Shutdown triggered on JVM thread");
            goto SHUTDOWN;
        case Event::Connection: {
            auto on_connected = [this, &env, &on_connected_method](Connection_Ready &event) {
                connection.emplace(std::move(event), &events);

                print_debug("JVM thread calling onConnected");
                env->CallVoidMethod(sync_application, on_connected_method);
                print_debug("JVM thread returned from onConnected");

                frame_manager.reset();
                if (frame_manager.has_config_and_video_frame()) {
                    frame_manager.send_initial_frames();
                } else {
                    print_warn("Application::on_connect: Called but no config or video frames; these should be sent when they arrive");
                }
            };

            auto on_disconnected = [this, &env, &on_disconnected_method](const Disconnected &) {
                print_debug("JVM thread calling onDisconnected");
                env->CallVoidMethod(sync_application, on_disconnected_method);
                print_debug("JVM thread returned from onDisconnected");
            };

            auto handlers = lib::overloads{
                on_connected,
                on_disconnected,
                [this](Connection_Data &event) { on_message_received(event); },
                [&](const Stream::Completed &) { throw std::runtime_error("TODO: Handle Stream::Completed"); },
                [&](const Stream::Cancelled &) { throw std::runtime_error("TODO: Handle Stream::Cancelled"); }
            };

            auto batch = events.pull();
            std::ranges::for_each(batch, [&handlers](auto &&event) { std::visit(handlers, std::forward<decltype(event)>(event)); });
            break;
        }
        default:
            throw std::runtime_error(std::format("Unrecognised event: {}", event.data.u32));
        }
    }

SHUTDOWN:;

    if (java_vm->DetachCurrentThread() == JNI_OK) {
        print_debug("Thread detached");
    } else {
        print_error("Failed to detach thread");
        ndk::error_jni(env, "JavaVM::DetachCurrentThread");
    }
}

void Application::stop() {
    print_debug("Joining thread");

    if (thread.joinable()) {
        thread.join();
    }

    print_debug("Thread joined");
}

void Application::send(Application_Header header, std::span<const std::byte> payload) {
    std::vector<std::byte> buffer{ payload.size() + sizeof(header) };
    std::memcpy(buffer.data(), &header, sizeof(header));
    std::memcpy(buffer.data() + sizeof(header), payload.data(), payload.size());
    connection.value().send(buffer);
}

void Application::on_initial_video_frames() {
    frame_manager.send_initial_frames();
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleConfigFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint offset, jint size) {
    std::byte *buffer = (std::byte *)env->GetDirectBufferAddress(byte_buffer);
    Application *application = get_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer + offset, buffer + offset + size };
    application->frame_manager.handle_config_frame(std::move(bytes));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleVideoFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint offset, jint size) {
    std::byte *buffer = (std::byte *)env->GetDirectBufferAddress(byte_buffer);
    Application *application = get_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer + offset, buffer + offset + size };
    application->frame_manager.handle_video_frame(std::move(bytes));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_initialise(JNIEnv *env, jobject sync_application, jint width, jint height, jint dpi, jstring external_storage_path_string) {
    print_info("Creating Sync_Native object");

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_field = env->GetFieldID(sync_application_class, "application", "Landroid/app/Application;");
    jobject application_object = env->GetObjectField(sync_application, application_field);
    const char *external_storage_path = env->GetStringUTFChars(external_storage_path_string, nullptr);
    Application_Parameters parameters(width, height, dpi);

    Config config = read_config(env, application_object);
    Application *application = new Application{ env, sync_application, application_object, parameters, config, external_storage_path };

    env->ReleaseStringUTFChars(external_storage_path_string, external_storage_path);

    jfieldID wrapper_pointer_field_id = env->GetFieldID(sync_application_class, "wrapperPointer", "J");
    env->SetLongField(sync_application, wrapper_pointer_field_id, reinterpret_cast<jlong>(application));
    jfieldID video_frame_handler_pointer_field_id = env->GetFieldID(sync_application_class, "videoFrameHandlerPointer", "J");
    env->SetLongField(sync_application, video_frame_handler_pointer_field_id, reinterpret_cast<jlong>(&application->frame_manager));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleShutdown(JNIEnv *env, jobject sync_application) {
    print_info("Doing graceful shutdown for native resources");

    Application *application = get_application(env, sync_application);
    delete application;

    print_info("Finished graceful shutdown for native resources");
}