#include "application.hpp"

#include "../lib/lib.hpp"

#include <common/networking.hpp>

using Microsoft::WRL::ComPtr;

static constexpr auto PATH_SPLITTER = std::views::split('/') | std::views::filter([](const auto &section) { return !section.empty(); });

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

void Application::get_scrollable_list_data(void *user_data, size_t start_index, size_t count, std::vector<std::string_view> &string_views, std::vector<void *> &user_datas) {
    std::ignore = user_data;

    assert(string_views.empty());
    assert(user_datas.empty());

    string_views.resize(count);
    user_datas.resize(count);

    for (size_t i = 0; i < count; ++i) {
        size_t string_index = i + start_index;
        string_views[i] = actual_application.directory_entries[string_index].name;

        UI_User_Data ui_user_data{ UI_User_Data::Type::File_List, static_cast<uint32_t>(string_index) };
        static_assert(sizeof(user_data) == sizeof(ui_user_data));
        std::memcpy(&user_datas[i], &ui_user_data, sizeof(user_data));
    }
}

bool Application::did_filenames_change(layout::Scrollable_List *scrollable_list, void *user_data) {
    std::ignore = scrollable_list;
    std::ignore = user_data;
    bool result = actual_application.file_list_requires_ui_update;
    actual_application.file_list_requires_ui_update = false;
    return result;
}

void Application::populate_child_inner_heights(layout::Scrollable_List *scrollable_list, void *user_data) {
    std::ignore = user_data;

    assert(!scrollable_list->layout.dirty_width());
    assert(scrollable_list->child_inner_heights.empty());

    if (actual_application.directory_entries_received) {
        scrollable_list->child_inner_heights.reserve(std::ranges::size(actual_application.directory_entries));
        for (const Serialisable_Directory_Entry &entry : actual_application.directory_entries) {
            // TODO: Make sure this doesn't go out of sync with how button heights are calculated.
            scrollable_list->child_inner_heights.push_back(renderer.get_text_height(FONT_NAME, entry.name, FONT_FORMAT.point_size, scrollable_list->layout.width()));
        }
    }
}

void Application::change_remote_working_directory(std::string_view path) {
    lib::mm::Payload buffer;
    buffer.resize(lib::mm::PAYLOAD_SIZE);
    auto result = serialise(path, buffer);

    if (!result.complete()) {
        throw std::runtime_error("Path too long");
    }

    buffer.resize(result.bytes_read());
    std::println("Sending {}-byte payload to peer to change working directory to {}", buffer.size(), path);
    send({ Application_Header::Service::Change_Working_Directory, Application_Header::Flags::Request }, buffer);
}

void Application::handle_click(void *raw_user_data) {
    UI_User_Data user_data{ raw_user_data };

    switch (user_data.type) {
    case UI_User_Data::Type::File_List: {
        // TODO: Allocations.

        std::string_view filename = actual_application.directory_entries[user_data.data].name;
        std::println("Clicked on {} in the file list", filename);
        std::string new_path{ std::format("{}/{}", actual_application.directory_path, filename) };
        change_remote_working_directory(new_path);
        break;
    }
    case UI_User_Data::Type::Path: {
        auto view = actual_application.directory_path | PATH_SPLITTER | std::views::drop(user_data.data);
        std::string_view path{ actual_application.directory_path.begin(), view.front().end() };
        change_remote_working_directory(path);
        break;
    }
    default: {
        throw std::runtime_error("Unrecognised user data type");
    }
    }
}

template <layout::Element T>
void Application::render(const Frame_State &frame_state, T &element) {
    auto render_children = [&]() -> void {
        if constexpr (layout::Has_Children<T>) {
            layout_manager.for_each_child(element, [this, &frame_state](layout::Element auto &element) { render(frame_state, element); });
        }
    };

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
        UI_User_Data user_data{ element };
        Vec4F base_colour;
        switch (user_data.type) {
        case UI_User_Data::Type::File_List: {
            File_Type file_type = actual_application.directory_entries[user_data.data].file_type;
            base_colour = (file_type == File_Type::Directory) ? LIGHT_GREY : WHITE;
            break;
        }
        case UI_User_Data::Type::Path: {
            base_colour = LIGHT_GREY;
            break;
        }
        default: {
            throw std::runtime_error("Unrecognised enum");
        }
        }

        Vec4F colour = get_darkened_colour(frame_state, element.hover_start, base_colour);
        renderer.fill_rounded_rect(cast<float>(element.layout.rect()), colour, RADIUS);

        RectI32 rect = element.layout.rect();
        rect.left += element.layout.offset();
        renderer.draw_text(FONT_NAME, element.text, FONT_FORMAT.point_size, rect, { Text_Alignment::Left, Paragraph_Alignment::Middle }, BLACK);
    } else if constexpr (std::same_as<T, layout::Video>) {
        std::optional<NV12_Render_State> &optional = *element.render_state;
        if (optional) {
            NV12_Render_State &render_state = *optional;
            renderer.target_mask();
            RectF rect = cast<float>(element.layout.rect());
            renderer.fill_rounded_rect(rect, WHITE, RADIUS);
            renderer.enable_mask();
            renderer.draw_nv12(&render_state, rect);
            renderer.disable_mask();
            timing.log<"Video Rendered">();
        } else if (element.layout.width() > 0) {
            throw std::runtime_error("Video is not showing");
        }
    } else {
        renderer.draw_rounded_rect(cast<float>(element.layout.rect()), BLUE, BORDER_THICKNESS, RADIUS);
    }

    if constexpr (std::same_as<T, layout::Scrollable_List>) {
        RectF rect = cast<float>(element.layout.rect());
        renderer.target_mask();
        renderer.fill_rounded_rect(rect, WHITE, RADIUS);
        renderer.enable_mask();
        render_children();
        renderer.disable_mask();
    } else {
        render_children();
    }
}

void Application::render(const Frame_State &frame_state, layout::Reference element_reference) {
    layout::Variant &variant = layout_manager.get_variant(element_reference);
    std::visit([this, &frame_state]<layout::Element T>(T &element) { render(frame_state, element); }, variant);
}

template <layout::Element T>
void Application::handle_mouse_left_down(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed) {
    if constexpr (layout::Has_Children<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_left_down(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (layout::Clickable<T>) {
        if (contains(layout::get_hit_test_rect(element), mouse_position) && !hit_absorbed) {
            mouse_down_element = layout::Reference{ element };
            hit_absorbed = true;
        }
    }
}

template <layout::Element T>
void Application::handle_scroll(const Frame_State &frame_state, Vec2I32 mouse_position, int32_t offset, T &element, bool &hit_absorbed) {
    if constexpr (layout::Has_Children<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_scroll(frame_state, mouse_position, offset, child, hit_absorbed);
        });
    }

    if constexpr (layout::Scrollable<T>) {
        if (contains(layout::get_hit_test_rect(element), mouse_position) && !hit_absorbed) {
            element.scroll_offset += offset;
            hit_absorbed = true;
        }
    }
}

template <layout::Element T>
void Application::handle_mouse_left_up(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed) {
    if constexpr (layout::Has_Children<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_left_up(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (layout::Clickable<T>) {
        if (contains(layout::get_hit_test_rect(element), mouse_position) && !hit_absorbed) {
            if (layout::Reference{ element } == mouse_down_element) {
                if (element.on_click == nullptr) {
                    throw std::runtime_error("Clicked on element with no click handler");
                }

                element.on_click(this, element.user_data);

                if constexpr (std::same_as<T, layout::Checkbox>) {
                    element.checked = !element.checked;
                }

                hit_absorbed = true;
            }

            mouse_down_element = {};
        }
    }
}

template <layout::Element T>
void Application::handle_mouse_movement(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed) {
    // TODO: This gets the rect for every element recursively rather than ignoring all elements belonging to parents that fail hit testing.

    if constexpr (layout::Has_Children<T>) {
        layout_manager.for_each_child(element, [&](auto &child) {
            handle_mouse_movement(frame_state, mouse_position, child, hit_absorbed);
        });
    }

    if constexpr (layout::Hoverable<T>) {
        if (contains(layout::get_hit_test_rect(element), mouse_position) && !hit_absorbed) {
            if (element.hover_start == std::chrono::steady_clock::time_point{}) {
                element.hover_start = frame_state.now;
            }

            hit_absorbed = true;
        } else {
            element.hover_start = {};
        }
    }
}

void Application::update_ui(Frame_State &frame_state, layout::Reference element_reference) {
    auto handlers = lib::overloads{
        [this](const Window::Dimensions_Update &) {},
        [this](const Window::Character_Input &) {},
        [&](const Window::Scroll &event) {
            bool hit_absorbed = false;
            std::visit([&](auto &element) { handle_scroll(frame_state, event.position, event.offset, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
        },
        [&](const Window::Mouse_Movement &event) {
            bool hit_absorbed = false;
            std::visit([&](auto &element) { handle_mouse_movement(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
        },
        [&](const Window::Mouse_Button_Event &event) {
            switch (event.button) {
            case Mouse_Button::Left: {
                switch (event.state) {
                case Mouse_Button_State::Down: {
                    bool hit_absorbed = false;
                    std::visit([&](auto &element) { handle_mouse_left_down(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
                    if (!hit_absorbed) {
                        mouse_down_element = {};
                    }
                    break;
                }
                case Mouse_Button_State::Up: {
                    bool hit_absorbed = false;
                    std::visit([&](auto &element) { handle_mouse_left_up(frame_state, event.position, element, hit_absorbed); }, layout_manager.get_variant(element_reference));
                    break;
                }
                default: {
                    throw std::runtime_error("Unrecognised mouse button state");
                }
                }

                break;
            }
            case Mouse_Button::Right: {
                print_warn("Right mouse button event ignored");
                break;
            }
            case Mouse_Button::X1:
            case Mouse_Button::X2: {
                print_warn("XBUTTON event ignored");
                break;
            }
            default: {
                print_warn("Unrecognised mouse button");
            }
            }
        }
    };

    for (const Window::Event &variant : ui.events) {
        std::visit(handlers, variant);
    }
}

auto get_hash_from_variant = [](auto &element_variant) -> size_t {
    auto get_hash_from_element = [](auto &element) -> size_t {
        return element.hash;
    };
    return std::visit(get_hash_from_element, element_variant);
};

Frame_State::Frame_State(Vec2I32 mouse_position) : mouse_position{ mouse_position } {}

void UI::handle_text_input(uint32_t code_point) {
    text_field.add_character(code_point);
}

void Application::clear_file_list_and_path() {
    layout_manager.remove_children(layout.file_list); // TODO: Handle this in layout object.
    layout_manager.remove_children(layout.path);

    actual_application.directory_entries_received = false; // TODO: Make the state a std::optional.
}

void Application::update_file_list() {
    assert(actual_application.directory_entries_received);

    layout_manager.remove_children(layout.path);

    {
        size_t index = 0;

        for (const auto &segment : actual_application.directory_path | PATH_SPLITTER) {
            layout::Reference button_ref = layout_manager.add_child<layout::Button>(layout.path);
            layout::Button &button = layout_manager.get<layout::Button>(button_ref);
            button.text = { segment.cbegin(), segment.cend() };
            button.layout.sizing.horizontal = layout::Special{};
            button.layout.sizing.vertical = layout::Special{};
            button.layout.padding = TEXT_PAD;
            add_user_data(button, UI_User_Data::Type::Path, static_cast<uint32_t>(index));
            button.on_click = layout::forward_click_to_application;

            ++index;
        }
    }

    actual_application.file_list_requires_ui_update = true;
}

void Application::handle_change_working_directory_response(Serialisable_Directory_Listing &&directory_listing) {
    actual_application.directory_entries.clear();
    actual_application.directory_entries.append_range(directory_listing.entries);
    actual_application.directory_path.clear();
    actual_application.directory_path.append_range(directory_listing.path);

    actual_application.directory_entries_received = true;

    update_file_list();
}

void Application::handle_change_working_directory_response(std::span<const std::byte> payload) {
    auto result = deserialise<Serialisable_Directory_Listing>(payload);

    if (!result.can_complete()) {
        throw std::runtime_error("Change working directory response is incomplete");
    }

    auto listing = result.extract_value();
    handle_change_working_directory_response(std::move(listing));
}

void Application::handle_connection_events() {
    auto on_message_received = [this](Connection_Data &event) {
        std::vector<std::byte> &buffer = event.buffer;

        lib::reader reader{ buffer };
        Application_Header header;
        reader.read(&header);
        using enum Application_Header::Service;
        switch (header.service) {
        case Video: {
            decoder.post_message(reader.remaining_span());
            break;
        }
        case Home_Directory:
        case Change_Working_Directory: {
            if (!(header.flags & (Application_Header::Flags::Response | Application_Header::Flags::Error))) {
                throw std::runtime_error("TODO: Sending directory contents from Windows");
            }

            if (!(header.flags & Application_Header::Flags::Error)) {
                handle_change_working_directory_response(reader.remaining_span());
            } else {
                auto result = deserialise<std::string>(reader.remaining_span());

                if (result.can_complete()) {
                    print_warn("Peer returned an error: {}", result.extract_value());
                } else {
                    throw std::runtime_error("Error message not contained in one packet");
                }
            }

            break;
        }
        default:
            throw std::runtime_error("Unexpected service");
        }
    };

    auto on_connection_ready = [this](Connection_Ready &event) {
        connection.emplace(std::move(event), events);
        actual_application.connected_address = connection.value().local_address();
        actual_application.connected = true;

        print_info("Application is connected");
        Application_Header header{ Application_Header::Service::Home_Directory, Application_Header::Flags::Request };
        send(header, {});
    };

    auto on_disconnected = [this](const Disconnected &) {
        connection = std::nullopt;
        print_warn("Disconnected");
        clear_file_list_and_path();
        std::destroy_at(&decoder);
        std::construct_at(&decoder, this);
    };

    auto handle_inbound = [this](lib::mm::Inbound_Handle event) {
        auto emplace_result = requests.emplace(std::piecewise_construct, std::forward_as_tuple(Stream::Descriptor{ event.manager.id(), event.message.index }), std::forward_as_tuple(event, events));
        if (!emplace_result.second) {
            throw std::runtime_error("Failed to emplace request");
        }
    };

    auto on_stream_completed = [this](Stream::Completed &event) {
        if (auto it = requests.find(Stream::Descriptor{ event.connection_id, event.message_id }); it != requests.end()) {
            Directory_Listing_Request &request = it->second;

            if (!request.deserialise_result.can_complete()) {
                throw std::runtime_error("Can't extract value from incomplete deserialise state");
            }

            handle_change_working_directory_response(std::move(request.deserialise_result.extract_value()));
            requests.erase(it);
            print_info("Stream removed from requests map");
        } else {
            throw std::runtime_error("Expected to find stream in requests map");
        }
    };

    auto batch = events.pull();

    auto handlers = lib::overloads{
        on_message_received,
        on_connection_ready,
        on_disconnected,
        on_stream_completed,
        [](Stream::Cancelled) { throw std::runtime_error("TODO"); },
        handle_inbound
    };

    std::ranges::for_each(batch, [this, &handlers](auto &&object) { std::visit(handlers, std::forward<decltype(object)>(object)); });
}

void Application::send(Application_Header header, std::span<const std::byte> payload) {
    if (connection.has_value()) {
        std::vector<std::byte> buffer{ sizeof(header) + payload.size() };
        std::memcpy(buffer.data(), &header, sizeof(header));
        std::memcpy(buffer.data() + sizeof(header), payload.data(), payload.size());
        connection.value().send(buffer);
    } else {
        print_warn("Could not send a {}-byte payload as the connection is invalid", payload.size());
    }
}

[[nodiscard]] Frame_State Application::handle_window_events() {
    ui.events.clear();
    Frame_State frame_state{ last_mouse_position };

    std::optional<Window::Dimensions_Update> dimensions_update_opt; // So we don't do multiple dimensions updates in one frame.

    auto handlers = lib::overloads{
        [this](Window::Character_Input &character_input) {
            uint32_t code_point = utf::code_point(character_input.leading, character_input.trailing);
            ui.handle_text_input(code_point);
        },
        [&dimensions_update_opt](Window::Dimensions_Update &dimensions_update) {
            dimensions_update_opt = dimensions_update;
        },
        [this](const auto &event) {
            ui.events.push_back(event); // TODO: Filter the events properly.
        }
    };

    {
        auto window_events = window.events.pull();
        std::ranges::for_each(window_events, [&handlers](auto &&event) { std::visit(handlers, std::forward<decltype(event)>(event)); });
    }

    if (dimensions_update_opt) {
        Window::Dimensions_Update dimensions_update = *dimensions_update_opt;
        renderer.update_dimensions(dimensions_update.width, dimensions_update.height);
    }

    return frame_state;
}

Application::Application(const Config &config) :
    renderer{ window.handle },
    connection_manager{ Connection_Manager::create_init(config.port), &events } {
    loop();

    std::println("Finished waiting for shutdown and connection manager thread exit");

    // TODO: Is this needed?

    if (PostMessageW(window.handle, WM_CLOSE, 0, 0) == 0) {
        w32::error("PostMessageW");
    }

    window.can_finish_shutting_down = true;
    window.shutting_down_condition_variable.notify_all();

    window.thread.join();
}

void Application::process_frame() {
    timing.log<"Next_Frame_Start">();
    timing.flush();
    timing.log<"Frame_Start">();

    handle_connection_events();
    timing.log<"Connection_Events_Handled">();
    decoder.process_messages();
    timing.log<"Decoder_Messages_Processed">();
    Frame_State frame_state = handle_window_events();
    timing.log<"Window_Events_Handled">();

    update_ui(frame_state, layout.main_row);
    timing.log<"UI_Updated">();

    layout_manager.reset_layout(layout.main_row);
    timing.log<"Layout_Reset">();
    layout_manager.size_elements(renderer.window_dimensions, layout.main_row);
    timing.log<"Elements_Sized">();
    layout_manager.layout_elements(layout.main_row);
    timing.log<"Layout_Complete">();

    RectI32 window_rect{ 0, 0, renderer.window_dimensions.x, renderer.window_dimensions.y };

    // TODO: Implement the text box in the new layout namespace.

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
        timing.log<"Text_Box_Rendered">();
    }

    render(frame_state, layout.main_row);
    timing.log<"UI_Rendering_Commands_Submitted">();

    renderer.render();
    timing.log<"Rendering_Completed">();
}

void Application::loop() {
    while (true) {
        if (DWORD result = WaitForSingleObject(window.stop_event.base(), 0); result == WAIT_TIMEOUT) {
            process_frame();
        } else if (result == WAIT_OBJECT_0) {
            break;
        } else {
            w32::error("WaitForSingleObject");
        }
    }
}

[[nodiscard]] NV12_Render_State Application::create_nv12_render_state(Vec2U32 dimensions, std::string_view name) {
    NV12_Render_State state = renderer.create_nv12_render_state(dimensions);
    if (!name.empty()) {
        set_name(state.buffer, utf::convert(std::format("{} (NV12 Render State ({} x {}) buffer)", name, dimensions.x, dimensions.y)));
        set_name(state.texture, utf::convert(std::format("{} (NV12 Render State ({} x {}) texture)", name, dimensions.x, dimensions.y)));
    } else {
        set_name(state.buffer, utf::convert(std::format("NV12 Render State ({} x {})", dimensions.x, dimensions.y)));
        set_name(state.texture, utf::convert(std::format("NV12 Render State ({} x {})", dimensions.x, dimensions.y)));
    }
    std::println("Returning render state to decoder");
    return state;
}