#include "base.hpp"

namespace layout {

Fixed::Fixed(uint32_t value) : value{ value } {}

void Layout::set_pos(const Vec2I32 &pos) {
    pos_ = pos;
    dirty_pos_ = false;
}

void Layout::set_dims(const Vec2U32 &dims) {
    set_width(dims.x);
    set_height(dims.y);
}

void Layout::set_width(uint32_t width) {
    dims_.x = width;
    dirty_width_ = false;
}

void Layout::set_height(uint32_t height) {
    dims_.y = height;
    dirty_height_ = false;
}

void Layout::mark_children_clean() {
    dirty_child_ = false;
}

bool Layout::dirty_child() const {
    return dirty_child_;
}

Vec2I32 Layout::pos() const {
    assert(!dirty_pos());
    return pos_;
}

Vec2U32 Layout::dims() const {
    assert(!dirty_dims());
    return dims_;
}

uint32_t Layout::width() const {
    assert(!dirty_width());
    return dims_.x;
}

uint32_t Layout::height() const {
    assert(!dirty_height());
    return dims_.y;
}

void Layout::reset() {
    dirty_width_ = true;
    dirty_height_ = true;
    dirty_pos_ = true;
    dirty_child_ = true;
}

bool Layout::dirty() const {
    return dirty_dims() || dirty_pos() || dirty_child();
}

bool Layout::dirty_pos() const {
    return dirty_pos_;
}

bool Layout::dirty_dims() const {
    return dirty_width() || dirty_height();
}

bool Layout::dirty_width() const {
    return dirty_width_;
}

bool Layout::dirty_height() const {
    return dirty_height_;
}

RectI32 Layout::rect() const {
    RectI32 rect;
    rect.left = pos_.x + margin;
    rect.top = pos_.y + margin;
    rect.right = pos_.x + dims_.x - margin;
    rect.bottom = pos_.y + dims_.y - margin;
    return rect;
}

uint32_t Layout::inner_width() const {
    return width() - (margin + padding) * 2;
}

uint32_t Layout::inner_height() const {
    return height() - (margin + padding) * 2;
}

Manager::Manager(Application *application) : application{ application } {}

void Manager::reset_layout(const Element_Reference &element_reference) {
    std::visit([this](auto &element) { reset_layout(element); }, get_variant(element_reference));
}

void Manager::add_child_impl(const Element_Reference &parent, const Element_Reference &child) {
    auto add = [&child]<typename T>(T &element) {
        if constexpr (Row_Or_Column<T>) {
            element.children.push_back(child);
        } else {
            throw std::runtime_error("Can't add child to this element type");
        }
    };
    std::visit(add, elements[parent]);
}

Variant &Manager::get_variant(const Element_Reference &element_reference) {
    return elements[element_reference];
}

void Manager::size_elements(const Vec2U32 &dimensions, const Element_Reference &base_element) {
    std::println("SIZING START");

    std::visit(
        [this, &dimensions]<typename T>(T &element) {
            if (element.layout.dirty_width()) {
                if (std::holds_alternative<Grow>(element.layout.sizing.horizontal)) {
                    element.layout.set_width(dimensions.x);
                    std::println("Base: Grow horizontal sizing: {}", element.layout.width());
                } else if (std::holds_alternative<Fixed>(element.layout.sizing.horizontal)) {
                    element.layout.set_width(std::get<Fixed>(element.layout.sizing.horizontal).value);
                    std::println("Base: Fixed horizontal sizing: {}", element.layout.width());
                } else {
                    throw std::runtime_error("Unexpected");
                }
            }

            if (element.layout.dirty_height()) {
                if (std::holds_alternative<Grow>(element.layout.sizing.vertical)) {
                    element.layout.set_height(dimensions.y);
                    std::println("Base: Grow vertical sizing: {}", element.layout.height());
                } else if (std::holds_alternative<Fixed>(element.layout.sizing.vertical)) {
                    element.layout.set_height(std::get<Fixed>(element.layout.sizing.vertical).value);
                    std::println("Base: Fixed vertical sizing: {}", element.layout.height());
                } else {
                    throw std::runtime_error("Unexpected");
                }
            }

            assert(!element.layout.dirty_dims());

            if constexpr (Row_Or_Column<T>) {
                while (size_child_elements(element)) {}
            }
        },
        get_variant(base_element));
}

void Manager::layout_elements(const Element_Reference &base_element) {
    std::println("LAYOUT START");

    std::visit(
        [this]<typename T>(T &element) {
            assert(!element.layout.dirty_dims());
            element.layout.set_pos({});
            if constexpr (Row_Or_Column<T>) {
                layout_children(element);
            }
        },
        get_variant(base_element));

    std::println("LAYOUT END");
}

template <Row_Or_Column T>
void Manager::layout_children(T &element) {
    int32_t offset = static_cast<int32_t>(element.layout.margin + element.layout.padding);
    Vec2I32 cursor = element.layout.pos() + Vec2I32{ offset, offset };
    for_each_child(element, [&]<typename U>(U &child) {
        assert(!child.layout.dirty_dims());
        child.layout.set_pos(cursor);
        if constexpr (std::same_as<T, Row>) {
            cursor.x += child.layout.width();
            std::println("Row child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        } else {
            cursor.y += child.layout.height();
            std::println("Column child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        }

        if constexpr (Row_Or_Column<U>) {
            layout_children(child);
        }
    });
}

}