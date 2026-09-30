#pragma once

#include <vector>
#include <format>

struct Frame_Header {
    uint64_t frame_index = 0;
    int64_t timestamp = 0;

    Frame_Header() = default;
    Frame_Header(uint64_t frame_index, int64_t timestamp);
};

struct Video_Frame {
    std::vector<std::byte> message_buffer;

    Frame_Header header() const;
    Video_Frame(uint64_t frame_index, int64_t timestamp, const std::vector<std::byte> &payload);
    Video_Frame() = default;
    operator bool() const;
    void reset();
};

template <>
struct std::formatter<Video_Frame> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Video_Frame &vf, auto &context) const {
        Frame_Header header = vf.header();
        return std::format_to(context.out(), "{{ frame_index: {}, timestamp: {}, size: {} }}", header.frame_index, header.timestamp, vf.message_buffer.size());
    }
};

struct Frame_Manager {
    struct Application *application = nullptr;
    uint64_t next_frame_index = 0;
    Frame_Manager(struct Application *application);
    bool has_config_and_video_frame() const;
    void send_initial_frames();
    void handle_config_frame(std::vector<std::byte> &&buffer);
    void handle_video_frame(std::vector<std::byte> &&buffer);
    void reset();
private:
    Video_Frame create_video_frame(const std::vector<std::byte> &payload);
    uint64_t get_next_frame_index();
    std::mutex frame_mutex;
    std::vector<std::byte> last_config_frame_buffer;
    std::vector<std::byte> last_video_frame_buffer;
    Video_Frame init_frame;
};