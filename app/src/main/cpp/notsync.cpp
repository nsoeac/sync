#include <jni.h>

#include <android/asset_manager_jni.h>

#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>

#include <thread>
#include <string>
#include <linux/in.h>

#include "utility.hpp"

jobject get_application_from_wrapper(JNIEnv *env, jobject wrapper) {
    print_debug("Getting native wrapper class");
    jclass wrapper_class = env->GetObjectClass(wrapper);
    print_debug("Getting native wrapper class application field");
    jfieldID application_field = env->GetFieldID(wrapper_class, "application", "Lnotsync/notsync/SyncApplication;");
    print_debug("Getting native wrapper application");
    jobject application = env->GetObjectField(wrapper, application_field);
    jobject application_ref = env->NewGlobalRef(application);
    return application_ref;
}

struct Sync {
    static constexpr const char *config_asset_path = "config.txt";
    static constexpr size_t packet_size = 1'384;

    // These objects are given global references.

    jobject wrapper = {}; // notsync/notsync/Wrapper
    jobject application = {}; // notsync/notsync/SyncApplication
    jobject asset_manager = {}; // android/content/res/AssetManager

    AAssetManager *aasset_manager = nullptr;

    JavaVM *java_vm = nullptr;
    std::thread thread;
    JNIEnv *thread_env = nullptr;

    std::thread network_thread;
    int handshake_socket = -1;
    int client_socket = -1;
    std::string port;

    Sync(JNIEnv *env, jobject wrapper_) {
        java_vm = get_java_vm(env);
        wrapper = env->NewGlobalRef(wrapper_);
        application = get_application_from_wrapper(env, wrapper);
        thread = std::thread(&Sync::thread_function, this);
        print_debug("Sync constructor completed");
    }

    ~Sync() {
        print_debug("Deleting global references");

        JNIEnv *env = nullptr;
        java_vm->GetEnv((void **) &env, JNI_VERSION_1_6);
        env->DeleteGlobalRef(wrapper);
        env->DeleteGlobalRef(application);
        env->DeleteGlobalRef(asset_manager);

        print_debug("Sync destructor completed");
    }

    void init_aasset_manager(JNIEnv *env) {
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

    [[nodiscard]] std::vector<std::string> read_config_asset() const {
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
        std::span<const char> config_data = {static_cast<const char *>(config_buffer), config_buffer_size};
        std::vector<std::string> config_lines = read_lines(config_data);

        print_debug("Closing asset");
        AAsset_close(config_asset);

        return config_lines;
    }

    void network_thread_function() {
        print_debug("Network thread started");

        addrinfo hints = {};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_protocol = IPPROTO_UDP;
        hints.ai_flags = AI_PASSIVE;

        print_debug("Creating socket");

        handshake_socket = socket(hints.ai_family, hints.ai_socktype, hints.ai_protocol);
        if (handshake_socket == -1) {
            throw_linux("socket");
        }

        print_debug("Getting address info");

        addrinfo *address_info = nullptr;
        if (getaddrinfo(nullptr, port.c_str(), &hints, &address_info) != 0) {
            throw_linux("getaddrinfo");
        }

        print_debug("Binding socket");

        sockaddr_in address = {};
        std::memcpy(&address, address_info->ai_addr, sizeof(sockaddr_in));
        if (bind(handshake_socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == -1) {
            throw_linux("bind");
        }

        print_debug("Receiving on socket");

        std::vector<std::byte> receive_buffer(packet_size);
        sockaddr source_address = {};
        socklen_t source_address_size = sizeof(sockaddr);
        int recvfrom_result = recvfrom(handshake_socket, receive_buffer.data(), receive_buffer.size(), 0, &source_address, &source_address_size);
        if (recvfrom_result > 0) {
            print_debug("Received %d bytes", recvfrom_result);
        } else if (recvfrom_result == 0) {
            throw std::runtime_error("Did not expect socket shutdown");
        } else {
            throw_linux("recvfrom");
        }

        print_debug("Creating client socket");

        addrinfo client_hints = hints;
        client_hints.ai_flags = 0;
        client_socket = socket(client_hints.ai_family, client_hints.ai_socktype, client_hints.ai_protocol);
        if (client_socket == -1) {
            throw_linux("socket");
        }

        print_debug("Connecting client socket");

        if (connect(client_socket, &source_address, sizeof(source_address)) == -1) {
            throw_linux("connect");
        }

        print_debug("Getting client socket local address");

        sockaddr_in sockname = {};
        socklen_t sockname_length = sizeof(sockname);
        if (getsockname(client_socket, reinterpret_cast<sockaddr *>(&sockname), &sockname_length) != 0) {
            throw_linux("getsockname");
        }

        if (sockname.sin_family != AF_INET) {
            throw std::runtime_error("Expected IPv4 address");
        }

        std::vector<char> sockname_string(INET_ADDRSTRLEN);
        if (inet_ntop(client_hints.ai_family, &sockname_length, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
            throw_linux("inet_ntop");
        }

        print_debug("Client socket local address is %s", sockname_string.data());

        short local_port = ntohs(sockname.sin_port);
        print_debug("Sending local port %hd", local_port);

        if (send(client_socket, &local_port, sizeof(local_port), 0) == -1) {
            throw_linux("send");
        }

        print_debug("Closing socket");

        if (close(handshake_socket) == -1) {
            throw_linux("close");
        }
    }

    void thread_function() {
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
        if ((port_long > 0) && (port_long < 65536)) {
            port = config_lines[0];
            print_debug("Configured port is %s", port.c_str());
        } else {
            throw_jni_runtime(thread_env, std::format("Unexpected port {}", port));
        }

        network_thread = std::thread(&Sync::network_thread_function, this);

        if (java_vm->DetachCurrentThread() == JNI_OK) {
            print_debug("Thread detached");
        } else {
            print_error("Failed to detach thread");
            throw_jni(thread_env, "JavaVM::DetachCurrentThread");
        }

        print_error("Thread finished");
    }

    void stop() {
        print_debug("Joining thread");

        if (thread.joinable()) {
            thread.join();
        }

        if (network_thread.joinable()) {
            network_thread.join();
        }

        print_debug("Thread joined");
    }

};

Sync *get_sync_pointer(JNIEnv *env, jobject wrapper) {
    print_debug("Getting pointer to Sync struct");
    jclass object_class = env->GetObjectClass(wrapper);
    jfieldID field_id = env->GetFieldID(object_class, "pointer", "J");
    int64_t pointer = env->GetLongField(wrapper, field_id);
    Sync *sync = reinterpret_cast<Sync *>(pointer);
    return sync;
}

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_Wrapper_callIntoManagedCode(JNIEnv *env, jobject wrapper) {
    print_error("Accessing object class");
    auto object_class = env->GetObjectClass(wrapper);
    print_error("Getting managed code method ID");
    auto managed_code_method = env->GetMethodID(object_class, "managedCodeFunction", "()V");
    print_error("Calling into managed code");
    env->CallVoidMethod(wrapper, managed_code_method);
    print_error("Returning");
}
extern "C" JNIEXPORT jlong JNICALL Java_notsync_notsync_Wrapper_externalStart(JNIEnv *env, jobject wrapper) {
    print_debug("Allocating Sync struct");
    Sync *sync = new Sync(env, wrapper);
    return reinterpret_cast<int64_t>(sync);
}

extern "C" JNIEXPORT void JNICALL Java_notsync_notsync_Wrapper_externalStop(JNIEnv *env, jobject wrapper) {
    Sync *sync = get_sync_pointer(env, wrapper);
    sync->stop();
    sync->~Sync();
    free(sync);
}