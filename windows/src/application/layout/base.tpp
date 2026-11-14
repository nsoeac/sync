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

template <bool Horizontal>
[[nodiscard]] bool blocks_fit_sizing(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.dirty_width() && !std::holds_alternative<Grow>(element.layout.sizing.horizontal);
    } else {
        return element.layout.dirty_height() && !std::holds_alternative<Grow>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
[[nodiscard]] bool part_of_fit_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return !element.layout.dirty_width() && !std::holds_alternative<Grow>(element.layout.sizing.horizontal); // Second condition is implicit.
    } else {
        return !element.layout.dirty_height() && !std::holds_alternative<Grow>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
void set_size(Element auto &element, uint32_t size) {
    if constexpr (Horizontal) {
        element.layout.set_width(size);
    } else {
        element.layout.set_height(size);
    }
}

template <bool Horizontal>
[[nodiscard]] uint32_t get_size(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.width();
    } else {
        return element.layout.height();
    }
}

template <bool Horizontal>
std::string_view Alignment_String = Horizontal ? "Horizontal"sv : "Vertical"sv;

template <bool Horizontal>
std::string_view Dimension_String = Horizontal ? "Width"sv : "Height"sv;

template <bool Horizontal>
[[nodiscard]] bool dirty_dimension(const Element auto &element) {
    if constexpr (Horizontal) {
        return element.layout.dirty_width();
    } else {
        return element.layout.dirty_height();
    }
}

template <bool Horizontal, Sizing_Type U>
[[nodiscard]] bool has_sizing(const Element auto &element) {
    if constexpr (Horizontal) {
        return std::holds_alternative<U>(element.layout.sizing.horizontal);
    } else {
        return std::holds_alternative<U>(element.layout.sizing.vertical);
    }
}

template <bool Horizontal>
[[nodiscard]] bool Manager::size_fit_element_inner(Element auto &element) {
    if (dirty_dimension<Horizontal>(element) && has_sizing<Horizontal, Fit>(element)) {
        if (no_child(element, [](auto &child) { return blocks_fit_sizing<Horizontal>(child); })) {
            uint32_t size = 0;
            for_each_child(element, [&size](auto &child) { if (part_of_fit_size<Horizontal>(child)) size += get_size<Horizontal>(child); });
            set_size<Horizontal>(element, size);
            std::println("\tDid {} Fit sizing for {} ({} is now {})", Alignment_String<Horizontal>, element, Dimension_String<Horizontal>, get_size<Horizontal>(element));
            return true;
        }
    }
    return false;
}

template <Row_Or_Column T>
[[nodiscard]] bool Manager::size_fit_element(T &element) {
    bool anything_changed = false;
    anything_changed |= size_fit_element_inner<true>(element);
    anything_changed |= size_fit_element_inner<false>(element);
    return anything_changed;
}

template <Row_Or_Column T>
[[nodiscard]] bool Manager::size_grow_child_elements(T &element) {
    // Check whether any child blocks Grow sizing.

    if (any_child(element, [](const auto &child) {
            if constexpr (std::same_as<T, Row>) {
                bool blocks = child.layout.dirty_width() && !std::holds_alternative<Grow>(child.layout.sizing.horizontal);
                if (blocks) {
                    std::println("Child {} blocks horizontal Grow sizing", child);
                }
                return blocks;
            } else {
                bool blocks = child.layout.dirty_height() && !std::holds_alternative<Grow>(child.layout.sizing.vertical);
                if (blocks) {
                    std::println("Child {} blocks vertical Grow sizing", child);
                }
                return blocks;
            }
        })) {
        return false;
    }

    // Do Grow sizing.

    uint32_t size;
    if constexpr (std::same_as<T, Row>) {
        if (!element.layout.dirty_width()) {
            size = element.layout.inner_width();
        } else {
            std::println("Element {} itself blocks horizontal Grow sizing", element);
            return false;
        }
    } else {
        if (!element.layout.dirty_height()) {
            size = element.layout.inner_height();
        } else {
            std::println("Element {} itself blocks vertical Grow sizing", element);
            return false;
        }
    }

    size_t count = 0;
    for_each_child(element, [&size, &count](auto &child) {
        if constexpr (std::same_as<T, Row>) {
            if (child.layout.dirty_width() && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
                ++count;
            }
            if (!child.layout.dirty_width()) {
                size -= child.layout.width();
            }
        } else {
            if (child.layout.dirty_height() && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
                ++count;
            }
            if (!child.layout.dirty_height()) {
                size -= child.layout.height();
            }
        }
    });

    if (count != 0) {
        std::println("Element {} has {} children for grow sizing", element, count);
    } else {
        return false;
    }

    std::println("{} children demand Grow sizing in {}", count, element);

    for_each_child(element, [&](auto &child) {
        if constexpr (std::same_as<T, Row>) {
            if (child.layout.dirty_width() && std::holds_alternative<Grow>(child.layout.sizing.horizontal)) {
                std::println("\tChild {} demands Grow sizing", child);
                child.layout.set_width(static_cast<uint32_t>(size / count--));
                size -= child.layout.width();
            }
        } else {
            if (child.layout.dirty_height() && std::holds_alternative<Grow>(child.layout.sizing.vertical)) {
                std::println("\tChild {} demands Grow sizing", child);
                child.layout.set_height(static_cast<uint32_t>(size / count--));
                size -= child.layout.height();
            }
        }
    });

    assert(count == 0);
    return true;
}

template <Row_Or_Column T>
[[nodiscard]] bool Manager::size_child_elements(T &element) {
    bool anything_changed_overall = false;
    bool anything_changed;
    do {
        anything_changed = false;

        for_each_child(element, [&](auto &child) {
            if (do_trivial_sizing(element, child)) {
                anything_changed = true;
            }
        });

        if (size_grow_child_elements(element)) {
            anything_changed = true;
        }

        for_each_child(element, [&](auto &child) {
            if constexpr (row_or_column(child)) {
                if (element.layout.dirty_child()) {
                    if (size_child_elements(child)) {
                        anything_changed = true;
                    }
                }
            }
        });

        if (size_fit_element(element)) {
            anything_changed = true;
        }

        if (all_children(element, [](auto &child) { return !(child.layout.dirty_dims() || child.layout.dirty_child()); })) {
            std::println("All children of {} are clean", element);
            element.layout.mark_children_clean();
        }

        if (anything_changed) {
            anything_changed_overall = true;
        }
    } while (anything_changed);

    return anything_changed_overall;
}

template <Row_Or_Column T, Element U>
[[nodiscard]] bool Manager::do_trivial_sizing(T &element, U &child) {
    std::string width_string;
    std::string height_string;

    if (!child.layout.dirty_dims()) {
        return false;
    }

    if constexpr (!row_or_column(child)) {
        child.layout.mark_children_clean();
    }

    if (child.layout.dirty_width()) {
        if constexpr (has_do_horizontal_sizing(child)) {
            child.do_horizontal_sizing(*this, element.layout);
            if (!child.layout.dirty_width()) {
                width_string = std::format("Special horizontal sizing: {}", child.layout.width());
            }
        } else if (std::same_as<T, Column> && std::holds_alternative<Grow>(child.layout.sizing.horizontal) && !element.layout.dirty_width()) {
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
            if (!child.layout.dirty_height()) {
                height_string = std::format("Special vertical sizing: {}", child.layout.height());
            }
        } else if (std::same_as<T, Row> && std::holds_alternative<Grow>(child.layout.sizing.vertical) && !element.layout.dirty_height()) {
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
        return true;
    } else {
        std::println("No trivial sizing for {} whose parent is {} {}{}", child, element, parent_width, parent_height);
        return false;
    }
}

template <Element T>
void Manager::reset_layout(T &element) {
    element.layout.reset();

    if constexpr (row_or_column(element)) {
        for_each_child(element, [this](auto &child) { reset_layout(child); });
    }
}

}