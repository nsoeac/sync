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

Vec2U32 Layout::inner_dims() const {
    uint32_t adjustment = offset() * 2;
    return Vec2U32{ width() - adjustment, height() - adjustment };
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

Manager::Child_View::Child_View(std::multimap<Reference, Reference>::iterator begin, std::multimap<Reference, Reference>::iterator end) : begin_{ begin }, end_{ end } {}

Manager::Child_View::Iterator::Iterator(std::multimap<Reference, Reference>::iterator begin, std::multimap<Reference, Reference>::iterator end) : current_{ begin }, end_{ end } {}

Reference Manager::Child_View::Iterator::operator*() const {
    return (*current_).second;
}

Manager::Child_View::Iterator &Manager::Child_View::Iterator::operator++() {
    ++current_;
    return *this;
}

bool Manager::Child_View::Iterator::operator==(const Iterator &other) const { return current_ == other.current_; }

Manager::Child_View::Iterator Manager::Child_View::begin() const { return Iterator{ begin_, end_ }; };
Manager::Child_View::Iterator Manager::Child_View::end() const { return Iterator{ end_, end_ }; };

void Manager::reset_layout(Reference element_reference) {
    std::visit([this](auto &element) { reset_element(element); }, get_variant(element_reference));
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
    return storage.get_variant(reference);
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
    storage.remove_element(reference);
}

void Manager::remove_children(Reference reference) {
    storage.remove_children(reference);
}

void Manager::size_element(Scrollable_List &element) {
    // A scrollable list needs to be sized before sizing its children.
    // TODO: Support Fit and add Shrink sizing (max size and the element can be smaller if its children are).

    if (element.layout.dirty_dims()) {
        return;
    }

    if ((element.get_data == nullptr)
        || (element.populate_child_inner_heights == nullptr)
        || (element.did_contents_change == nullptr)) {
        throw std::runtime_error("Missing callback for scrollable list");
    }

    bool needs_update = false;

    if (element.last_inner_dims != element.layout.inner_dims()) {
        print_info("Sizing scrollable list because its width changed");
        element.last_inner_dims = element.layout.inner_dims();
        needs_update = true;
    }

    if (element.last_scroll_offset != element.scroll_offset) {
        if (element.scroll_offset >= 0) {
            print_info("Sizing scrollable list because its scroll changed to {}", element.scroll_offset);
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

        element.child_inner_heights.clear();
        element.populate_child_inner_heights(application, &element, element.user_data);
        std::ranges::transform(element.child_inner_heights.begin(), element.child_inner_heights.end(), element.child_inner_heights.begin(), [](uint32_t height) { return height + TEXT_PAD * 2; });
        element.child_end_offsets.clear();
        element.child_end_offsets.resize(element.child_inner_heights.size());
        std::inclusive_scan(element.child_inner_heights.begin(), element.child_inner_heights.end(), element.child_end_offsets.begin());

        needs_update = true;
    }

    if (needs_update) {
        Reference scrollable_list_ref{ element };
        remove_children(scrollable_list_ref);

        if (element.child_inner_heights.empty()) {
            element.scroll_offset = 0;
        } else {
            uint32_t max_scroll_offset;
            if (element.child_end_offsets.size() >= 2) {
                max_scroll_offset = element.child_end_offsets[element.child_end_offsets.size() - 2];
                print_debug("More than one child so max scroll offset is the second-to-last child end offset which is {}", max_scroll_offset);
            } else {
                max_scroll_offset = 0;
                print_debug("Only one child so max scroll offset is zero");
            }

            element.scroll_offset = std::min<int32_t>(max_scroll_offset, element.scroll_offset);
            element.last_scroll_offset = element.scroll_offset;

            auto first = std::ranges::lower_bound(element.child_end_offsets, static_cast<uint32_t>(element.scroll_offset));
            auto last = std::ranges::upper_bound(first, element.child_end_offsets.end(), static_cast<uint32_t>(element.scroll_offset + element.layout.inner_height()));
            element.first_child_index = std::distance(element.child_end_offsets.begin(), first);
            size_t last_index = std::distance(element.child_end_offsets.begin(), last);
            last_index = std::min(last_index + 1, element.child_end_offsets.size());

            const size_t count = last_index - element.first_child_index;

            element.child_string_views.clear();
            element.child_user_datas.clear();

            element.get_data(application, element.user_data, element.first_child_index, count, element.child_string_views, element.child_user_datas);

            for (size_t i = 0; i < count; ++i) {
                layout::Reference button_ref = add_child<layout::Button>(scrollable_list_ref);
                layout::Button &button = get<layout::Button>(button_ref);
                button.text = element.child_string_views[i];
                button.layout.sizing.horizontal = layout::Grow{};
                button.layout.sizing.vertical = layout::Special{};
                button.layout.padding = TEXT_PAD;
                button.user_data = element.child_user_datas[i];
                button.on_click = forward_click_to_application;
            }
        }
    }
}

[[nodiscard]] Variant &Manager::Storage::get_variant(Reference reference) {
    return *elements.at(reference);
}

void Manager::Storage::remove_children(Reference reference) {
    add_children_to_elements_pending_deletion(reference);
    remove_elements_pending_deletion();
}

void Manager::Storage::remove_element(Reference reference) {
    remove_children(reference);
    nullify_element(reference);

    // Remove relations where this element is the child.

    for (auto it = relations.begin(); it != relations.end();) {
        auto &pair = *it;
        if (pair.second == reference) {
            it = relations.erase(it);
        } else {
            ++it;
        }
    }
}

void Manager::Storage::add_children_to_elements_pending_deletion(Reference reference) {
    auto [start, end] = relations.equal_range(reference);
    for (auto it = start; it != end; ++it) {
        Reference child_reference = (*it).second;
        elements_pending_deletion.push_back(child_reference);
        add_children_to_elements_pending_deletion(child_reference);
    }

    relations.erase(start, end);
}

void Manager::Storage::nullify_element(Reference reference) {
    std::optional<Variant> &optional = elements.at(reference);
    optional = std::nullopt;
}

void Manager::Storage::remove_elements_pending_deletion() {
    for (Reference reference : elements_pending_deletion) {
        nullify_element(reference);
    }
    elements_pending_deletion.clear();
}

[[nodiscard]] Reference Manager::Storage::next_available_reference() {
    for (auto &pair : elements) {
        if (!pair.second.has_value()) {
            return pair.first;
        }
    }

    print_debug("Manager storage expanded to {} element(s)", next_id);

    Reference new_reference{ next_id++ };
    auto [iterator, insert_result] = elements.insert_or_assign(new_reference, std::nullopt);
    assert(insert_result);

    return new_reference;
}

[[nodiscard]] Manager::relations_range Manager::Storage::child_reference_range(Reference reference) {
    return relations.equal_range(reference);
}

}