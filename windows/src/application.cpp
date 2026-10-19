#include "application.hpp"

#include "lib/lib.hpp"

using Microsoft::WRL::ComPtr;

Glyph_Manager::Glyph_Manager(Renderer *renderer) : renderer(renderer) {}

otf::Glyph Glyph_Manager::get_glyph(otf::Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t code_point, uint32_t glyph_index) {
    if (!otf::is_whitespace(code_point)) {
        return otf::rasterise_glyph(resource, point_size, dpi, glyph_index);
    } else {
        return otf::get_whitespace_glyph(resource, point_size, dpi, glyph_index);
    }
}

Glyph_Descriptor &Glyph_Manager::glyph_descriptor(uint32_t code_point) {
    uint32_t glyph_index = code_point_to_glyph_index[code_point];
    Glyph_Descriptor &glyph = glyph_index_to_glyph_descriptor[glyph_index];
    return glyph;
}

void Glyph_Manager::render(Vec2I32 &cursor, uint32_t code_point, Vec4F colour) {
    Glyph_Descriptor &glyph = glyph_descriptor(code_point);
    if (glyph.layout.drawable()) {
        int32_t left = cursor.x + glyph.layout.horizontal_offset;
        int32_t right = cursor.y + glyph.layout.vertical_offset;
        RectI32 rect{ left, right, static_cast<int32_t>(left + glyph.layout.width), static_cast<int32_t>(right + glyph.layout.height) };
        renderer->draw_text(&*glyph.texture, colour, rect);
    }
    cursor += Vec2I32{ static_cast<int32_t>(glyph.layout.advance), 0 };
}

void Glyph_Manager::rasterise(otf::Font_Resource &font_resource, uint32_t code_point) {
    if (!code_point_to_glyph_index.contains(code_point)) {
        uint32_t glyph_index = font_resource.font.get_glyph_index(code_point);
        code_point_to_glyph_index[code_point] = glyph_index;
        otf::Glyph glyph = get_glyph(font_resource, 10, 96, code_point, glyph_index);
        std::optional<Texture_Reference> texture_reference;
        if (glyph.drawable()) {
            texture_reference = renderer->upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height);
        }
        glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ glyph, texture_reference };
    }
}

void Glyph_Manager::rasterise(otf::Font_Resource &font_resource, const std::vector<uint32_t> &code_points) {
    for (uint32_t code_point : code_points) {
        rasterise(font_resource, code_point);
    }
}

Glyph_Descriptor::Glyph_Descriptor(otf::Glyph_Layout layout, std::optional<Texture_Reference> texture) : layout(layout), texture(texture) {}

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

void Application::initialise_connection_manager(Config &config) {
    Connection_Manager_Thread_Resources resources;
    resources.stop_event = shutdown_event;
    resources.connection_manager = &wrapper->connection_manager;
    resources.port = config.port;
    connection_manager_thread = CreateThread(NULL, 0, &Connection_Manager::thread_entry, &resources, 0, NULL);
    if (connection_manager_thread.base() == NULL) {
        w32::error("CreateThread");
    }

    w32::hresult(SetThreadDescription(connection_manager_thread.base(), L"Sync Connection Manager Thread"));

    std::unique_lock lock(resources.mutex);
    resources.cv.wait(lock, [&resources]() { return resources.resources_used; });
}

Application::Application(Wrapper *wrapper, Config &config, otf::Font_Resource &&font_resource_) :
    wrapper(wrapper),
    decoder(wrapper),
    font_resource(std::move(font_resource_)),
    gm(&renderer) {
    shutdown_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (shutdown_event == NULL) {
        w32::error("CreateEventW");
    }

    window.initialise(shutdown_event);
    renderer.start(window.handle, &window);
    initialise_connection_manager(config);

    std::vector<uint32_t> code_points = utf::code_points("Program Files (x86)"sv);
    gm.rasterise(font_resource, code_points);

    while (true) {
        if (DWORD result = WaitForSingleObject(shutdown_event.base(), 0); result == WAIT_TIMEOUT) {
            decoder.process_messages();
            if (decoder.render_state) {
                {
                    std::scoped_lock l{ window.dimensions_mutex };
                    (*decoder.render_state).set_size(window.width, window.height);
                }
                renderer.draw_nv12(&(*decoder.render_state));
            }
            // Vec2I32 cursor{};
            // for (uint32_t code_point : code_points) {
            //     gm.render(cursor, code_point, { 0.0f, 0.0f, 0.0f, 1.0f });
            // }
            renderer.draw_rounded_rect({ 0.0f, 0.0f, 120.0f, 10.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, 1, { 1.0f, 1.0f, 1.0f, 1.0f });
            renderer.draw_rounded_rect({ 100.0f, 100.0f, 1000.0f, 500.0f }, { 1.0f, 0.0f, 0.0f, 1.0f }, 2, { 20.0f, 30.0f, 40.0f, 50.0f });
            renderer.render();
        } else if (result == WAIT_OBJECT_0) {
            break;
        } else {
            w32::error("WaitForSingleObject");
        }
    }

    if (WaitForSingleObject(connection_manager_thread.base(), INFINITE) != WAIT_OBJECT_0) {
        w32::error("WaitForSingleObject");
    }

    std::println("Finished waiting for shutdown and connection manager thread exit");

    // TODO: Is this needed?

    if (PostMessageW(window.handle, WM_CLOSE, 0, 0) == 0) {
        w32::error("PostMessageW");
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