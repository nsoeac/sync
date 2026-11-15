#include "application.hpp"

#include "../lib/lib.hpp"

using Microsoft::WRL::ComPtr;

static Vec4F get_darkened_colour(const Frame_State &frame_state, std::chrono::steady_clock::time_point animation_start, Vec4F colour) {
    if (animation_start == std::chrono::steady_clock::time_point{}) {
        return colour;
    }

    float ratio = std::min(1.0f, static_cast<float>((std::chrono::duration_cast<std::chrono::microseconds>(frame_state.now - animation_start) * ANIMATION_GRANULARITY) / ANIMATION_DURATION) / ANIMATION_GRANULARITY);
    float darken = 0.1f * ratio;
    Vec4F darkened = colour;
    darkened.x = std::max(darkened.x - darken, 0.0f);
    darkened.y = std::max(darkened.y - darken, 0.0f);
    darkened.z = std::max(darkened.z - darken, 0.0f);
    return darkened;
}

void Application::NEW_UI_render(const Frame_State &frame_state, layout::Reference element_reference) {
    auto &variant = layout_manager.get_variant(element_reference);
    std::visit(
        [this, &frame_state]<typename T>(T &element) {
            assert(!element.layout.dirty());

            if constexpr (std::same_as<T, layout::Text>) {
                RectI32 rect = element.layout.rect();
                rect.left += element.layout.offset();
                renderer.draw_text(FONT_NAME, element.text, FONT_FORMAT.point_size, rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);
            } else if constexpr (std::same_as<T, layout::Checkbox>) {
                RectI32 outline = element.get_rect();
                renderer.draw_rounded_rect(cast<float>(outline), BLACK, BORDER_THICKNESS, RADIUS);
                RectI32 fill = shrink(outline, 2);
                Vec4F base_colour = element.checked ? RED : (layout::hovered(element) ? LIGHT_GREY : Vec4F{});
                Vec4F colour = get_darkened_colour(frame_state, element.hover_start, base_colour);
                renderer.fill_rounded_rect(cast<float>(fill), colour, RADIUS);
            } else if constexpr (std::same_as<T, layout::Button>) {
                File_Type file_type = actual_application.directory_entries[reinterpret_cast<size_t>(element.user_data)].file_type;
                Vec4F base_colour = (file_type == FILE_TYPE_DIRECTORY) ? LIGHT_GREY : WHITE;
                Vec4F colour = get_darkened_colour(frame_state, element.hover_start, base_colour);
                renderer.fill_rounded_rect(cast<float>(element.layout.rect()), colour, RADIUS);

                RectI32 rect = element.layout.rect();
                rect.left += element.layout.offset();
                renderer.draw_text(FONT_NAME, element.text, FONT_FORMAT.point_size, rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);
            } else {
                renderer.draw_rounded_rect(cast<float>(element.layout.rect()), BLUE, BORDER_THICKNESS, RADIUS);
            }

            if constexpr (layout::Row_Or_Column<T>) {
                layout_manager.for_each_child(element, [this, &frame_state](auto &element) { NEW_UI_render(frame_state, element); });
            }
        },
        variant);
}

template <layout::Element T>
void Application::handle_mouse_down(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed) {
    if constexpr (layout::Row_Or_Column<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_down(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (std::same_as<T, layout::Checkbox>) {
        if (contains(element.get_rect(), mouse_position) && !hit_absorbed) {
            mouse_down_element = layout::Reference{ element };
            hit_absorbed = true;
        }
    }
}

template <layout::Element T>
void Application::handle_mouse_up(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed) {
    if constexpr (layout::Row_Or_Column<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_up(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (std::same_as<T, layout::Checkbox>) {
        if (contains(element.get_rect(), mouse_position) && !hit_absorbed) {
            if (layout::Reference{ element } == mouse_down_element) {
                if (element.on_click == nullptr) {
                    throw std::runtime_error("Clicked on checkbox with no click handler");
                }

                element.on_click(this, element.user_data);
                element.checked = !element.checked;

                hit_absorbed = true;
            }

            mouse_down_element = {};
        }
    }
}

template <layout::Element T>
void Application::handle_mouse_movement(const Frame_State &frame_state, const Vec2I32 &mouse_position, T &element, bool &hit_absorbed) {
    // TODO: This gets the rect for every element recursively rather than ignoring all elements belonging to parents that fail hit testing.

    if constexpr (layout::Row_Or_Column<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_movement(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (layout::Hoverable<T>) {
        RectI32 element_rect;
        if constexpr (std::same_as<T, layout::Checkbox>) {
            element_rect = element.get_rect();
        } else {
            element_rect = element.layout.rect();
        }
        if (contains(element_rect, mouse_position) && !hit_absorbed) {
            if (element.hover_start == std::chrono::steady_clock::time_point{}) {
                element.hover_start = frame_state.now;
            }

            hit_absorbed = true;
        } else {
            element.hover_start = {};
        }
    }
}

void Application::NEW_UI_handle_ui_events(Frame_State &frame_state, layout::Reference element_reference) {
    auto overloads = Overloads{
        [this](const Window::Dimensions_Update &) {},
        [this](const Window::Character_Input &) {},
        [&](const Window::Mouse_Movement &event) {
            bool hit_absorbed = false;
            std::visit([&](auto &element) { handle_mouse_movement(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
        },
        [&](const Window::Left_Button_Down &event) {
            bool hit_absorbed = false;
            std::visit([&](auto &element) { handle_mouse_down(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
            if (!hit_absorbed) {
                mouse_down_element = {};
            }
        },
        [&](const Window::Left_Button_Up &event) {
            bool hit_absorbed = false;
            std::visit([&](auto &element) { handle_mouse_up(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
        },
    };

    for (const Window::Event &variant : ui.events_copy) {
        std::visit(overloads, variant);
    }
}

auto get_hash_from_variant = [](auto &element_variant) -> size_t {
    auto get_hash_from_element = [](auto &element) -> size_t {
        return element.hash;
    };
    return std::visit(get_hash_from_element, element_variant);
};

void Checkbox::render(Frame_State &frame_state, Renderer &renderer) const {
    std::ignore = renderer;
    // renderer.draw_rounded_rect(cast<float>(rect), BLACK, BORDER_THICKNESS, RADIUS);

    if (checked) {
        // renderer.fill_rounded_rect(cast<float>(shrink(rect, 2)), RED, RADIUS);
    } else if (hover_start.time_since_epoch().count() != 0) {
        float ratio = std::min(1.0f, static_cast<float>((std::chrono::duration_cast<std::chrono::microseconds>(frame_state.now - hover_start) * ANIMATION_GRANULARITY) / ANIMATION_DURATION) / ANIMATION_GRANULARITY);
        auto colour = LIGHT_GREY;
        colour.w *= ratio;
        // renderer.fill_rounded_rect(cast<float>(shrink(rect, 2)), colour, RADIUS);
    }
}

Checkbox::Checkbox(Frame_State &frame_state, std::string_view name, RectI32 rect, void (*on_click)(struct Application *, void *), bool checked) :
    hash{ std::hash<std::string_view>{}(name) },
    rect{ rect },
    on_click{ on_click },
    checked{ checked } {
    auto it = std::ranges::find(frame_state.previous_elements, hash, get_hash_from_variant); // TODO: Proper hashmap.
    if (it != frame_state.previous_elements.end()) {
        hover_start = std::get<Checkbox>(*it).hover_start;
    }
}

Button::Button(Frame_State &frame_state, std::string_view name, RectI32 rect, void (*on_click)(struct Application *, void *), Vec4F colour, void *user_data) :
    hash{ std::hash<std::string_view>{}(name) },
    rect{ rect },
    on_click{ on_click },
    colour{ colour },
    user_data{ user_data } {
    auto it = std::ranges::find(frame_state.previous_elements, hash, get_hash_from_variant); // TODO: Proper hashmap.
    if (it != frame_state.previous_elements.end()) {
        hover_start = std::get<Button>(*it).hover_start;
    }
}

void Button::render(Frame_State &frame_state, Renderer &renderer) const {
    if (hover_start.time_since_epoch().count() != 0) {

        float ratio = std::min(1.0f, static_cast<float>((std::chrono::duration_cast<std::chrono::microseconds>(frame_state.now - hover_start) * ANIMATION_GRANULARITY) / ANIMATION_DURATION) / ANIMATION_GRANULARITY);
        float darken = 0.1f * ratio;
        Vec4F render_colour = colour;
        render_colour.x = std::max(render_colour.x - darken, 0.0f);
        render_colour.y = std::max(render_colour.y - darken, 0.0f);
        render_colour.z = std::max(render_colour.z - darken, 0.0f);
        renderer.fill_rounded_rect(cast<float>(rect), render_colour, RADIUS);
    } else {
        renderer.fill_rounded_rect(cast<float>(rect), colour, RADIUS);
    }
}

Application::Click::Click(size_t hash) : hash(hash) {}

Frame_State::Frame_State(Vec2I32 mouse_position, const std::vector<Element> &previous_elements) :
    mouse_position{ mouse_position },
    previous_elements{ previous_elements } {}

[[nodiscard]] bool Frame_State::hovered(size_t hash) {
    if (hash == hovered_hash) {
        hovered_hash = 0;
        return true;
    }
    return false;
}

void UI::handle_text_input(uint32_t code_point) {
    text_field.add_character(code_point);
}

void Application::NEW_UI_update_file_list() {
    assert(actual_application.directory_entries_received);

    for (size_t i : std::views::iota(0llu, std::ranges::size(actual_application.directory_entries))) {
        const Directory_Entry &entry = actual_application.directory_entries[i];
        layout::Reference button_ref = layout_manager.add_child<layout::Button>(layout.file_list);
        layout::Button &button = layout_manager.get<layout::Button>(button_ref);
        button.text = entry.name;
        button.user_data = reinterpret_cast<void *>(i);
        button.layout.sizing.horizontal = layout::Grow{};
        button.layout.sizing.vertical = layout::Special{};
        button.layout.padding = TEXT_PAD;
    }
}

void Application::handle_connection_events() {
    auto on_message_received = [this](Message_Received &event) {
        std::vector<std::byte> &buffer = event.buffer;

        Reader reader{ buffer };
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
                    Deserialised_Directory directory = get_deserialised_directory(std::move(deserialiser));
                    actual_application.directory_entries = std::move(directory.entries);
                    actual_application.directory_path = std::move(directory.path);
                    actual_application.directory_entries_received = true;

                    NEW_UI_update_file_list();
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
    };

    auto on_connected = [this](Connected &event) {
        actual_application.connected_address = event.address;
        actual_application.connected = true;

        print_info("Application is connected");
        Application_Header header;
        header.service = SERVICE_FILES;
        header.message_type = static_cast<Message_Type>(MESSAGE_TYPE_REQUEST | FILES_FLAG_HOME_DIRECTORY);
        send(header, {});
    };

    auto on_disconnected = [this](Disconnected &) {
        actual_application.connected = false;

        print_warn("Application is disconnected");
    };

    auto batch = connection_events.pull();

    auto overloads = Overloads{
        on_message_received,
        on_connected,
        on_disconnected,
    };

    std::ranges::for_each(batch, [this, &overloads](auto &&object) { std::visit(overloads, std::forward<decltype(object)>(object)); });
}

void Application::send(Application_Header header, std::span<const std::byte> payload) {
    std::vector<std::byte> buffer{ sizeof(header) + payload.size() };
    std::memcpy(buffer.data(), &header, sizeof(header));
    std::memcpy(buffer.data() + sizeof(header), payload.data(), payload.size());
    wrapper->connection_manager.connection_wrapper.message_manager.send_application_data(buffer);
}

[[nodiscard]] Frame_State Application::handle_window_events() {
    bool was_mouse_position_updated = false;
    Frame_State frame_state{ last_mouse_position, ui.previous_elements };
    std::vector<UI_Event> events;

    // Returns hash or 0 if not matched.
    auto handle_mouse_movement = [&](Vec2I32 position) -> size_t {
        frame_state.hovered_hash = 0;
        was_mouse_position_updated = true;
        last_mouse_position = position;
        for (auto &element : std::ranges::reverse_view(ui.elements)) {
            std::visit(
                [&](auto &element) {
                    if ((frame_state.hovered_hash == 0) && contains(element.rect, position)) {
                        if constexpr (Has_Hover_Start<decltype(element)>) {
                            if (element.hover_start.time_since_epoch().count() == 0) {
                                element.hover_start = frame_state.now;
                            }
                        }
                        frame_state.hovered_hash = element.hash;
                    } else {
                        if constexpr (Has_Hover_Start<decltype(element)>) {
                            element.hover_start = {};
                        }
                    }
                },
                element);
        }

        return frame_state.hovered_hash;
    };

    std::optional<Window::Dimensions_Update> dimensions_update_opt;

    auto overloads = Overloads{
        [this](Window::Character_Input &character_input) {
            uint32_t code_point = utf::code_point(character_input.leading, character_input.trailing);
            ui.handle_text_input(code_point);
        },
        [&dimensions_update_opt](Window::Dimensions_Update &dimensions_update) {
            dimensions_update_opt = dimensions_update;
        },
        [&handle_mouse_movement](Window::Mouse_Movement &mouse_movement) {
            handle_mouse_movement(mouse_movement.position);
        },
        [this, &handle_mouse_movement](Window::Left_Button_Down &left_button_down) {
            mouse_down_hash = handle_mouse_movement(left_button_down.position);
        },
        [this, &handle_mouse_movement, &events](Window::Left_Button_Up &left_button_up) {
            size_t hash = handle_mouse_movement(left_button_up.position);
            if ((hash == mouse_down_hash) && (mouse_down_hash != 0)) {
                events.emplace_back<Click>(hash);
            }
            mouse_down_hash = 0;
        },
        [](auto &event) {
            std::ignore = event;
            throw std::runtime_error("Unhandled window event");
        }
    };

    auto window_events = window.events.pull();
    ui.events_copy.clear();
    ui.events_copy.append_range(window_events);
    std::ranges::for_each(window_events, [&overloads](auto &&event) { std::visit(overloads, std::forward<decltype(event)>(event)); });

    if (!was_mouse_position_updated) {
        handle_mouse_movement(last_mouse_position);
    }

    if (dimensions_update_opt) {
        Window::Dimensions_Update dimensions_update = *dimensions_update_opt;
        renderer.update_dimensions(dimensions_update.width, dimensions_update.height);
    }

    auto event_handlers = Overloads{
        [this](Click &click) {
            auto it = std::ranges::find_if(ui.elements, [&click](auto &element) {
                bool matches = false;
                std::visit([&](auto &element) { matches = element.hash == click.hash; }, element);
                return matches;
            });
            assert(it != ui.elements.end());
            auto &element = *it;
            std::visit(
                [&](auto &element) {
                    assert(element.on_click != nullptr);
                    // element.on_click(this, &element);
                },
                element);
        },
        [](auto) {
            throw std::runtime_error("Unhandled UI event");
        }
    };

    std::ranges::for_each(events, [&event_handlers](auto &&event) { std::visit(event_handlers, std::forward<decltype(event)>(event)); });
    std::swap(ui.elements, ui.previous_elements);
    ui.elements.clear();
    return frame_state;
}

Application::Application(Wrapper *wrapper) : wrapper{ wrapper } {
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

void Application::draw_file_list(Frame_State &frame_state, RectI32 canvas) {
    auto entry_button_callback = [](Application *application, void *element_pointer) {
        Button &button = *reinterpret_cast<Button *>(element_pointer);
        size_t item_index;
        static_assert(sizeof(button.user_data) == sizeof(item_index));
        std::memcpy(&item_index, &button.user_data, sizeof(item_index));
        std::println("Clicked on {}", application->actual_application.directory_entries[item_index].name);
    };

    auto get_background_colour = [](File_Type file_type) {
        switch (file_type) {
        case FILE_TYPE_FILE:
            return WHITE;
        case FILE_TYPE_DIRECTORY:
            return LIGHT_GREY;
        default:
            throw std::runtime_error("Unexpected file type");
        }
    };

    Vec2I32 cursor{ canvas.left, canvas.top };
    if (!actual_application.directory_entries_received) {
        return;
    }

    {
        RectI32 path_container{ cursor.x, cursor.y, canvas.right, cursor.y + LINE_HEIGHT };
        RectI32 text_rect = shrink(path_container, TEXT_PAD);
        renderer.draw_text(FONT_NAME, actual_application.directory_path, FONT_FORMAT.point_size, text_rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);

        cursor.y += LINE_HEIGHT;
    }

    if (actual_application.directory_entries.empty()) {
        return;
    }

    static constexpr uint32_t ITEM_TOTAL_HEIGHT = LINE_HEIGHT + PADDING;
    uint32_t max_scroll_offset = (static_cast<uint32_t>(actual_application.directory_entries.size()) * ITEM_TOTAL_HEIGHT) - PADDING; // The last element doesn't need bottom padding.
    uint32_t scroll_offset = 0; // TODO: Increment using scroll events.
    ui.list_scroll_offset = std::min(max_scroll_offset, scroll_offset);
    uint32_t first_item_index = scroll_offset / ITEM_TOTAL_HEIGHT;

    RectI32 directory_entry_container{ cursor.x, cursor.y, canvas.right, cursor.y + LINE_HEIGHT };
    for (size_t entry_index = first_item_index; (directory_entry_container.top <= canvas.bottom) && (entry_index < actual_application.directory_entries.size()); ++entry_index) {
        const Directory_Entry &entry = actual_application.directory_entries[entry_index];
        Vec4F background_colour = get_background_colour(entry.file_type);

        Button button{
            frame_state,
            std::format("list_item_{}", entry_index),
            directory_entry_container,
            entry_button_callback,
            background_colour,
            reinterpret_cast<void *>(entry_index)
        };
        ui.elements.push_back(button);

        button.render(frame_state, renderer);

        RectI32 text_rect = shrink(directory_entry_container, TEXT_PAD);
        renderer.draw_text(FONT_NAME, entry.name, FONT_FORMAT.point_size, text_rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);

        directory_entry_container.translate_y(ITEM_TOTAL_HEIGHT);
    }
}

void Application::draw_left_side(Frame_State &frame_state, RectI32 canvas) {
    renderer.draw_rounded_rect(cast<float>(canvas), RED, BORDER_THICKNESS, RADIUS);

    Vec2I32 cursor{ canvas.left, canvas.top };
    RectI32 checkbox_container{ cursor.x, cursor.y, cursor.x + LINE_HEIGHT, cursor.y + LINE_HEIGHT };
    cursor.x += LINE_HEIGHT;
    {
        RectI32 checkbox_rect = shrink(checkbox_container, TEXT_PAD);
        Checkbox checkbox_2{
            frame_state,
            "my_checkbox",
            checkbox_rect,
            [](Application *application, void *) {
                application->actual_application.connect_automatically = !application->actual_application.connect_automatically;
                application->wrapper->connection_manager.events.push(Connection_Settings_Changed{ application->actual_application.connect_automatically });
            },
            actual_application.connect_automatically
        };
        checkbox_2.render(frame_state, renderer);
        ui.elements.push_back(checkbox_2);
    }

    cursor = { canvas.left, cursor.y + static_cast<int32_t>(LINE_HEIGHT) };
    RectI32 connection_status_container{ cursor.x, cursor.y, canvas.right, cursor.y + LINE_HEIGHT };
    cursor.y += LINE_HEIGHT;
    {
        RectI32 text_rect = shrink(connection_status_container, TEXT_PAD);
        if (actual_application.connected) {
            renderer.draw_text(FONT_NAME, std::format("Currently connected to {}", actual_application.connected_address), 10, text_rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);
            renderer.draw_rounded_rect(cast<float>(text_rect), RED, BORDER_THICKNESS, RADIUS);
        } else {
            renderer.draw_text(FONT_NAME, "Not connected to any client", 12, text_rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);
            renderer.draw_rounded_rect(cast<float>(text_rect), RED, BORDER_THICKNESS, RADIUS);
        }
    }

    RectI32 sub_canvas{ cursor.x, cursor.y, canvas.right, canvas.bottom };
    draw_file_list(frame_state, sub_canvas);
}

void Application::loop() {
    while (true) {
        if (DWORD result = WaitForSingleObject(wrapper->stop_event.base(), 0); result == WAIT_TIMEOUT) {
            handle_connection_events();
            decoder.process_messages();
            Frame_State frame_state = handle_window_events();

            layout_manager.reset_layout(layout.main_row);
            layout_manager.size_elements(renderer.window_dimensions, layout.main_row);
            layout_manager.layout_elements(layout.main_row);

            RectI32 window_rect{ 0, 0, renderer.window_dimensions.x, renderer.window_dimensions.y };
            RectI32 canvas = shrink(window_rect, OUTER_MARGIN);

            if (decoder.render_state) {
                RectI32 left_region = canvas;
                uint32_t width = decoder.render_state->get_width(canvas.height());
                left_region.right -= width + OUTER_MARGIN;
                RectI32 right_region{ left_region.right + OUTER_MARGIN, left_region.top, canvas.right, canvas.bottom };

                draw_left_side(frame_state, left_region);
                NV12_Render_State &rs = *decoder.render_state;
                renderer.draw_nv12(&rs, cast<float>(right_region));
            } else {
                draw_left_side(frame_state, canvas);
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
                renderer.draw_text_and_cursor(FONT_NAME, ui.text_field.code_points, FONT_FORMAT.point_size, inner_rect, { Text_Alignment::Left, Paragraph_Alignment::Top }, BLACK, ui.text_field.cursor_code_point_index);
            }

            NEW_UI_render(frame_state, layout.main_row);
            NEW_UI_handle_ui_events(frame_state, layout.main_row);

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

Wrapper::Wrapper(Config &config) :
    application{ this },
    connection_manager{ create_connection_manager_init_state(this, config.port) } {}