#pragma once

#include "handle_pool.hpp"
#include "../window.hpp"
#include "../renderer/renderer.hpp"
#include "../decoder.hpp"
#include "layout/layout.hpp"
#include "text_field.hpp"
#include "../timing.hpp"

#include <common/base.hpp>
#include <common/serialiser/serialiser.hpp>
#include <common/wrapper.hpp>
#include <common/application/config.hpp>
#include <common/connection.hpp>
#include <common/wrapper.hpp>

inline constexpr otf::Format FONT_FORMAT{ 12, 96 };

enum Service : uint8_t {
    SERVICE_VIDEO = 1,
    SERVICE_FILES = 2,
};

enum Message_Type : uint8_t {
    MESSAGE_TYPE_REQUEST = 0x1,
    MESSAGE_TYPE_RESPONSE = 0x2,
    FILES_FLAG_HOME_DIRECTORY = 0x4,
    FILES_FLAG_CHANGE_WORKING_DIRECTORY = 0x8,
};

struct UI_User_Data {
    enum class Type : uint32_t {
        Path,
        File_List,
    };

    Type type;
    uint32_t data;

    UI_User_Data(Type type, uint32_t data) : type{ type }, data{ data } {}

    UI_User_Data(void *user_data) {
        std::memcpy(reinterpret_cast<std::byte *>(this) + offsetof(UI_User_Data, type), reinterpret_cast<std::byte *>(&user_data) + offsetof(UI_User_Data, type), sizeof(type));
        std::memcpy(reinterpret_cast<std::byte *>(this) + offsetof(UI_User_Data, data), reinterpret_cast<std::byte *>(&user_data) + offsetof(UI_User_Data, data), sizeof(data));
    }

    template <layout::Clickable T>
    UI_User_Data(T &element) : UI_User_Data{ element.user_data } {}
};

template <layout::Clickable T>
void add_user_data(T &element, UI_User_Data::Type type, uint32_t data) {
    UI_User_Data user_data{ type, data };
    static_assert(sizeof(element.user_data) == sizeof(user_data));
    std::memcpy(&element.user_data, &user_data, sizeof(UI_User_Data));
}

struct Application_Header {
    Service service;
    Message_Type message_type;
};

struct Frame_State {
    Vec2I32 mouse_position;
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    Frame_State(Vec2I32 mouse_position);
};

struct UI {
    Text_Field text_field;
    void handle_text_input(uint32_t code_point);
    std::vector<Window::Event> events; // TODO: This duplicates the old UI state for the new UI state.
};

struct Actual_Application {
    static constexpr std::string_view CONNECT_AUTOMATICALLY_TEXT = "Connect automatically";
    bool connect_automatically = false;
    bool connected = false;
    sockaddr_in connected_address{};
    bool directory_entries_received = false;
    std::string directory_path;
    std::vector<Directory_Entry> directory_entries;
    bool file_list_requires_ui_update = false;
};

struct Application {
    Pool pool;
    Vec2I32 last_mouse_position{ INT32_MIN, INT32_MIN };
    size_t mouse_down_hash = 0;
    layout::Reference mouse_down_element;
    Actual_Application actual_application;

    // Initialised in order.
    Wrapper *wrapper;
    Window window{ wrapper };
    Renderer renderer{ wrapper };
    Decoder decoder{ wrapper };
    UI ui;
    layout::Manager layout_manager{ this };
    layout::References layout = layout::create_main_row(*this);
    Application(Wrapper *wrapper);
    void send(Application_Header header, std::span<const std::byte> payload);
    void handle_click(void *user_data);
    std::string_view get_file_name(void *user_data, size_t index);
    void populate_child_inner_heights(layout::Scrollable_List *scrollable_list, void *user_data);
    bool did_filenames_change(layout::Scrollable_List *scrollable_list, void *user_data);
    void *define_user_data(layout::Scrollable_List *scrollable_list, void *scrollable_list_user_data, size_t index); // For the item at index in scrollable_list.
private:
    [[nodiscard]] Frame_State handle_window_events();
    void render(const Frame_State &frame_state, layout::Reference element_reference);
    void handle_connection_events();
    void process_frame();
    void loop();
    void update_ui(Frame_State &frame_state, layout::Reference element_reference);
    void update_file_list();
    void handle_change_working_directory_response(std::span<const std::byte> payload);
    Timing<false> timing;

    template <layout::Element T>
    void handle_mouse_movement(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void handle_mouse_down(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void handle_mouse_up(const Frame_State &frame_state, Vec2I32 mouse_position, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void handle_scroll(const Frame_State &frame_state, Vec2I32 mouse_position, int32_t offset, T &element, bool &hit_absorbed);

    template <layout::Element T>
    void render(const Frame_State &frame_state, T &element);
};

struct Wrapper : Wrapper_Base {
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(Vec2U32 dimensions, std::string_view name = "");
    void destroy_nv12_render_state(NV12_Render_State &&render_state);
    Wrapper(Config &config);
};