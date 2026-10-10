#include "frame_manager.hpp"

#include "application.hpp"
#include "utility.hpp"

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

void Frame_Manager::reset() {
    next_frame_index = 0;
    last_config_frame_buffer.clear();
    last_video_frame_buffer.clear();
}

Frame_Manager::Frame_Manager(Application *application) : application(application) {
    init_frame.message_buffer.resize(sizeof(Frame_Header) + sizeof(Init_Frame_Data));
    Frame_Header init_header(-1, 0);
    Init_Frame_Data init_payload(application->parameters.width, application->parameters.height, application->parameters.dpi);
    std::memcpy(init_frame.message_buffer.data() + 0, &init_header, sizeof(Frame_Header));
    std::memcpy(init_frame.message_buffer.data() + sizeof(Frame_Header), &init_payload, sizeof(Init_Frame_Data));
}

Video_Frame Frame_Manager::create_video_frame(const std::vector<std::byte> &payload) {
    auto time = std::chrono::high_resolution_clock::now().time_since_epoch();
    int64_t timestamp = std::chrono::duration_cast<std::chrono::nanoseconds>(time).count();
    Video_Frame video_frame = Video_Frame(get_next_frame_index(), timestamp, payload);
    return video_frame;
}

void Frame_Manager::handle_config_frame(std::vector<std::byte> &&buffer) {
    std::scoped_lock lock(frame_mutex);

    bool has_config_and_video_frame_before = has_config_and_video_frame();

    last_config_frame_buffer = std::move(buffer);
    Video_Frame frame = create_video_frame(last_config_frame_buffer);
    print_debug(std::format("Sending config frame {}", frame));
    Application_Header header = {};
    header.service = SERVICE_VIDEO;
    application->send(header, frame.message_buffer);

    if (has_config_and_video_frame() && !has_config_and_video_frame_before) {
        application->on_initial_video_frames();
    }
}

void Frame_Manager::handle_video_frame(std::vector<std::byte> &&buffer) {
    std::scoped_lock lock(frame_mutex);

    bool has_config_and_video_frame_before = has_config_and_video_frame();

    last_video_frame_buffer = std::move(buffer);
    Video_Frame frame = create_video_frame(last_video_frame_buffer);
    print_debug(std::format("Sending video frame {}", frame));
    Application_Header header = {};
    header.service = SERVICE_VIDEO;
    application->send(header, frame.message_buffer);

    if (has_config_and_video_frame() && !has_config_and_video_frame_before) {
        application->on_initial_video_frames();
    }
}

bool Frame_Manager::has_config_and_video_frame() const {
    return !last_config_frame_buffer.empty() && !last_video_frame_buffer.empty();
}

void Frame_Manager::send_initial_frames() {
    assert(has_config_and_video_frame());

    Application_Header header = {};
    header.service = SERVICE_VIDEO;

    print_debug(std::format("Sending initial frame ({} bytes)", init_frame.message_buffer.size()));
    application->send(header, init_frame.message_buffer);
    Video_Frame config_frame = create_video_frame(last_config_frame_buffer);
    print_debug(std::format("Sending config frame ({} bytes with {} of data)", config_frame.message_buffer.size(), last_config_frame_buffer.size()));
    application->send(header, config_frame.message_buffer);
    Video_Frame video_frame = create_video_frame(last_video_frame_buffer);
    print_debug(std::format("Sending video frame ({} bytes with {} of data)", video_frame.message_buffer.size(), last_video_frame_buffer.size()));
    application->send(header, video_frame.message_buffer);
}