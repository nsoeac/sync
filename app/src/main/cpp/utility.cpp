#include "utility.hpp"

void logcat_print(android_LogPriority priority, std::string_view string) {
    constexpr const char* tag = "sync_native";
    __android_log_print(priority, tag, "%s", string.data());
}

void print_error(std::string_view string) {
    logcat_print(ANDROID_LOG_ERROR, string);
}

void print_warn(std::string_view string) {
    logcat_print(ANDROID_LOG_WARN, string);
}

void print_info(std::string_view string) {
    logcat_print(ANDROID_LOG_INFO, string);
}

void print_debug(std::string_view string) {
    logcat_print(ANDROID_LOG_DEBUG, string);
}

void print_verbose(std::string_view string) {
    logcat_print(ANDROID_LOG_VERBOSE, string);
}

static jclass get_runtime_exception_class(JNIEnv* env) {
    jclass clazz = env->FindClass("java/lang/RuntimeException");

    if (clazz == jclass{}) {
        throw std::runtime_error("JNIEnv::FindClass failed");
    }

    return clazz;
}

void throw_jni(JNIEnv *env, std::string_view function_name) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("{} failed", function_name);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void throw_jni_runtime(JNIEnv* env, std::string_view reason) {
    jclass runtime_exception_class = get_runtime_exception_class(env);
    std::string message = std::format("Runtime error occurred: {}", reason);
    env->ThrowNew(runtime_exception_class, message.c_str());
}

void throw_linux(std::string_view function_name) {
    throw std::runtime_error(std::format("Linux error {} occurred while calling {}: {}", errno, function_name, strerror(errno)));
}

JavaVM *get_java_vm(JNIEnv *env) {
    JavaVM *java_vm = nullptr;
    if (env->GetJavaVM(&java_vm)) {
        jclass runtime_exception_class = get_runtime_exception_class(env);
        env->ThrowNew(runtime_exception_class, "Could not get JavaVM");
    }

    return java_vm;
}

[[nodiscard]] std::vector<std::string> read_lines(std::span<const char> buffer) {
    std::vector<std::string> lines;
    std::span<const char>::iterator read_head = buffer.begin();
    while (read_head != buffer.end()) {
        std::span<const char>::iterator line_start = read_head;
        read_head = std::ranges::find_if(line_start, buffer.end(), [](char character) { return (character == '\r') || (character == '\n'); });
        lines.emplace_back(line_start, read_head);
        if (read_head != buffer.end()) {
            if (*read_head == '\r') {
                ++read_head;
                if ((read_head != buffer.end()) && (*read_head == '\n')) {
                    ++read_head;
                }
            } else if (*read_head == '\n') {
                ++read_head;
            }
        }
    }
    return lines;
}

[[nodiscard]] std::string get_media_type_mode_string(uint32_t mode) {
    switch (mode) {
        case AMediaCodecSupportedMediaType::FLAG_ENCODER | AMediaCodecSupportedMediaType::FLAG_DECODER:
            return "Codec";
        case AMediaCodecSupportedMediaType::FLAG_DECODER:
            return "Decoder";
        case AMediaCodecSupportedMediaType::FLAG_ENCODER:
            return "Encoder";
        case 0:
            return "None";
        default:
            return std::format("Unexpected value {}", mode);
    }
}

[[nodiscard]] std::string stringify_siocgifflags(unsigned flags) {
    std::string string;
    if (flags & IFF_UP) {
        if (string.empty()) string = "IFF_UP"; else string += std::format(", {}", "IFF_UP");
        flags &= ~IFF_UP;
    }
    if (flags & IFF_BROADCAST) {
        if (string.empty()) string = "IFF_BROADCAST"; else string += std::format(", {}", "IFF_BROADCAST");
        flags &= ~IFF_BROADCAST;
    }
    if (flags & IFF_DEBUG) {
        if (string.empty()) string = "IFF_DEBUG"; else string += std::format(", {}", "IFF_DEBUG");
        flags &= ~IFF_DEBUG;
    }
    if (flags & IFF_LOOPBACK) {
        if (string.empty()) string = "IFF_LOOPBACK"; else string += std::format(", {}", "IFF_LOOPBACK");
        flags &= ~IFF_LOOPBACK;
    }
    if (flags & IFF_POINTOPOINT) {
        if (string.empty()) string = "IFF_POINTOPOINT"; else string += std::format(", {}", "IFF_POINTOPOINT");
        flags &= ~IFF_POINTOPOINT;
    }
    if (flags & IFF_RUNNING) {
        if (string.empty()) string = "IFF_RUNNING"; else string += std::format(", {}", "IFF_RUNNING");
        flags &= ~IFF_RUNNING;
    }
    if (flags & IFF_NOARP) {
        if (string.empty()) string = "IFF_NOARP"; else string += std::format(", {}", "IFF_NOARP");
        flags &= ~IFF_NOARP;
    }
    if (flags & IFF_PROMISC) {
        if (string.empty()) string = "IFF_PROMISC"; else string += std::format(", {}", "IFF_PROMISC");
        flags &= ~IFF_PROMISC;
    }
    if (flags & IFF_NOTRAILERS) {
        if (string.empty()) string = "IFF_NOTRAILERS"; else string += std::format(", {}", "IFF_NOTRAILERS");
        flags &= ~IFF_NOTRAILERS;
    }
    if (flags & IFF_ALLMULTI) {
        if (string.empty()) string = "IFF_ALLMULTI"; else string += std::format(", {}", "IFF_ALLMULTI");
        flags &= ~IFF_ALLMULTI;
    }
    if (flags & IFF_MASTER) {
        if (string.empty()) string = "IFF_MASTER"; else string += std::format(", {}", "IFF_MASTER");
        flags &= ~IFF_MASTER;
    }
    if (flags & IFF_SLAVE) {
        if (string.empty()) string = "IFF_SLAVE"; else string += std::format(", {}", "IFF_SLAVE");
        flags &= ~IFF_SLAVE;
    }
    if (flags & IFF_MULTICAST) {
        if (string.empty()) string = "IFF_MULTICAST"; else string += std::format(", {}", "IFF_MULTICAST");
        flags &= ~IFF_MULTICAST;
    }
    if (flags & IFF_PORTSEL) {
        if (string.empty()) string = "IFF_PORTSEL"; else string += std::format(", {}", "IFF_PORTSEL");
        flags &= ~IFF_PORTSEL;
    }
    if (flags & IFF_AUTOMEDIA) {
        if (string.empty()) string = "IFF_AUTOMEDIA"; else string += std::format(", {}", "IFF_AUTOMEDIA");
        flags &= ~IFF_AUTOMEDIA;
    }
    if (flags & IFF_DYNAMIC) {
        if (string.empty()) string = "IFF_DYNAMIC"; else string += std::format(", {}", "IFF_DYNAMIC");
        flags &= ~IFF_DYNAMIC;
    }
    if (flags & IFF_LOWER_UP) {
        if (string.empty()) string = "IFF_LOWER_UP"; else string += std::format(", {}", "IFF_LOWER_UP");
        flags &= ~IFF_LOWER_UP;
    }
    if (flags & IFF_DORMANT) {
        if (string.empty()) string = "IFF_DORMANT"; else string += std::format(", {}", "IFF_DORMANT");
        flags &= ~IFF_DORMANT;
    }
    if (flags & IFF_ECHO) {
        if (string.empty()) string = "IFF_ECHO"; else string += std::format(", {}", "IFF_ECHO");
        flags &= ~IFF_ECHO;
    }
    return string;
}