#include "application.hpp"

#include "lib/lib.hpp"

using Microsoft::WRL::ComPtr;

void UI::handle_text_input(uint32_t code_point) {
    text_field.add_character(code_point);
}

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

void Application::handle_window_events() {
    auto overloads = Overloads{
        [this](Window::Character_Input &character_input) {
            uint32_t code_point = utf::code_point(character_input.leading, character_input.trailing);
            std::println("Got character input: code point {}", code_point);
            ui.handle_text_input(code_point);
        },
        [this](Window::Dimensions_Update &dimensions_update) {
            renderer.update_dimensions(dimensions_update.width, dimensions_update.height);
        },
        [](auto &event) {
            std::ignore = event;
            throw std::runtime_error("Unrecognised event");
        }
    };

    auto window_events = window.events.pull();
    std::ranges::for_each(window_events, [&overloads](auto &event) { std::visit(overloads, event); });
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
    wrapper->connection_manager.start(config.port, shutdown_event);

    loop();

    wrapper->connection_manager.thread.join();

    std::println("Finished waiting for shutdown and connection manager thread exit");

    // TODO: Is this needed?

    if (PostMessageW(window.handle, WM_CLOSE, 0, 0) == 0) {
        w32::error("PostMessageW");
    }

    window.can_finish_shutting_down = true;
    window.shutting_down_condition_variable.notify_all();

    window.thread.join();
}

void Application::loop() {
    constexpr Vec4F BLACK{ 0.0f, 0.0f, 0.0f, 1.0f };

    std::vector<uint32_t> code_points = utf::code_points("Program Files (x86)"sv);
    gm.rasterise(font_resource, code_points);

    while (true) {
        if (DWORD result = WaitForSingleObject(shutdown_event.base(), 0); result == WAIT_TIMEOUT) {
            decoder.process_messages();
            handle_window_events();
            if (decoder.render_state) {
                NV12_Render_State &rs = *decoder.render_state;
                RectF rect{ 0.0f, 0.0f, static_cast<float>(renderer.window_dimensions.x), static_cast<float>(renderer.window_dimensions.y) };
                renderer.draw_nv12(&rs, rect);
            }
            Vec2I32 cursor{};
            for (uint32_t code_point : code_points) {
                gm.render(cursor, code_point, { 0.0f, 0.0f, 0.0f, 1.0f });
            }

            {
                constexpr int32_t BORDER_THICKNESS = 2;
                constexpr int32_t PADDING = 2;
                int32_t quarter_width = renderer.window_dimensions.x / 4;
                int32_t quarter_height = renderer.window_dimensions.y / 4;
                RectI32 inner_rect{
                    quarter_width,
                    quarter_height,
                    static_cast<int32_t>(renderer.window_dimensions.x - quarter_width),
                    static_cast<int32_t>(renderer.window_dimensions.y - quarter_height),
                };
                RectI32 outer_rect = expand(inner_rect, BORDER_THICKNESS + PADDING);
                gm.rasterise(font_resource, ui.text_field.code_points);
                Layout layout = ui.text_field.create_layout(font_resource.formats[0], gm, inner_rect); // TODO: Rework formats.
                renderer.draw_rounded_rect(cast<float>(outer_rect), BLACK, BORDER_THICKNESS, {});
                gm.render(layout, ui.text_field, BLACK);
            }

            renderer.draw_rounded_rect({ 0.0f, 0.0f, 120.0f, 10.0f }, BLACK, 1, { 1.0f, 1.0f, 1.0f, 1.0f });
            renderer.draw_rounded_rect({ 100.0f, 100.0f, 1000.0f, 500.0f }, { 1.0f, 0.0f, 0.0f, 1.0f }, 2, { 20.0f, 30.0f, 40.0f, 50.0f });
            renderer.render();
        } else if (result == WAIT_OBJECT_0) {
            break;
        } else {
            w32::error("WaitForSingleObject");
        }
    }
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