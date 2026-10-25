#include "application.hpp"

#include "../lib/lib.hpp"
#include "layout.hpp"

using Microsoft::WRL::ComPtr;

Frame_State::Frame_State(Vec2I32 mouse_position) : mouse_position{ mouse_position } {}

[[nodiscard]] bool Frame_State::hovered(size_t hash) {
    if (hash == hovered_hash) {
        hovered_hash = SIZE_MAX;
        return true;
    }
    return false;
}

Checkbox::Checkbox(std::string_view name, Vec2I32 position, Frame_State &frame_state, bool checked = false) : position(position), checked(checked), hash(std::hash<std::string_view>{}(name)) {
    if (frame_state.hovered(hash)) {
        hovered = true;
    }
}

[[nodiscard]] RectI32 Checkbox::rect() const {
    RectI32 result{
        position.x,
        position.y,
        static_cast<int32_t>(position.x + DIMENSIONS.x),
        static_cast<int32_t>(position.y + DIMENSIONS.y),
    };
    return result;
}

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
    reader.read(&header);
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

[[nodiscard]] Frame_State Application::handle_window_events() {
    bool was_mouse_position_updated = false;
    Frame_State frame_state{ last_mouse_position };

    auto handle_mouse_movement = [&](Vec2I32 position) {
        was_mouse_position_updated = true;
        last_mouse_position = position;
        for (Checkbox &checkbox : std::ranges::reverse_view(ui.elements)) {
            auto rect = checkbox.rect();
            if (contains(rect, position)) {
                frame_state.hovered_hash = checkbox.hash;
                break;
            }
        }
    };

    std::optional<Dimensions_Update> last_dimensions_update;

    auto overloads = Overloads{
        [this](Character_Input &character_input) {
            uint32_t code_point = utf::code_point(character_input.leading, character_input.trailing);
            ui.handle_text_input(code_point);
        },
        [&last_dimensions_update](Dimensions_Update &dimensions_update) {
            last_dimensions_update = dimensions_update;
        },
        [&](Mouse_Movement &mouse_movement) {
            handle_mouse_movement(mouse_movement.position);
        },
        [](auto &event) {
            std::ignore = event;
            throw std::runtime_error("Unrecognised event");
        }
    };

    auto window_events = window.events.pull(); // TODO: Maybe copy here so that the batch object can go out of scope and the queue can be used again?
    std::ranges::for_each(window_events, [&overloads](auto &event) { std::visit(overloads, event); });

    if (!was_mouse_position_updated) {
        handle_mouse_movement(last_mouse_position);
    }

    if (last_dimensions_update) {
        Dimensions_Update dimensions_update = *last_dimensions_update;
        renderer.update_dimensions(dimensions_update.width, dimensions_update.height);
    }

    ui.elements.clear();
    return frame_state;
}

Application::Application(Wrapper *wrapper, Config &config) :
    wrapper(wrapper),
    decoder(wrapper),
    fm(&renderer) {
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
    constexpr Vec4F LIGHT_GREY{ 0.8f, 0.8f, 0.8f, 1.0f };
    constexpr Vec4F RED{ 1.0f, 0.0f, 0.0f, 1.0f };
    constexpr Vec2U32 OUTER_MARGIN{ 4, 4 };
    constexpr uint32_t PADDING = 2;
    constexpr uint32_t BORDER_THICKNESS = 1;
    constexpr Vec4F RADIUS{ 3.0f, 3.0f, 3.0f, 3.0f };
    constexpr uint32_t EXPECTED_TEXT_HEIGHT = 12 * 96 / 72;
    constexpr uint32_t LINE_HEIGHT = EXPECTED_TEXT_HEIGHT + 2 * PADDING + 2 * BORDER_THICKNESS + 2;
    constexpr uint32_t CHECKBOX_PAD = (LINE_HEIGHT - Checkbox::DIMENSIONS.x) / 2;
    constexpr Vec2U32 CHECKBOX_PADDING{ CHECKBOX_PAD, CHECKBOX_PAD };
    constexpr uint32_t TEXT_PAD = (LINE_HEIGHT - EXPECTED_TEXT_HEIGHT) / 2;
    constexpr Vec2U32 TEXT_PADDING{ TEXT_PAD, TEXT_PAD };
    otf::Format format{ 12, 96 };

    while (true) {
        if (DWORD result = WaitForSingleObject(shutdown_event.base(), 0); result == WAIT_TIMEOUT) {
            decoder.process_messages();
            Frame_State frame_state = handle_window_events();

            Canvas canvas{ renderer.window_dimensions, OUTER_MARGIN };

            {
                Element_Metrics checkbox_metrics;
                checkbox_metrics.dimensions = Checkbox::DIMENSIONS;
                checkbox_metrics.padding = CHECKBOX_PADDING;
                Vec2I32 cursor = canvas.add_element(checkbox_metrics);
                Vec2I32 top_left = cursor + checkbox_metrics.padding;
                Checkbox checkbox{ "my_checkbox", top_left, frame_state };
                if (checkbox.hovered) {
                    renderer.fill_rounded_rect(cast<float>(checkbox.rect()), LIGHT_GREY, RADIUS);
                }
                renderer.draw_rounded_rect(cast<float>(checkbox.rect()), BLACK, BORDER_THICKNESS, RADIUS);
                renderer.draw_rounded_rect(cast<float>(checkbox_metrics.bounding_rect(cursor)), RED, BORDER_THICKNESS, RADIUS);
                ui.elements.push_back(checkbox);
            }

            {
                Element_Metrics text_metrics;
                text_metrics.dimensions = Vec2U32{ 512, EXPECTED_TEXT_HEIGHT };
                text_metrics.padding = TEXT_PADDING;
                Vec2I32 cursor = canvas.add_element(text_metrics);
                Vec2I32 top_left = cursor + text_metrics.padding;
                RectI32 rect{ top_left.x, top_left.y, top_left.x + text_metrics.dimensions.x, top_left.y + text_metrics.dimensions.y };
                renderer.draw_rounded_rect(cast<float>(text_metrics.bounding_rect(cursor)), RED, BORDER_THICKNESS, RADIUS);
                fm.draw_text("segoeui.ttf", format, "Connect automatically", { Text_Alignment::Left, Paragraph_Alignment::Middle }, rect, BLACK);
            }

            if (decoder.render_state) {
                NV12_Render_State &rs = *decoder.render_state;
                RectF rect{ 0.0f, 0.0f, static_cast<float>(renderer.window_dimensions.x), static_cast<float>(renderer.window_dimensions.y) };
                renderer.draw_nv12(&rs, rect);
            }

            {
                int32_t quarter_width = renderer.window_dimensions.x / 4;
                int32_t quarter_height = renderer.window_dimensions.y / 4;
                RectI32 inner_rect{
                    quarter_width,
                    quarter_height,
                    static_cast<int32_t>(renderer.window_dimensions.x - quarter_width),
                    static_cast<int32_t>(renderer.window_dimensions.y - quarter_height),
                };
                RectI32 outer_rect = expand(inner_rect, BORDER_THICKNESS + PADDING);
                renderer.draw_rounded_rect(cast<float>(outer_rect), BLACK, BORDER_THICKNESS, RADIUS);
                fm.draw_text_field("segoeui.ttf", format, ui.text_field, inner_rect, BLACK);
            }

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
    return Application{ wrapper, config };
}

Wrapper::Wrapper(Config &config) :
    application(create_application(this, config)),
    connection_manager(this),
    message_manager(&application, &connection_manager.connection) {}