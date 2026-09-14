#include "frame_manager.hpp"

#include "application.hpp"

Frame_Header::Frame_Header(uint64_t frame_index, int64_t timestamp) : frame_index(frame_index), timestamp(timestamp) {}

Frame_Header Video_Frame::header() const {
    if (message_buffer.size() < sizeof(Frame_Header)) {
        throw std::runtime_error("Can't get Frame_Header from a message_buffer that's smaller than it");
    }

    Frame_Header header;
    std::memcpy(&header, message_buffer.data(), sizeof(Frame_Header));
    return header;
}

Video_Frame::Video_Frame(uint64_t frame_index, int64_t timestamp, const std::vector <std::byte> &payload) {
    Frame_Header header(frame_index, timestamp);
    size_t message_buffer_size = sizeof(Frame_Header) + payload.size();
    message_buffer.resize(message_buffer_size);
    std::memcpy(message_buffer.data(), &header, sizeof(Frame_Header));
    std::ranges::copy(payload, message_buffer.begin() + sizeof(Frame_Header));
}

uint64_t Frame_Manager::get_next_frame_index() {
    uint64_t frame_index = next_frame_index;
    next_frame_index++;
    return frame_index;
}

Frame_Manager::Frame_Manager(Application *sync) : sync(sync) {}

Video_Frame Frame_Manager::create_video_frame(std::vector <std::byte> &&payload) {
    auto time = std::chrono::high_resolution_clock::now().time_since_epoch();
    int64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>(time).count();
    Video_Frame video_frame = Video_Frame(get_next_frame_index(), timestamp, std::move(payload));
    return video_frame;
}

void Frame_Manager::handle_config_frame(std::vector <std::byte> &&buffer) {
    print_debug("Video Frame Handler got a config frame with %zu bytes", buffer.size());
    Video_Frame video_frame = create_video_frame(std::move(buffer));

    sync->message_manager.send(std::move(video_frame.message_buffer));

    last_config_frame = std::move(video_frame);
}

void Frame_Manager::handle_video_frame(std::vector <std::byte> &&buffer) {
    print_debug("Video Frame Handler got a video frame with %zu bytes", buffer.size());
    Video_Frame video_frame = create_video_frame(std::move(buffer));
    sync->message_manager.send(std::move(video_frame.message_buffer));
}