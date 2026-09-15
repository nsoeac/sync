#pragma once

#include <vector>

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
};

struct Frame_Manager {
    struct Application *sync = nullptr;
    uint64_t next_frame_index = 0;

    std::mutex frame_mutex;
    std::vector<std::byte> last_config_frame_buffer;
    std::vector<std::byte> last_video_frame_buffer;
    Video_Frame init_frame;

    uint64_t get_next_frame_index();
    Frame_Manager(struct Application *sync);
    Video_Frame create_video_frame(const std::vector <std::byte> &payload);
    bool has_config_and_video_frame() const;
    void send_initial_frames();
    void handle_config_frame(std::vector<std::byte> &&buffer);
    void handle_video_frame(std::vector<std::byte> &&buffer);
};