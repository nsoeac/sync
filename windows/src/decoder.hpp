#pragma once

using Renderer_Pointer = struct Renderer *;

namespace Decoding {

struct Message {
    uint64_t frame_index;
    int64_t timestamp;
    std::vector<std::byte> buffer;
    std::span<const std::byte> frame;
};

struct Decoder {
    Renderer_Pointer renderer_ = nullptr;

    Microsoft::WRL::ComPtr<IMFTransform> decoder = create_decoder();
    MFT_INPUT_STREAM_INFO input_stream_info = {};
    MFT_OUTPUT_STREAM_INFO output_stream_info = {};
    MFT_OUTPUT_DATA_BUFFER data_buffer = {};
    static constexpr bool PRINT_DEBUG_STRINGS = false;

    std::mutex mutex;
    bool started = false;

    unsigned width;
    unsigned height;
    unsigned dpi;
    int64_t start_timestamp = INT64_MIN;
    int64_t sample_duration = INT64_MIN;
    bool has_parameter_sets = false;

    std::thread thread;

    Microsoft::WRL::ComPtr<IMFMediaBuffer> media_buffer;
    Microsoft::WRL::ComPtr<IMFSample> output_sample;

    std::vector<Message> cached_messages;
    uint64_t next_frame_index = 0;

    void init(unsigned video_width, unsigned video_height, unsigned video_framerate, Renderer_Pointer renderer);
    void create_texture();
    void process_sample(Microsoft::WRL::ComPtr<IMFSample> sample);
    void process_message(Message &&message);
    void cache_message(Message &&message);
    void decode_frame(std::span<const std::byte> buffer, int64_t timestamp);
    void process_cached_messages();
    static bool is_parameter_sets(std::span<const std::byte> buffer);
    static Microsoft::WRL::ComPtr<IMFSample> create_sample(size_t size, int64_t sample_time, int64_t sample_duration);
    static void copy_payload_to_first_buffer(Microsoft::WRL::ComPtr<IMFSample> sample, std::span<const std::byte> payload);
    static int64_t get_sample_time(int64_t start_timestamp, int64_t end_timestamp); // Timestamps are in nanoseconds, but the result is in hundreds of nanoseconds since the start timestamp.
    static Microsoft::WRL::ComPtr<IMFTransform> create_decoder();
};

}

using Decoder = Decoding::Decoder;