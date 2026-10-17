#include "application.hpp"

#include "lib/lib.hpp"

using Microsoft::WRL::ComPtr;

void Application::on_connected() {
    std::println("Connected; requesting files");
    Application_Header header;
    header.service = SERVICE_FILES;
    header.message_type = static_cast<Message_Type>(MESSAGE_TYPE_REQUEST | FILES_FLAG_HOME_DIRECTORY);
    send(header, {});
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

Application::Application(Wrapper *wrapper, Config &config, otf::Font_Resource &&font_resource_) :
    wrapper(wrapper),
    decoder(wrapper),
    font_resource(std::move(font_resource_)) {
    shutdown_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (shutdown_event == NULL) {
        w32::error("CreateEventW");
    }

    window.init(shutdown_event);
    renderer.start(window.handle, &window);

    std::vector<uint32_t> code_points = utf::code_points("Hello, World!"sv);
    otf::Map<uint32_t, uint32_t> code_point_to_glyph_index;
    // TODO: Combine these.
    otf::Map<uint32_t, otf::Glyph_Layout> glyph_index_to_glyph_layout;
    otf::Map<uint32_t, Texture_Reference> glyph_index_to_texture_reference;

    {
        std::vector<uint32_t> new_glyph_indices;
        for (uint32_t code_point : code_points) {
            if (!code_point_to_glyph_index.contains(code_point)) {
                uint32_t glyph_index = font_resource.font.get_glyph_index(code_point);
                new_glyph_indices.push_back(glyph_index);
                code_point_to_glyph_index[code_point] = glyph_index;
            }
        }

        for (uint32_t glyph_index : new_glyph_indices) {
            std::println("Rasterising glyph index {}", glyph_index);
            otf::Glyph glyph = otf::rasterise_glyph(font_resource, 36, 96, glyph_index);
            glyph_index_to_texture_reference[glyph_index] = renderer.upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height);
            glyph_index_to_glyph_layout[glyph_index] = static_cast<otf::Glyph_Layout>(glyph);
        }
    }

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
                {
                    std::scoped_lock l{ window.dimensions_mutex };
                    (*decoder.render_state).set_size(window.width, window.height);
                }
                renderer.draw_nv12(&(*decoder.render_state));
            }
            Vec_2i32 cursor{};
            for (uint32_t code_point : code_points) {
                uint32_t glyph_index = code_point_to_glyph_index[code_point];
                otf::Glyph_Layout &layout = glyph_index_to_glyph_layout[glyph_index];
                Texture_Reference &texture = glyph_index_to_texture_reference[glyph_index];
                int32_t left = cursor.x + layout.horizontal_offset;
                int32_t right = cursor.y + layout.vertical_offset;
                Rect_i32 rect{ left, right, static_cast<int32_t>(left + layout.width), static_cast<int32_t>(right + layout.height) };
                {
                    Vec_2F p0{ static_cast<float>(rect.left), static_cast<float>(rect.bottom) };
                    Vec_2F p1{ static_cast<float>(rect.left), static_cast<float>(rect.top) };
                    Vec_2F p2{ static_cast<float>(rect.right), static_cast<float>(rect.top) };
                    Vec_2F p3{ static_cast<float>(rect.left), static_cast<float>(rect.bottom) };
                    Vec_2F p4{ static_cast<float>(rect.right), static_cast<float>(rect.top) };
                    Vec_2F p5{ static_cast<float>(rect.right), static_cast<float>(rect.bottom) };
                    renderer.draw_triangle(p0, p1, p2, { 0.0f, 0.0f, 1.0f, 1.0f });
                    renderer.draw_triangle(p3, p4, p5, { 0.0f, 0.0f, 1.0f, 1.0f });
                }
                renderer.draw_text(&texture, { 1.0f, 0.0f, 0.0f, 1.0f }, rect);
                cursor += Vec_2i32{ static_cast<int32_t>(layout.width), 0 };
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

Application create_application(Wrapper *wrapper, Config &config) {
    auto variant = otf::parse_system_font("segoeui.ttf");
    if (std::holds_alternative<otf::Font>(variant)) {
        otf::Font &segoe_ui = std::get<otf::Font>(variant);
        otf::Font_Resource resource{ std::move(segoe_ui) };
        return Application{ wrapper, config, std::move(resource) };
    } else {
        throw std::runtime_error("Unexpected variant");
    }
}

Wrapper::Wrapper(Config &config) :
    application(create_application(this, config)),
    connection_manager(this),
    message_manager(&application, &connection_manager.connection) {}