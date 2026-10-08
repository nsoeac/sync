#include "application.hpp"

#include "connection.hpp"
#include "utility.hpp"
#include "frame_manager.hpp"
#include "serialiser/platform.hpp"

Application_Parameters::Application_Parameters(int width, int height, int dpi) : width(width), height(height), dpi(dpi) {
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

Application::Application(JNIEnv *env, jobject sync_application_, jobject application_, Application_Parameters parameters_, const char *external_storage_path_) :
    parameters(parameters_),
    external_storage_path(external_storage_path_),
    connection_manager(this),
    frame_manager(this),
    message_manager(this, &connection_manager.connection) {
    java_vm = get_java_vm(env);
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
    env->DeleteGlobalRef(asset_manager);

    print_debug("Sync destructor completed");
}

void Application::init_aasset_manager(JNIEnv *env) {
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

[[nodiscard]] std::vector<std::string> Application::read_config_asset(JNIEnv *env) {
    print_debug("Opening asset");
    AAsset *config_asset = AAssetManager_open(aasset_manager, config_asset_path, AASSET_MODE_BUFFER);

    if (config_asset == nullptr) {
        print_error("Failed to open asset");
        throw_jni(env, "AAssetManager_open");
    }

    print_debug("Getting asset buffer");
    const void *config_buffer = AAsset_getBuffer(config_asset);

    if (config_buffer == nullptr) {
        print_error("Failed to get asset buffer");
        throw_jni(env, "AAsset_getBuffer");
    }

    print_debug("Getting asset buffer size");
    size_t config_buffer_size = AAsset_getLength64(config_asset);

    print_debug("Parsing asset");
    std::span<const char> config_data = { static_cast<const char *>(config_buffer), config_buffer_size };
    std::vector<std::string> config_lines = read_lines(config_data);

    print_debug("Closing asset");
    AAsset_close(config_asset);

    return config_lines;
}

void Application::thread_function() {
    print_debug("Thread created");

    JNIEnv *env = nullptr;
    if (java_vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
        print_debug("Thread attached");
    } else {
        print_error("Failed to attach thread");
        throw_jni(env, "JavaVM::AttachCurrentThread");
    }

    init_aasset_manager(env);
    std::vector<std::string> config_lines = read_config_asset(env);
    long port_long = std::strtol(config_lines[0].c_str(), nullptr, 10);
    std::string port;
    if ((port_long > 0) && (port_long < 65536)) {
        port = config_lines[0];
        print_debug(std::format("Configured port is {}", port));
    } else {
        throw_jni_runtime(env, std::format("Unexpected port {}", port));
    }

    connection_manager.connect(port);

    std::unique_lock lock(jvm_thread_mutex);

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jmethodID on_connected = env->GetMethodID(sync_application_class, "onConnected", "()V");
    jmethodID on_disconnected = env->GetMethodID(sync_application_class, "onDisconnected", "()V");

    while (true) {
        print_debug("JVM thread waiting");

        while (jvm_thread_waitables.empty()) {
            jvm_thread_cv.wait(lock, [this]() { return !jvm_thread_waitables.empty(); });
        }

        print_debug("JVM thread woke up");

        for (Jvm_Thread_Waitable waitable : jvm_thread_waitables) {
            using enum Jvm_Thread_Message;
            switch (waitable.message) {
            case Call_On_Connected: {
                print_debug("JVM thread calling onConnected");
                env->CallVoidMethod(sync_application, on_connected);
                break;
            }
            case Call_On_Disconnected: {
                print_debug("JVM thread calling onDisconnected");
                env->CallVoidMethod(sync_application, on_disconnected);
                print_debug("onDisconnected completed");
                break;
            }
            default:
                throw std::runtime_error("Unrecognised JVM thread message");
            }
        }

        jvm_thread_waitables.clear();
        jvm_thread_cv.notify_all();
    }

    if (java_vm->DetachCurrentThread() == JNI_OK) {
        print_debug("Thread detached");
    } else {
        print_error("Failed to detach thread");
        throw_jni(env, "JavaVM::DetachCurrentThread");
    }
}

void Application::stop() {
    print_debug("Joining thread");

    if (thread.joinable()) {
        thread.join();
    }

    print_debug("Thread joined");
}

Application *get_native_application(JNIEnv *env, jobject sync_application) {
    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_pointer_field_id = env->GetFieldID(sync_application_class, "syncNativePointer", "J");
    Application *sync = reinterpret_cast<Application *>(env->GetLongField(sync_application, application_pointer_field_id));

    if (sync == nullptr) {
        throw std::runtime_error("sync is nullptr");
    }

    return sync;
}

void Application::receive(std::span<const std::byte> buffer) {
    print_info(std::format("Application received payload of {} bytes", buffer.size()));
    Reader reader(buffer);
    Application_Header header;
    reader.get(&header, sizeof(header));
    switch (header.service) {
    case SERVICE_VIDEO:
        throw std::logic_error("Unimplemented: receiving video frames on Android");
    case SERVICE_FILES: {
        print_info("Received files service message");
        if (header.message_type & MESSAGE_TYPE_REQUEST) {
            if (header.message_type & FILES_FLAG_HOME_DIRECTORY) {
                Directory_Serialiser external_storage_path_serialiser{ external_storage_path };
                constexpr size_t BUFFER_SIZE_INCREMENT = 4'096;
                std::vector<std::byte> buffer{ BUFFER_SIZE_INCREMENT };
                size_t bytes_written = 0;
                while (!external_storage_path_serialiser.complete()) {
                    if (bytes_written == buffer.size()) {
                        buffer.resize(buffer.size() + BUFFER_SIZE_INCREMENT);
                    }
                    Serialisation_State state{ { buffer.begin() + bytes_written, buffer.end() } };
                    external_storage_path_serialiser.write(state);
                    bytes_written += state.bytes_written;
                }
                buffer.resize(bytes_written);
                Application_Header response_header;
                response_header.service = SERVICE_FILES;
                response_header.message_type = static_cast<Message_Type>(MESSAGE_TYPE_RESPONSE | FILES_FLAG_HOME_DIRECTORY);
                send(response_header, buffer);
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

void Application::send(Application_Header header, std::span<const std::byte> payload) {
    std::vector<std::byte> buffer{ payload.size() + sizeof(header) };
    std::memcpy(buffer.data(), &header, sizeof(header));
    std::memcpy(buffer.data() + sizeof(header), payload.data(), payload.size());
    message_manager.send(buffer);
}

void Application::on_connected() {
    frame_manager.reset();
    post_and_await(Jvm_Thread_Message::Call_On_Connected);
    if (frame_manager.has_config_and_video_frame()) {
        frame_manager.send_initial_frames();
    } else {
        print_warn("Application::on_connect: Called but no config or video frames; these should be sent when they arrive");
    }
}

void Application::on_disconnected() {
    post_and_await(Jvm_Thread_Message::Call_On_Disconnected);
}

void Application::on_initial_video_frames() {
    if (connection_manager.connected()) {
        frame_manager.send_initial_frames();
    }
}

void Application::post_and_await(Jvm_Thread_Message message) {
    Jvm_Thread_Waitable waitable;
    waitable.index = next_jvm_thread_waitable_index.fetch_add(1);
    waitable.message = message;

    print_info("post_and_await");

    std::unique_lock lock(jvm_thread_mutex);
    jvm_thread_waitables.push_back(waitable);
    jvm_thread_cv.notify_all();
    jvm_thread_cv.wait(lock, [this, &waitable]() { return std::ranges::none_of(jvm_thread_waitables, [&waitable](const Jvm_Thread_Waitable &existing_waitable) { return existing_waitable == waitable; }); });

    print_info("post_and_await completed");
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleConfigFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint offset, jint size) {
    std::byte *buffer = (std::byte *)env->GetDirectBufferAddress(byte_buffer);
    Application *sync = get_native_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer + offset, buffer + offset + size };
    sync->frame_manager.handle_config_frame(std::move(bytes));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleVideoFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint offset, jint size) {
    std::byte *buffer = (std::byte *)env->GetDirectBufferAddress(byte_buffer);
    Application *sync = get_native_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer + offset, buffer + offset + size };
    sync->frame_manager.handle_video_frame(std::move(bytes));
}
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_initialise(JNIEnv *env, jobject sync_application, jint width, jint height, jint dpi, jstring external_storage_path) {
    print_info("Creating Sync_Native object");

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_field = env->GetFieldID(sync_application_class, "application", "Landroid/app/Application;");
    jobject application = env->GetObjectField(sync_application, application_field);
    Application_Parameters parameters(width, height, dpi);

    const char *external_storage_path_data = env->GetStringUTFChars(external_storage_path, nullptr);
    Application *sync = new Application(env, sync_application, application, parameters, external_storage_path_data);
    env->ReleaseStringUTFChars(external_storage_path, external_storage_path_data);
    Frame_Manager *video_frame_handler = new Frame_Manager(sync);

    jfieldID sync_native_pointer_field_id = env->GetFieldID(sync_application_class, "syncNativePointer", "J");
    env->SetLongField(sync_application, sync_native_pointer_field_id, reinterpret_cast<jlong>(sync));
    jfieldID video_frame_handler_pointer_field_id = env->GetFieldID(sync_application_class, "videoFrameHandlerPointer", "J");
    env->SetLongField(sync_application, video_frame_handler_pointer_field_id, reinterpret_cast<jlong>(video_frame_handler));
}