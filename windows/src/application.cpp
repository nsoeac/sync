#include "application.hpp"

#include "lib/lib.hpp"

using Microsoft::WRL::ComPtr;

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

void Application::receive(std::span<const std::byte> buffer) {
    Reader reader(buffer);
    Application_Header header;
    reader.get(&header, sizeof(header));
    switch (header.service) {
    case SERVICE_VIDEO:
        decoder.post_message(reader.remaining_span());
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
    wrapper(wrapper),
    decoder(wrapper) {
    shutdown_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (shutdown_event == NULL) {
        w32::error("CreateEventW");
    }

    window.init(shutdown_event);
    renderer.start(window.handle, &window);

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

    while (true) {
        if (DWORD result = WaitForSingleObject(shutdown_event, 0); result == WAIT_TIMEOUT) {
            decoder.process_messages();
            if (decoder.render_state) {
                renderer.draw_nv12(&(*decoder.render_state));
            }
            renderer.render();
        } else if (result == WAIT_OBJECT_0) {
            break;
        } else {
            w32::error("WaitForSingleObject");
        }
    }

    if (WaitForSingleObject(connection_manager_thread.handle(), INFINITE) != WAIT_OBJECT_0) {
        w32::error("WaitForSingleObject");
    }

    std::println("Finished waiting for shutdown and connection manager thread exit");

    // TODO: Is this needed?

    if (PostMessageW(window.handle, WM_CLOSE, 0, 0) == 0) {
        w32::error("PostMessageW");
    }

    if (decoder.thread.joinable()) {
        decoder.thread.join();
    }

    window.can_finish_shutting_down = true;
    window.shutting_down_condition_variable.notify_all();

    window.thread.join();
}

[[nodiscard]] NV12_Render_State Wrapper::create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name) {
    NV12_Render_State state = application.renderer.create_nv12_render_state(width, height);
    if (!name.empty()) {
        set_name(state.buffer, utf::convert(std::format("{} (NV12 Render State ({} x {}) buffer)", name, width, height)));
        set_name(state.texture, utf::convert(std::format("{} (NV12 Render State ({} x {}) texture)", name, width, height)));
    } else {
        set_name(state.buffer, utf::convert(std::format("NV12 Render State ({} x {})", width, height)));
        set_name(state.texture, utf::convert(std::format("NV12 Render State ({} x {})", width, height)));
    }
    std::println("Returning render state to decoder");
    return state;
}

Wrapper::Wrapper(Config &config) :
    application(this, config),
    connection_manager(this),
    message_manager(&application, &connection_manager.connection) {}