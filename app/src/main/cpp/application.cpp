#include "application.hpp"

#include <thread>
#include <format>
#include <chrono>

#include "connection.hpp"
#include "utility.hpp"

Application::Application(JNIEnv *env, jobject sync_application_, jobject application_) :
    message_manager(this, &connection),
    connection(&message_manager) {
    java_vm = get_java_vm(env);
    sync_application = env->NewGlobalRef(sync_application_);
    application = env->NewGlobalRef(application_);
    thread = std::thread(&Application::thread_function, this);
    print_debug("Sync constructor completed");
}

Application::~Application() {
    print_debug("Deleting global references");

    JNIEnv *env = nullptr;
    java_vm->GetEnv((void **) &env, JNI_VERSION_1_6);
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

[[nodiscard]] std::vector<std::string> Application::read_config_asset() const {
    print_debug("Opening asset");
    AAsset *config_asset = AAssetManager_open(aasset_manager, config_asset_path, AASSET_MODE_BUFFER);

    if (config_asset == nullptr) {
        print_error("Failed to open asset");
        throw_jni(thread_env, "AAssetManager_open");
    }

    print_debug("Getting asset buffer");
    const void *config_buffer = AAsset_getBuffer(config_asset);

    if (config_buffer == nullptr) {
        print_error("Failed to get asset buffer");
        throw_jni(thread_env, "AAsset_getBuffer");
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

    if (java_vm->AttachCurrentThread(&thread_env, nullptr) == JNI_OK) {
        print_debug("Thread attached");
    } else {
        print_error("Failed to attach thread");
        throw_jni(thread_env, "JavaVM::AttachCurrentThread");
    }

    init_aasset_manager(thread_env);
    std::vector<std::string> config_lines = read_config_asset();
    long port_long = std::strtol(config_lines[0].c_str(), nullptr, 10);
    std::string port;
    if ((port_long > 0) && (port_long < 65536)) {
        port = config_lines[0];
        print_debug("Configured port is %s", port.c_str());
    } else {
        throw_jni_runtime(thread_env, std::format("Unexpected port {}", port));
    }

    Connection_Settings connection_settings;
    connection_settings.server = true;
    connection_settings.port = port;
    connection.start(connection_settings);

    if (java_vm->DetachCurrentThread() == JNI_OK) {
        print_debug("Thread detached");
    } else {
        print_error("Failed to detach thread");
        throw_jni(thread_env, "JavaVM::DetachCurrentThread");
    }

    print_error("Thread finished");
}

void Application::stop() {
    print_debug("Joining thread");

    if (thread.joinable()) {
        thread.join();
    }

    print_debug("Thread joined");
}

struct Frame_Header {
    uint64_t frame_index = 0;
    int64_t timestamp = 0;

    Frame_Header() = default;

    Frame_Header(uint64_t frame_index, int64_t timestamp) :
        frame_index(frame_index),
        timestamp(timestamp) {}
};

struct Video_Frame {
    std::vector<std::byte> message_buffer;

    Frame_Header header() const {
        if (message_buffer.size() < sizeof(Frame_Header)) {
            throw std::runtime_error("Can't get Frame_Header from a message_buffer that's smaller than it");
        }

        Frame_Header header;
        std::memcpy(&header, message_buffer.data(), sizeof(Frame_Header));
        return header;
    }

    Video_Frame(uint64_t frame_index, int64_t timestamp, const std::vector<std::byte> &payload) {
        Frame_Header header(frame_index, timestamp);
        size_t message_buffer_size = sizeof(Frame_Header) + payload.size();
        message_buffer.resize(message_buffer_size);
        std::memcpy(message_buffer.data(), &header, sizeof(Frame_Header));
        std::ranges::copy(payload, message_buffer.begin() + sizeof(Frame_Header));
    }

    Video_Frame() = default;
};

struct Video_Frame_Handler {
    Application *sync = nullptr;
    uint64_t next_frame_index = 0;
    Video_Frame last_config_frame;

    uint64_t get_next_frame_index() {
        uint64_t frame_index = next_frame_index;
        next_frame_index++;
        return frame_index;
    }

    Video_Frame_Handler(Application *sync) : sync(sync) {}

    Video_Frame create_video_frame(std::vector<std::byte> &&payload) {
        auto time = std::chrono::high_resolution_clock::now().time_since_epoch();
        int64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>(time).count();
        Video_Frame video_frame = Video_Frame(get_next_frame_index(), timestamp, std::move(payload));
        return video_frame;
    }

    void handle_config_frame(std::vector<std::byte> &&buffer) {
        print_debug("Video Frame Handler got a config frame with %zu bytes", buffer.size());
        Video_Frame video_frame = create_video_frame(std::move(buffer));

        sync->message_manager.send(std::move(video_frame.message_buffer));

        last_config_frame = std::move(video_frame);
    }

    void handle_video_frame(std::vector<std::byte> &&buffer) {
        print_debug("Video Frame Handler got a video frame with %zu bytes", buffer.size());
        Video_Frame video_frame = create_video_frame(std::move(buffer));
        sync->message_manager.send(std::move(video_frame.message_buffer));
    }
};

// TODO: Repurpose this when making the first call into managed code.
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_callIntoManagedCode(JNIEnv *env, jobject wrapper) {
    auto object_class = env->GetObjectClass(wrapper);
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    env->CallVoidMethod(wrapper, managed_code_method);
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_allocateObjects(JNIEnv *env, jobject sync_application) {
    print_info("Creating Sync_Native object");

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_field = env->GetFieldID(sync_application_class, "application", "Landroid/app/Application;");
    jobject application = env->GetObjectField(sync_application, application_field);
    Application *sync = new Application(env, sync_application, application);
    Video_Frame_Handler *video_frame_handler = new Video_Frame_Handler(sync);

    jfieldID sync_native_pointer_field_id = env->GetFieldID(sync_application_class, "syncNativePointer", "J");
    env->SetLongField(sync_application, sync_native_pointer_field_id, reinterpret_cast<jlong>(sync));
    jfieldID video_frame_handler_pointer_field_id = env->GetFieldID(sync_application_class, "videoFrameHandlerPointer", "J");
    env->SetLongField(sync_application, video_frame_handler_pointer_field_id, reinterpret_cast<jlong>(video_frame_handler));
}

Video_Frame_Handler *get_video_frame_handler(JNIEnv *env, jobject sync_application) {
    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID video_frame_handler_pointer_field_id = env->GetFieldID(sync_application_class, "videoFrameHandlerPointer", "J");
    Video_Frame_Handler *video_frame_handler = reinterpret_cast<Video_Frame_Handler *>(env->GetLongField(sync_application, video_frame_handler_pointer_field_id));

    if (video_frame_handler == nullptr) {
        throw std::runtime_error("video_frame_handler is nullptr");
    }

    return video_frame_handler;
}

void Application::handle_payload(std::span<const std::byte> message_payload) {
    // TODO.
}

void Application::on_connect() {
    // TODO: Send parameter sets and a frame.
}

// TODO: There should be some intermediate object that handles keeping the config frames and resending them when there's a disconnect.
// This would make it so that there doesn't need to be some callback that asks managed code for a buffer that it needs to keep around.
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleConfigFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint size) {
    print_info("Got %d config frame bytes", size);

    std::byte *buffer = (std::byte *) env->GetDirectBufferAddress(byte_buffer);

    Video_Frame_Handler *vfh = get_video_frame_handler(env, sync_application);
    std::vector<std::byte> bytes = { buffer, buffer + size };
    vfh->handle_config_frame(std::move(bytes));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleVideoFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint size) {
    // print_info("Got %d video frame bytes", size);

    std::byte *buffer = (std::byte *) env->GetDirectBufferAddress(byte_buffer);

    Video_Frame_Handler *vfh = get_video_frame_handler(env, sync_application);
    std::vector<std::byte> bytes = { buffer, buffer + size };
    vfh->handle_video_frame(std::move(bytes));
}