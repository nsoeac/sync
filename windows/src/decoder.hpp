#pragma once

#include "renderer/renderer.hpp"
#include "declaration.hpp"

#include <common/log/log.hpp>

namespace Decoding {

struct Header {
    uint64_t frame_index;
    int64_t timestamp;
};

struct Message {
    Header header;
    std::vector<std::byte> buffer;
};

namespace detail {

inline constexpr char DECODER_MODULE_NAME[] = "Decoder";
inline constexpr Log_Level LOG_LEVEL = Log_Level::Debug;

}

struct Decoder : Module_Logger<detail::DECODER_MODULE_NAME, detail::LOG_LEVEL> {
    Decoder(Application *application);
    void post_message(std::span<const std::byte> buffer);
    void process_messages();
    std::optional<NV12_Render_State> render_state;
private:
    Application *application;

    Microsoft::WRL::ComPtr<IMFTransform> decoder;
    MFT_INPUT_STREAM_INFO input_stream_info = {};
    MFT_OUTPUT_STREAM_INFO output_stream_info = {};
    MFT_OUTPUT_DATA_BUFFER data_buffer = {};
    unsigned width = UINT_MAX;
    unsigned height = UINT_MAX;
    unsigned dpi = UINT_MAX;
    int64_t start_timestamp = INT64_MIN;
    int64_t sample_duration = INT64_MIN;
    bool has_parameter_sets = false;

    Microsoft::WRL::ComPtr<IMFMediaBuffer> media_buffer;
    Microsoft::WRL::ComPtr<IMFSample> output_sample;

    std::vector<Message> cached_messages;
    uint64_t next_frame_index = static_cast<uint64_t>(-1);

    std::mutex queue_mutex;
    std::vector<Message> queue;
    bool started() const;
    void init(unsigned video_width, unsigned video_height, unsigned video_framerate);
    std::vector<Message> get_messages();
    void create_texture();
    void process_sample(Microsoft::WRL::ComPtr<IMFSample> sample);
    void decode_frame(std::span<const std::byte> buffer, int64_t timestamp);
    void process_cached_messages();
};

}

template <>
struct std::formatter<Decoding::Header> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    constexpr auto format(const Decoding::Header &header, std::format_context &context) const {
        return std::format_to(context.out(), "{{ frame_index: {}, timestamp: {} }}", header.frame_index, header.timestamp);
    }
};

using Decoder = Decoding::Decoder;