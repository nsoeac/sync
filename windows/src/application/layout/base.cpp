#include "base.hpp"

namespace layout {

bool hovered(const layout::Checkbox &checkbox) {
    return checkbox.hover_start != std::chrono::steady_clock::time_point{};
}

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

Manager::Parent_Child_Reference::Parent_Child_Reference(Reference parent, Reference child) : parent{ parent }, child{ child } {}

Reference::Reference(size_t id) : id{ id } {
    assert(valid_reference(id));
}

std::strong_ordering Reference::operator<=>(const Reference &other) const {
    assert(valid_reference(id));
    assert(valid_reference(other.id));
    return id <=> other.id;
}

bool Reference::operator==(const Reference &other) const {
    return id == other.id;
}

bool Reference::valid_reference(size_t id) {
    return id != 0;
}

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

Manager::Child_View::Child_View(const std::vector<Parent_Child_Reference> &vector, Reference parent) : span{ vector }, parent{ parent } {
    print_verbose("Constructed for {}", parent);
}

Manager::Child_View::Iterator::Iterator(std::span<const Parent_Child_Reference>::const_iterator begin, std::span<const Parent_Child_Reference>::const_iterator end, Reference parent) :
    current_{ begin },
    end_{ end },
    parent{ parent } {
    to_next_valid();
    if (current_ != end_) {
        print_verbose("Constructed for {}; looking at valid reference {}", parent, *current_);
    } else {
        print_verbose("Constructed for {}; looking at invalid reference", parent);
    }
}

Reference Manager::Child_View::Iterator::operator*() const {
    if (current_ != end_) {
        print_verbose("Dereferencing child {} for {}", (*current_).child, parent);
    } else {
        print_error("Invalid dereference for {}", parent);
    }
    return (*current_).child;
}

Manager::Child_View::Iterator &Manager::Child_View::Iterator::operator++() {
    ++current_;
    to_next_valid();
    if (current_ != end_) {
        print_verbose("Advanced to {} looking for {}", *current_, parent);
    } else {
        print_verbose("Advanced to end looking for {}", parent);
    }
    return *this;
}

bool Manager::Child_View::Iterator::operator==(const Iterator &other) const { return current_ == other.current_; }

void Manager::Child_View::Iterator::to_next_valid() {
    if (current_ != end_) {
        print_verbose("Currently looking at {}; advancing to next valid for {}", *current_, parent);
    } else {
        print_verbose("Currently looking at invalid; advancing for {}", parent);
    }

    while ((current_ != end_) && ((*current_).parent != parent)) {
        print_verbose("Skipping {} while looking for children of {}", *current_, parent);
        ++current_;
    }

    if (current_ != end_) {
        print_verbose("Advanced to {} for {}", *current_, parent);
    } else {
        print_verbose("Advanced to end for {}", parent);
    }
}

Manager::Child_View::Iterator Manager::Child_View::begin() const { return Iterator{ span.cbegin(), span.cend(), parent }; };
Manager::Child_View::Iterator Manager::Child_View::end() const { return Iterator{ span.cend(), span.cend(), parent }; };

void Manager::reset_layout(Reference element_reference) {
    std::visit([this](auto &element) { reset_element(element); }, get_variant(element_reference));
}

void Manager::add_child_impl(Reference parent, Reference child) {
    auto add = [this, &parent, &child]<typename T>(const T &) {
        if constexpr (Has_Children<T>) {
            Parent_Child_Reference reference{ parent, child };
            auto insert_it = std::ranges::lower_bound(parent_child_references, reference);
            parent_child_references.insert(insert_it, reference);
        } else {
            throw std::runtime_error("Can't add child to this element type");
        }
    };
    std::visit(add, get_variant(parent));
}

void Manager::size_elements(const Vec2U32 &dimensions, Reference base_element) {
    std::visit(
        [this, &dimensions]<typename T>(T &element) {
            do_base_sizing<true>(element, dimensions);
            do_base_sizing<false>(element, dimensions);

            assert(!element.layout.dirty_dims());

            if constexpr (Has_Children<T>) {
                std::ignore = size_child_elements(element);
            }
        },
        get_variant(base_element));
}

void Manager::layout_elements(Reference base_element) {
    std::visit(
        [this]<typename T>(T &element) {
            assert(!element.layout.dirty_dims());
            element.layout.set_pos({});
            if constexpr (Has_Children<T>) {
                layout_children(element);
            }
        },
        get_variant(base_element));
}

Variant &Manager::get_variant(Reference reference) {
    return elements.at(reference);
}

template <Has_Children T>
static Vec2I32 get_cursor(T &element) {
    int32_t offset = static_cast<int32_t>(element.layout.margin + element.layout.padding);
    if constexpr (!std::same_as<T, Scrollable_List>) {
        Vec2I32 cursor = element.layout.pos() + Vec2I32{ offset, offset };
        return cursor;
    } else {
        if (element.child_end_offsets.empty()) {
            assert(element.scroll_offset == 0);
            Vec2I32 cursor = element.layout.pos() + Vec2I32{ offset, offset };
            return cursor;
        } else if (element.first_child_index == 0) {
            Vec2I32 cursor = element.layout.pos() + Vec2I32{ offset, offset - element.scroll_offset };
            return cursor;
        } else {
            int32_t start_offset = element.child_end_offsets[element.first_child_index - 1]; // TODO: Account for spacing between children when added.
            int32_t vertical_offset = start_offset - element.scroll_offset;
            assert(vertical_offset <= 0); // Because the first element will always start either at the top edge or above it.
            Vec2I32 cursor = element.layout.pos() + Vec2I32{ offset, offset + vertical_offset };
            return cursor;
        }
    }
}

template <Has_Children T>
void Manager::layout_children(T &element) {
    Vec2I32 cursor = get_cursor(element);
    for_each_child(element, [&]<typename U>(U &child) {
        assert(!child.layout.dirty_dims());
        child.layout.set_pos(cursor);
        if constexpr (Row_Like<T>) {
            cursor.x += child.layout.width();
            print_verbose("Row child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        } else {
            cursor.y += child.layout.height();
            print_verbose("Column child laid out: {} at {} (size is {})", child, child.layout.pos(), child.layout.dims());
        }

        if constexpr (Has_Children<U>) {
            layout_children(child);
        }
    });
}

void Manager::remove_element(Reference reference) {
    assert(elements.erase(reference) != 0);
}

void Manager::remove_children(Reference reference) {
    auto overloads = Overloads{
        [&]<Has_Children T>(T &element) {
            auto predicate = [&reference](const Parent_Child_Reference &pcr) { return pcr.parent == reference; };
            auto child_references = std::views::filter(parent_child_references, predicate);

            size_t count = 0;

            for (const Parent_Child_Reference &pcr : child_references) {
                print_info("Removing {} which is a child of {}", pcr.child, pcr.parent);
                remove_element(pcr.child);
                ++count;
            }

            std::erase_if(parent_child_references, predicate);

            print_debug("Removed {} children from {}", count, element);
        },
        [](auto &) {
            throw std::runtime_error("Can't remove children for an element that's not a row or column");
        }
    };

    auto &variant = get_variant(reference);
    std::visit(overloads, variant);
}

void Manager::size_element(Scrollable_List &element) {
    // A scrollable list needs to be sized before sizing its children.
    // TODO: Support Fit and add Shrink sizing (max size and the element can be smaller if its children are).

    if (element.layout.dirty_dims()) {
        return;
    }

    if ((element.get_string_view == nullptr)
        || (element.populate_child_inner_heights == nullptr)
        || (element.did_contents_change == nullptr)
        || (element.define_user_data == nullptr)) {
        throw std::runtime_error("Missing callback for scrollable list");
    }

    bool needs_update = false;

    if (element.last_inner_width != element.layout.inner_width()) {
        print_info("Sizing scrollable list because its width changed");
        element.last_inner_width = element.layout.inner_width();
        needs_update = true;
    }

    if (element.last_scroll_offset != element.scroll_offset) {
        if (element.scroll_offset >= 0) {
            print_info("Sizing scrollable list because its scroll changed tp {}", element.scroll_offset);
            element.last_scroll_offset = element.scroll_offset;
            needs_update = true;
        } else {
            print_info("Scrollable list scrolled beyond top; clamping scroll");
            if (element.last_scroll_offset != 0) {
                needs_update = true;
            }
            element.scroll_offset = 0;
            element.last_scroll_offset = 0;
        }
    }

    // We also need to update if the contents change.

    if (element.did_contents_change(application, &element, element.user_data)) {
        print_info("Sizing scrollable list because its contents changed");
        element.scroll_offset = 0;
        needs_update = true;
    }

    if (needs_update) {
        Reference scrollable_list_ref{ element };
        remove_children(scrollable_list_ref);
        element.populate_child_inner_heights(application, &element, element.user_data);

        if (element.child_inner_heights.empty()) {
            element.scroll_offset = 0;
        } else {
            for (uint32_t &child_inner_height : element.child_inner_heights) {
                child_inner_height += TEXT_PAD * 2; // TODO: Get this from a 'template' of a child Button.
            }

            // Work out the cumulative offsets for the end of each child Button.

            element.child_end_offsets.clear();
            element.child_end_offsets.resize(element.child_inner_heights.size());
            std::inclusive_scan(element.child_inner_heights.begin(), element.child_inner_heights.end(), element.child_end_offsets.begin());

            element.scroll_offset = std::min<int32_t>(element.child_end_offsets.back(), element.scroll_offset);

            auto first = std::ranges::lower_bound(element.child_end_offsets, static_cast<uint32_t>(element.scroll_offset));
            auto last = std::ranges::upper_bound(element.child_end_offsets, static_cast<uint32_t>(element.scroll_offset + element.layout.inner_height()));
            element.first_child_index = std::distance(element.child_end_offsets.begin(), first);
            size_t last_index = std::distance(element.child_end_offsets.begin(), last);

            for (size_t child_index : std::views::iota(element.first_child_index, last_index)) {
                layout::Reference button_ref = add_child<layout::Button>(scrollable_list_ref);
                layout::Button &button = get<layout::Button>(button_ref);
                button.text = element.get_string_view(application, element.user_data, child_index);
                button.layout.sizing.horizontal = layout::Grow{};
                button.layout.sizing.vertical = layout::Special{};
                button.layout.padding = TEXT_PAD;
                button.user_data = element.define_user_data(application, &element, element.user_data, child_index);
                button.on_click = forward_click_to_application;
            }
        }
    }
}

}