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

void Layout::set_inner_width(uint32_t width) {
    set_width(width + (padding + margin) * 2);
}

void Layout::set_inner_height(uint32_t height) {
    set_height(height + (padding + margin) * 2);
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
    return width() - offset() * 2;
}

uint32_t Layout::inner_height() const {
    return height() - offset() * 2;
}

uint32_t Layout::offset() const {
    return margin + padding;
}

Manager::Manager(Application *application) : application{ application } {}

Manager::Parent_Child_Reference::Parent_Child_Reference(Element_Reference parent, Element_Reference child) : parent{ parent }, child{ child } {}

std::strong_ordering Manager::Parent_Child_Reference::operator<=>(const Parent_Child_Reference &right) const {
    auto parent_comp = parent <=> right.parent;
    if (parent_comp != std::strong_ordering::equal) {
        return parent_comp;
    } else {
        return child <=> right.child;
    }
}

bool Manager::Parent_Child_Reference::operator==(const Parent_Child_Reference &right) const {
    return (parent == right.parent) && (child == right.child);
}

Manager::Child_View::Child_View(const std::vector<Parent_Child_Reference> &vector, const Element_Reference &parent) : span{ vector }, parent{ parent } {}

Manager::Child_View::Iterator::Iterator(std::span<const Parent_Child_Reference>::const_iterator begin, std::span<const Parent_Child_Reference>::const_iterator end, const Element_Reference &parent) :
    current_{ begin },
    end_{ end },
    parent{ parent } {
    to_next_valid();
}

Element_Reference Manager::Child_View::Iterator::operator*() const {
    return (*current_).child;
}

Manager::Child_View::Iterator &Manager::Child_View::Iterator::operator++() {
    ++current_;
    to_next_valid();
    return *this;
}

bool Manager::Child_View::Iterator::operator==(const Iterator &other) const { return current_ == other.current_; }

void Manager::Child_View::Iterator::to_next_valid() {
    while ((current_ != end_) && ((*current_).parent != parent)) {
        ++current_;
    }
}

Manager::Child_View::Iterator Manager::Child_View::begin() const { return Iterator{ span.cbegin(), span.cend(), parent }; };
Manager::Child_View::Iterator Manager::Child_View::end() const { return Iterator{ span.cend(), span.cend(), parent }; };

void Manager::reset_layout(const Element_Reference &element_reference) {
    std::visit([this](auto &element) { reset_layout(element); }, get_variant(element_reference));
}

void Manager::add_child_impl(const Element_Reference &parent, const Element_Reference &child) {
    auto add = [this, &parent, &child]<typename T>(const T &) {
        if constexpr (Row_Or_Column<T>) {
            Parent_Child_Reference reference{ parent, child };
            auto insert_it = std::ranges::lower_bound(parent_child_references, reference);
            parent_child_references.insert(insert_it, reference);
        } else {
            throw std::runtime_error("Can't add child to this element type");
        }
    };
    std::visit(add, get_variant(parent));
}

void Manager::size_elements(const Vec2U32 &dimensions, const Element_Reference &base_element) {
    std::visit(
        [this, &dimensions]<typename T>(T &element) {
            do_base_sizing<true>(element, dimensions);
            do_base_sizing<false>(element, dimensions);

            assert(!element.layout.dirty_dims());

            if constexpr (Row_Or_Column<T>) {
                std::ignore = size_child_elements(element);
            }
        },
        get_variant(base_element));
}

void Manager::layout_elements(const Element_Reference &base_element) {
    std::visit(
        [this]<typename T>(T &element) {
            assert(!element.layout.dirty_dims());
            element.layout.set_pos({});
            if constexpr (Row_Or_Column<T>) {
                layout_children(element);
            }
        },
        get_variant(base_element));
}

Variant &Manager::get_variant(const Element_Reference &reference) {
    auto lower_bound = std::ranges::lower_bound(elements, reference, {}, [&reference](const auto &variant) {
        return std::visit([&reference](const auto &element) { return element.index; }, variant);
    });

    if (lower_bound != elements.end()) {
        assert(std::visit([](const auto &element) { return element.index; }, *lower_bound) == reference);
        return *lower_bound;
    } else {
        throw std::runtime_error("Element not found");
    }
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
            print_verbose("Row child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        } else {
            cursor.y += child.layout.height();
            print_verbose("Column child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        }

        if constexpr (Row_Or_Column<U>) {
            layout_children(child);
        }
    });
}

}