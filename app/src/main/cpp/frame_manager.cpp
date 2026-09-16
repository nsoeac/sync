#include "frame_manager.hpp"

#include "application.hpp"

struct Init_Frame_Data {
    int width;
    int height;
    int dpi;

    Init_Frame_Data(int width, int height, int dpi) : width(width), height(height), dpi(dpi) {}
};

Frame_Header::Frame_Header(uint64_t frame_index, int64_t timestamp) : frame_index(frame_index), timestamp(timestamp) {}

Frame_Header Video_Frame::header() const {
    if (message_buffer.size() < sizeof(Frame_Header)) {
        throw std::runtime_error("Can't get Frame_Header from a message_buffer that's smaller than it");
    }

    Frame_Header header;
    std::memcpy(&header, message_buffer.data(), sizeof(Frame_Header));
    return header;
}

Video_Frame::Video_Frame(uint64_t frame_index, int64_t timestamp, const std::vector<std::byte> &payload) {
    // TODO: Use a Writer.

    Frame_Header header(frame_index, timestamp);
    size_t message_buffer_size = sizeof(Frame_Header) + payload.size();
    message_buffer.resize(message_buffer_size);
    std::memcpy(message_buffer.data(), &header, sizeof(Frame_Header));
    std::ranges::copy(payload, message_buffer.begin() + sizeof(Frame_Header));
}
Video_Frame::operator bool() const {
    return !message_buffer.empty();
}

uint64_t Frame_Manager::get_next_frame_index() {
    uint64_t frame_index = next_frame_index;
    next_frame_index++;
    return frame_index;
}

Frame_Manager::Frame_Manager(Application *sync) : sync(sync) {
    init_frame.message_buffer.resize(sizeof(Frame_Header) + sizeof(Init_Frame_Data));
    Frame_Header init_header(-1, 0);
    Init_Frame_Data init_payload(sync->parameters.width, sync->parameters.height, sync->parameters.dpi);
    std::memcpy(init_frame.message_buffer.data() + 0, &init_header, sizeof(Frame_Header));
    std::memcpy(init_frame.message_buffer.data() + sizeof(Frame_Header), &init_payload, sizeof(Init_Frame_Data));
}

Video_Frame Frame_Manager::create_video_frame(const std::vector<std::byte> &payload) {
    auto time = std::chrono::high_resolution_clock::now().time_since_epoch();
    int64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>(time).count();
    Video_Frame video_frame = Video_Frame(get_next_frame_index(), timestamp, payload);
    print_debug("%s", std::format("{}", video_frame).c_str());
    return video_frame;
}

void Frame_Manager::handle_config_frame(std::vector<std::byte> &&buffer) {
    print_debug("Video Frame Handler got a config frame with %zu bytes", buffer.size());

    std::scoped_lock lock(frame_mutex);
    last_config_frame_buffer = std::move(buffer);

    std::string last_config_frame_bytes;
    last_config_frame_bytes.reserve(1024);
    auto out_it = last_config_frame_bytes.begin();
    for (std::byte b : last_config_frame_buffer) {
        out_it = std::format_to(out_it, "{:02x} ", std::to_integer<int>(b));
    }

    print_error("Config frame bytes: %s", last_config_frame_bytes.c_str());

    if (sync->connection.connected) {
        Video_Frame frame = create_video_frame(last_config_frame_buffer);
        sync->message_manager.send(std::move(frame.message_buffer));
    }
}

void Frame_Manager::handle_video_frame(std::vector<std::byte> &&buffer) {
    print_verbose("Video Frame Handler got a video frame with %zu bytes", buffer.size());

    std::scoped_lock lock(frame_mutex);
    last_video_frame_buffer = std::move(buffer);
    if (sync->connection.connected) {
        Video_Frame frame = create_video_frame(last_video_frame_buffer);
        sync->message_manager.send(std::move(frame.message_buffer));
    }
}

bool Frame_Manager::has_config_and_video_frame() const {
    return !last_config_frame_buffer.empty() && !last_video_frame_buffer.empty();
}

void Frame_Manager::send_initial_frames() {
    assert(sync->connection.connected);
    assert(has_config_and_video_frame());

    print_debug("Sending initial frame (%zu bytes)", init_frame.message_buffer.size());
    sync->message_manager.send(std::vector<std::byte>(init_frame.message_buffer));
    Video_Frame config_frame = create_video_frame(last_config_frame_buffer);
    print_debug("Sending config frame (%zu bytes with %zu of data)", config_frame.message_buffer.size(), last_config_frame_buffer.size());
    sync->message_manager.send(std::move(config_frame.message_buffer));
    Video_Frame video_frame = create_video_frame(last_video_frame_buffer);
    print_debug("Sending video frame (%zu bytes with %zu of data)", video_frame.message_buffer.size(), last_video_frame_buffer.size());
    sync->message_manager.send(std::move(video_frame.message_buffer));
}