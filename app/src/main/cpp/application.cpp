#include "application.hpp"

#include "connection.hpp"
#include "utility.hpp"
#include "frame_manager.hpp"

#include <thread>
#include <format>
#include <chrono>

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

Application::Application(JNIEnv *env, jobject sync_application_, jobject application_, Application_Parameters parameters_) :
    message_manager(this, &connection),
    connection(&message_manager),
    frame_manager(this),
    parameters(parameters_) {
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

Application *get_native_application(JNIEnv *env, jobject sync_application) {
    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_pointer_field_id = env->GetFieldID(sync_application_class, "syncNativePointer", "J");
    Application *sync = reinterpret_cast<Application *>(env->GetLongField(sync_application, application_pointer_field_id));

    if (sync == nullptr) {
        throw std::runtime_error("sync is nullptr");
    }

    return sync;
}

void Application::handle_payload(std::span<const std::byte> message_payload) {
    throw std::runtime_error("Application::handle_payload: Unimplemented");
    // TODO.
}

void Application::on_connect() {
    assert(connection.connected);

    if (frame_manager.has_config_and_video_frame()) {
        frame_manager.send_initial_frames();
    }
}

// TODO: There should be some intermediate object that handles keeping the config frames and resending them when there's a disconnect.
// This would make it so that there doesn't need to be some callback that asks managed code for a buffer that it needs to keep around.
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleConfigFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint size) {
    print_info("Got %d config frame bytes", size);

    std::byte *buffer = (std::byte *) env->GetDirectBufferAddress(byte_buffer);

    Application *sync = get_native_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer, buffer + size };
    sync->frame_manager.handle_config_frame(std::move(bytes));
}

extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_handleVideoFrame(JNIEnv *env, jobject sync_application, jobject byte_buffer, jint size) {
    // print_info("Got %d video frame bytes", size);

    std::byte *buffer = (std::byte *) env->GetDirectBufferAddress(byte_buffer);

    Application *sync = get_native_application(env, sync_application);
    std::vector<std::byte> bytes = { buffer, buffer + size };
    sync->frame_manager.handle_video_frame(std::move(bytes));
}
extern "C" JNIEXPORT void JNICALL Java_sync_sync_SyncApplication_initialise(JNIEnv *env, jobject sync_application, jint width, jint height, jint dpi) {
    print_info("Creating Sync_Native object");

    jclass sync_application_class = env->GetObjectClass(sync_application);
    jfieldID application_field = env->GetFieldID(sync_application_class, "application", "Landroid/app/Application;");
    jobject application = env->GetObjectField(sync_application, application_field);
    Application_Parameters parameters(width, height, dpi);
    Application *sync = new Application(env, sync_application, application, parameters);
    Frame_Manager *video_frame_handler = new Frame_Manager(sync);

    jfieldID sync_native_pointer_field_id = env->GetFieldID(sync_application_class, "syncNativePointer", "J");
    env->SetLongField(sync_application, sync_native_pointer_field_id, reinterpret_cast<jlong>(sync));
    jfieldID video_frame_handler_pointer_field_id = env->GetFieldID(sync_application_class, "videoFrameHandlerPointer", "J");
    env->SetLongField(sync_application, video_frame_handler_pointer_field_id, reinterpret_cast<jlong>(video_frame_handler));
}