#include "utility.hpp"

#include <android/log.h>
#include <media/NdkMediaCodecStore.h>

#include <format>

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