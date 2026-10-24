#pragma once

#include "config.hpp"
#include "window.hpp"
#include "renderer/renderer.hpp"
#include "connection.hpp"
#include "decoder.hpp"
#include "font/font.hpp"
#include "text_field.hpp"

#include "declaration.hpp"

enum Service : uint8_t {
    SERVICE_VIDEO = 1,
    SERVICE_FILES = 2,
};

enum Message_Type : uint8_t {
    MESSAGE_TYPE_REQUEST = 0x1,
    MESSAGE_TYPE_RESPONSE = 0x2,
    FILES_FLAG_HOME_DIRECTORY = 0x4,
};

struct Application_Header {
    Service service;
    Message_Type message_type;
};

struct UI {
    Text_Field text_field;
    void handle_text_input(uint32_t code_point);
};

struct Glyph_Descriptor {
    otf::Glyph_Layout layout;
    uint32_t srv_index;

    Glyph_Descriptor(otf::Glyph_Layout layout, uint32_t srv_index) : layout(layout), srv_index(srv_index) {}
    Glyph_Descriptor(otf::Glyph_Layout layout) : layout(layout), srv_index(UINT32_MAX) {}
};

struct Glyph_State {
    otf::Map<uint32_t, Glyph_Descriptor> glyph_index_to_glyph_descriptor;
    otf::Metrics metrics;
    Glyph_State(otf::Metrics metrics) : metrics(metrics) {}
};

struct Font_State {
    otf::Font font;
    std::map<uint32_t, uint32_t> code_point_to_glyph_index;
    std::map<otf::Format, Glyph_State> format_to_glyph_state;

    Font_State(otf::Font &&font) : font(std::move(font)) {}
};

struct Font_Manager {
    Renderer *renderer;
    std::map<std::string, Font_State, std::less<>> fonts;

    Font_Manager(Renderer *renderer) : renderer(renderer) {}

    Font_State &get_font_state(std::string_view font_filename) {
        auto it = fonts.find(font_filename);
        if (it == fonts.end()) {
            auto file = otf::parse_system_font(font_filename);
            if (std::holds_alternative<otf::Font>(file)) {
                otf::Font &font = std::get<otf::Font>(file);
                it = fonts.insert({ std::string(font_filename), Font_State{ std::move(font) } }).first;
            } else {
                throw std::runtime_error("Not an individual font");
            }
        }

        return (*it).second;
    }

    void draw_text_field(std::string_view font_filename, otf::Format &format, Text_Field &text, RectI32 container, Vec4F colour) {
        Font_State &state = get_font_state(font_filename);
        Glyph_State &glyph_state = get_glyph_state(state, format);

        // Get rects.

        std::vector<RectI32> rects;
        rects.reserve(text.code_points.size());
        Vec2I32 cursor{ container.left, container.top };
        RectI32 cursor_rect{};
        size_t line_start_index = 0;
        for (size_t i = 0; i < text.code_points.size(); i++) {
            uint32_t code_point = text.code_points[i];

            Glyph_Descriptor &glyph = get_glyph_descriptor(code_point, state, glyph_state);
            if (i == text.cursor_code_point_index) {
                cursor_rect = { cursor.x, cursor.y, cursor.x + Text_Field::CURSOR_WIDTH, static_cast<int32_t>(cursor.y + glyph_state.metrics.line_height) };
            }

            int32_t new_x = cursor.x + glyph.layout.advance;
            if (new_x > container.right) {
                int32_t line_width = cursor.x - container.left;
                std::span<RectI32> line_rects{ rects.begin() + line_start_index, rects.begin() + i };
                do_horizontal_layout(container, text.text_alignment, line_width, line_rects);
                line_start_index = i;

                cursor = { container.left, static_cast<int32_t>(container.top + glyph_state.metrics.line_height) };
                new_x = cursor.x + glyph.layout.advance;
            }

            if (glyph.layout.drawable()) {
                int32_t left = cursor.x + glyph.layout.horizontal_offset;
                int32_t top = cursor.y + glyph.layout.vertical_offset;
                RectI32 rect{ left, top, static_cast<int32_t>(left + glyph.layout.width), static_cast<int32_t>(top + glyph.layout.height) };
                renderer->draw_text(glyph.srv_index, colour, rect);
            } else {
                rects.emplace_back();
            }

            cursor.x = new_x;
        }

        // Do vertical layout.

        int32_t text_bottom = cursor.y + glyph_state.metrics.line_height;
        do_vertical_layout(container, text.paragraph_alignment, text_bottom, rects);
    }
private:
    Glyph_Descriptor &get_glyph_descriptor(uint32_t code_point, Font_State &state, Glyph_State &glyph_state) {
        auto glyph_index_it = state.code_point_to_glyph_index.find(code_point);
        if (glyph_index_it != state.code_point_to_glyph_index.end()) {
            uint32_t glyph_index = (*glyph_index_it).second;
            Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index];
            return descriptor;
        } else {
            uint32_t glyph_index = state.font.get_glyph_index(code_point);
            state.code_point_to_glyph_index[code_point] = glyph_index;
            auto glyph_descriptor_it = glyph_state.glyph_index_to_glyph_descriptor.find(glyph_index);
            if (glyph_descriptor_it != glyph_state.glyph_index_to_glyph_descriptor.end()) {
                return *std::get<1>(glyph_descriptor_it.its);
            } else {
                if (!otf::is_whitespace(code_point)) {
                    otf::Glyph glyph = otf::rasterise_glyph(state.font, glyph_state.metrics, glyph_index);
                    Texture_Reference reference = renderer->upload_bitmap(std::move(glyph.bitmap), glyph.width, glyph.height);
                    otf::Glyph_Layout layout = static_cast<otf::Glyph_Layout>(glyph);
                    Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ layout, reference.srv_index };
                    return descriptor;
                } else {
                    otf::Glyph glyph = otf::get_whitespace_glyph(state.font, glyph_state.metrics, glyph_index);
                    otf::Glyph_Layout layout = static_cast<otf::Glyph_Layout>(glyph);
                    Glyph_Descriptor &descriptor = glyph_state.glyph_index_to_glyph_descriptor[glyph_index] = Glyph_Descriptor{ layout };
                    return descriptor;
                }
            }
        }
    }

    Glyph_State &get_glyph_state(Font_State &font_state, otf::Format &format) {
        std::map<otf::Format, Glyph_State>::iterator glyph_state_it = font_state.format_to_glyph_state.find(format);
        if (glyph_state_it == font_state.format_to_glyph_state.end()) {
            otf::Metrics metrics = otf::create_metrics(font_state.font, format);
            auto pair = std::make_pair(format, Glyph_State{ metrics });
            std::pair<std::map<otf::Format, Glyph_State>::iterator, bool> returned_pair = font_state.format_to_glyph_state.insert(pair);
            glyph_state_it = returned_pair.first;
        }
        return (*glyph_state_it).second;
    }

    static void do_vertical_layout(RectI32 &container, Paragraph_Alignment paragraph_alignment, int32_t text_bottom, std::span<RectI32> rects) {
        int32_t text_height = text_bottom - container.top;
        int32_t offset = 0;
        switch (paragraph_alignment) {
        case Paragraph_Alignment::Top:
            break;
        case Paragraph_Alignment::Middle: {
            // container_centre = (top + bottom) / 2
            // text_centre = (top + (top + text_height)) / 2
            // offset = container_centre - text_centre = (top + bottom) / 2 + (2 * top + text_height) / 2 = (3 * top + bottom + text_height) / 2
            offset = (container.top * 3 + container.bottom + text_height) / 2;
            break;
        }
        case Paragraph_Alignment::Bottom:
            offset = container.height() - text_height;
            break;
        }

        if (offset != 0) {
            std::ranges::for_each(rects, [&offset](RectI32 &rect) { rect = translate(rect, 0, offset); });
        }
    }

    static void do_horizontal_layout(RectI32 container, Text_Alignment text_alignment, int32_t text_width, std::span<RectI32> rects) {
        int32_t offset = 0;
        switch (text_alignment) {
        case Text_Alignment::Left:
            break;
        case Text_Alignment::Centre:
            offset = (container.width() - text_width) / 2;
            break;
        case Text_Alignment::Right:
            offset = container.width() - text_width;
            break;
        }

        if (offset == 0) {
            return;
        }

        std::ranges::for_each(rects, [offset](RectI32 &rect) { rect = translate(rect, offset, 0); });
    }
};

struct Application {
    w32::handle shutdown_event;
    Window window;
    Renderer renderer;
    Decoder decoder;
    Wrapper *wrapper = nullptr;
    Font_Manager fm;
    UI ui;
    Application(Wrapper *wrapper, Config &config);
    void on_connected();
    void receive(std::span<const std::byte> buffer);
    void send(Application_Header header, std::span<const std::byte> payload);
    void handle_window_events();
    void loop();
};

Application create_application(Wrapper *wrapper, Config &config);

struct Wrapper {
    Connection_Manager connection_manager;
    Message_Manager<Application, Connection> message_manager;
    Application application;
    [[nodiscard]] NV12_Render_State create_nv12_render_state(uint32_t width, uint32_t height, std::string_view name = "");
    Wrapper(Config &config);
};