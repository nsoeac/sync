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
};

struct Frame_Manager {
    struct Application *sync = nullptr;
    uint64_t next_frame_index = 0;
    Video_Frame last_config_frame;

    uint64_t get_next_frame_index();
    Frame_Manager(struct Application *sync);
    Video_Frame create_video_frame(std::vector<std::byte> &&payload);
    void handle_config_frame(std::vector<std::byte> &&buffer);
    void handle_video_frame(std::vector<std::byte> &&buffer);
};