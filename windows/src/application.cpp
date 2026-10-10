#include "application.hpp"

#include "lib/lib.hpp"

Decoding::Message Application::create_decoding_message(Saved_Message &&saved_message) {
    Decoding::Message decoding_message = {};
    decoding_message.buffer = std::move(saved_message.buffer);
    decoding_message.frame = std::span(decoding_message.buffer.begin() + sizeof(Header), decoding_message.buffer.end());
    decoding_message.frame_index = saved_message.header.frame_index;
    decoding_message.timestamp = saved_message.header.timestamp;
    return decoding_message;
}

Message Application::create_message(std::span<const std::byte> message_buffer) {
    assert(message_buffer.size() >= sizeof(Header));

    Message message;
    message.buffer = message_buffer;
    std::memcpy(&message.header, message.buffer.data(), sizeof(Header));
    message.contents = std::span(message.buffer.data() + sizeof(Header), message.buffer.data() + message.buffer.size());
    return message;
}

void Application::on_connected() {
    std::println("Connected; requesting files");
    Application_Header header;
    header.service = SERVICE_FILES;
    header.message_type = static_cast<Message_Type>(MESSAGE_TYPE_REQUEST | FILES_FLAG_HOME_DIRECTORY);
    send(header, {});
}

Saved_Message Application::create_saved_message(Message message) {
    Saved_Message saved_message;
    saved_message.header = message.header;
    saved_message.buffer.assign_range(message.buffer);
    saved_message.contents = { saved_message.buffer.begin() + sizeof(Header), saved_message.buffer.end() };
    return saved_message;
}

void Application::receive_video(std::span<const std::byte> payload) {
    if (!decoding_started) {
        Message message = create_message(payload);
        std::println("{}", message.header);
        if (message.header.frame_index == -1) {
            std::span<int32_t> initial_values = { (int32_t *)(message.contents.data()), sizeof(int32_t) * 3 };
            unsigned video_width = initial_values[0];
            unsigned video_height = initial_values[1];
            unsigned video_dpi = initial_values[2];

            std::println("{{ video_width: {}, video_height: {}, video_dpi: {} }}", video_width, video_height, video_dpi);

            decoder.init(video_width, video_height, video_dpi, &renderer);

            decoding_started = true;

            for (Saved_Message &saved_message : saved_messages) {
                Decoding::Message decoding_message = create_decoding_message(std::move(saved_message));
                decoder.process_message(std::move(decoding_message));
            }

            saved_messages.clear();
        } else {
            Saved_Message saved_message = create_saved_message(create_message(payload));
            saved_messages.push_back(std::move(saved_message));
        }
    } else {
        Message message = create_message(payload);

        if (message.header.frame_index == -1) {
            if (print_frame_debug_strings) {
                std::println("Duplicate initial packet; dropping", message.header, message.contents.size());
            }
        } else {
            if (print_frame_debug_strings) {
                std::println("{}: {} bytes", message.header, message.contents.size());
            }
        }

        // TODO: This is ugly...
        Decoding::Message decoding_message = create_decoding_message(create_saved_message(message));
        decoder.process_message(std::move(decoding_message));
    }
}

void Application::receive(std::span<const std::byte> buffer) {
    Reader reader(buffer);
    Application_Header header;
    reader.get(&header, sizeof(header));
    switch (header.service) {
    case SERVICE_VIDEO:
        receive_video(reader.remaining_span());
        break;
    case SERVICE_FILES:
        if (header.message_type & MESSAGE_TYPE_RESPONSE) {
            if (header.message_type & FILES_FLAG_HOME_DIRECTORY) {
                Directory_Deserialiser deserialiser;
                Deserialisation_State state{ reader.remaining_span() };
                deserialiser.read(state);
                std::vector<Directory_Entry> entries = get_directory_entries(std::move(deserialiser));
                for (Directory_Entry &entry : entries) {
                    switch (entry.file_type) {
                    case FILE_TYPE_FILE:
                        std::println("File: {}", entry.name);
                        break;
                    case FILE_TYPE_DIRECTORY:
                        std::println("Directory: {}", entry.name);
                        break;
                    default:
                        throw std::runtime_error("Unexpected file type");
                    }
                }
            } else {
                throw std::runtime_error("Unexpected flag");
            }
        } else {
            throw std::runtime_error("Unexpected flag");
        }
        break;
    default:
        throw std::runtime_error("Unexpected service");
    }
}

void Application::send(Application_Header header, std::span<const std::byte> payload) {
    std::vector<std::byte> buffer{ sizeof(header) + payload.size() };
    std::memcpy(buffer.data(), &header, sizeof(header));
    std::memcpy(buffer.data() + sizeof(header), payload.data(), payload.size());
    wrapper->message_manager.send(buffer);
}

Application::Application(Wrapper *wrapper, Config &config) :
    wrapper(wrapper) {
    shutdown_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (shutdown_event == NULL) {
        w32::error("CreateEventW");
    }

    window.init(shutdown_event);
    renderer.start(window.handle, &decoder, &window);

    {
        Connection_Manager_Thread_Resources resources;
        resources.stop_event = shutdown_event;
        resources.connection_manager = &wrapper->connection_manager;
        resources.port = config.port;
        connection_manager_thread = CreateThread(NULL, 0, &Connection_Manager::thread_entry, &resources, 0, NULL);
        if (connection_manager_thread.handle() == NULL) {
            w32::error("CreateThread");
        }

        w32::hresult(SetThreadDescription(connection_manager_thread.handle(), L"Sync Connection Manager Thread"));

        std::unique_lock lock(resources.mutex);
        resources.cv.wait(lock, [&resources]() { return resources.resources_used; });
    }

    std::vector<HANDLE> wait_objects{ shutdown_event, connection_manager_thread.handle() };
    DWORD result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), wait_objects.data(), TRUE, INFINITE);
    bool succeeded = (result >= WAIT_OBJECT_0) && (result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
    if (!succeeded) {
        w32::error("WaitForMultipleObjects");
    }

    std::println("Finished waiting for shutdown and connection manager thread exit");

    // TODO: Is this needed?

    if (PostMessageW(window.handle, WM_CLOSE, 0, 0) == 0) {
        w32::error("PostMessageW");
    }

    if (renderer.thread.joinable()) {
        renderer.thread.join();
    }

    if (decoder.thread.joinable()) {
        decoder.thread.join();
    }

    window.can_finish_shutting_down = true;
    window.shutting_down_condition_variable.notify_all();

    window.thread.join();
}

Wrapper::Wrapper(Config &config) :
    application(this, config),
    connection_manager(this),
    message_manager(&application, &connection_manager.connection) {}