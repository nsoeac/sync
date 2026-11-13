namespace layout {

template <Element T>
T &Manager::get(const Element_Reference &reference) {
    return std::get<T>(elements[reference]);
}

template <Element T, typename... Ts>
Element_Reference Manager::create_element(Ts &&...args) {
    size_t index = next_index++;
    elements.push_back(T{ index, std::forward<Ts>(args)... });
    return Element_Reference{ index };
}

template <Element T, typename... Ts>
Element_Reference Manager::add_child(const Element_Reference &parent, Ts &&...args) {
    Element_Reference child = create_element<T>(std::forward<Ts>(args)...);
    add_child_impl(parent, child);
    return child;
}

template <typename F>
bool Manager::any_child(const Row_Or_Column auto &parent, F functor) {
    auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

    for (size_t child_index : parent.children) {
        const auto &variant = get_variant(child_index);
        if (std::visit(do_f, variant)) {
            return true;
        }
    }

    return false;
}

template <typename F>
bool Manager::no_child(const Row_Or_Column auto &parent, F functor) {
    return !any_child(parent, functor);
}

template <typename F>
bool Manager::all_children(const Row_Or_Column auto &parent, F functor) {
    auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

    for (size_t child_index : parent.children) {
        const auto &variant = get_variant(child_index);
        if (!std::visit(do_f, variant)) {
            return false;
        }
    }

    return true;
}

template <typename F>
void Manager::for_each_child(Row_Or_Column auto &parent, F functor) {
    for (size_t child_index : parent.children) {
        auto &variant = get_variant(child_index);
        std::visit([&functor](auto &element) { functor(element); }, variant);
    }
}

template <Row_Or_Column T, typename F>
size_t Manager::count_children(T &element, F functor) {
    return std::ranges::count_if(element.children, [&](size_t index) {
        return std::visit([&](auto &child) { return functor(child); }, get_variant(index));
    });
}

template <Row_Or_Column T>
void Manager::size_child_elements(T &element) {
    const uint32_t base_grow_dimension = get_base_grow_dimension_for_children(element);

    auto dirty_non_fit_dim = [](auto &child) {
        return child.layout.dirty_dims()
            && !(std::holds_alternative<Fit>(child.layout.sizing.horizontal) || std::holds_alternative<Fit>(child.layout.sizing.vertical));
    };

    auto get_adjusted_grow_dimension_for_children = [&]() {
        uint32_t grow_dimension = base_grow_dimension;

        for_each_child(element, [&](auto &child) {
            if (is_unsized_grow_child(element, child)) {
                if (std::same_as<T, Row>) {
                    assert(!element.layout.dirty_width());
                    grow_dimension -= element.layout.width();
                } else {
                    assert(!element.layout.dirty_height());
                    grow_dimension -= element.layout.height();
                }
            }
        });

        return grow_dimension;
    };

    auto do_dynamic_grow = [&]() {
        assert(can_do_dynamic_grow_for_children(element));

        uint32_t grow_dimension = get_adjusted_grow_dimension_for_children();
        size_t unsized_count = count_children(element, [&](auto &child) { return is_unsized_grow_child(element, child); });
        assert(unsized_count > 0);

        for_each_child(element, [&](auto &child) {
            if (is_unsized_grow_child(element, child)) {
                child.layout.set_width(static_cast<uint32_t>(grow_dimension / unsized_count--));
                grow_dimension -= child.layout.width();
            }
        });

        assert(unsized_count == 0);
    };

    // Do non-Fit sizing.

    while (any_child(element, dirty_non_fit_dim)) {
        for_each_child(element, [&](auto &child) { do_trivial_sizing(element, child); });

        if (can_do_dynamic_grow_for_children(element)) {
            do_dynamic_grow();
        }

        for_each_child(element, [&](auto &child) {
            if constexpr (row_or_column(child)) {
                size_child_elements(child);
            }
        });
    }

    // Do Fit sizing.

    if (std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.horizontal)) {
        assert(all_children(element, [](auto &child) { return !child.layout.dirty_width(); }));

        uint32_t width = 0;
        for_each_child(element, [&](auto &child) { width += child.layout.width(); });
        element.layout.set_width(width);
    }

    if (!std::same_as<T, Row> && std::holds_alternative<Fit>(element.layout.sizing.vertical)) {
        assert(all_children(element, [](auto &child) { return !child.layout.dirty_height(); }));

        uint32_t height = 0;
        for_each_child(element, [&](auto &child) { height += child.layout.height(); });
        element.layout.set_height(height);
    }
}

template <Row_Or_Column T, Element U>
void Manager::do_trivial_sizing(T &element, U &child) {
    std::string width_string;
    std::string height_string;

    if (child.layout.dirty_width()) {
        if constexpr (has_do_horizontal_sizing(child)) {
            child.do_horizontal_sizing(*this, element.layout);
            width_string = std::format("Special horizontal sizing: {}", child.layout.width());
        } else if (!std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
            child.layout.set_width(element.layout.width());
            width_string = std::format("Grow horizontal sizing: {}", child.layout.width());
        } else if (std::holds_alternative<Fixed>(child.layout.sizing.horizontal)) {
            child.layout.set_width(std::get<Fixed>(child.layout.sizing.horizontal).value);
            width_string = std::format("Fixed horizontal sizing: {}", child.layout.width());
        }
    }

    if (child.layout.dirty_height()) {
        if constexpr (has_do_vertical_sizing(child)) {
            child.do_vertical_sizing(*this, element.layout);
            height_string = std::format("Special vertical sizing: {}", child.layout.height());
        } else if (std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
            child.layout.set_height(element.layout.height());
            height_string = std::format("Grow vertical sizing: {}", child.layout.height());
        } else if (std::holds_alternative<Fixed>(child.layout.sizing.vertical)) {
            child.layout.set_height(std::get<Fixed>(child.layout.sizing.vertical).value);
            height_string = std::format("Fixed vertical sizing: {}", child.layout.height());
        }
    }

    std::string parent_width = element.layout.dirty_width() ? " (has dirty width)" : std::format(" (width: {})", element.layout.width());
    std::string parent_height = element.layout.dirty_height() ? " (dirty height)" : std::format(" (height: {})", element.layout.height());
    if (!width_string.empty() || !height_string.empty()) {
        std::println("Trivial sizing for {} whose parent is {} {}{}", child, element, parent_width, parent_height);
        if (!width_string.empty()) std::println("\t{}", width_string);
        if (!height_string.empty()) std::println("\t{}", height_string);
    } else {
        std::println("Trivial sizing for {} whose parent is {} {}{} (no change)", child, element, parent_width, parent_height);
    }
}

template <Row_Or_Column T>
bool Manager::can_do_dynamic_grow_for_children(T &element) {
    bool any_child_blocks = any_child(element, [&](auto &child) -> bool {
        bool blocks = child_blocks_grow_sizing(element, child);

        if (blocks) {
            std::println("Child {} blocks grow sizing for {}", child.index, element.index);
        }

        return blocks;
    });
    return !any_child_blocks;
}

template <Element T>
void Manager::reset_layout(T &element) {
    element.layout.reset();

    if constexpr (row_or_column(element)) {
        for_each_child(element, [this](auto &child) { reset_layout(child); });
    }
}

}