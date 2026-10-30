#include "utility.hpp"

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