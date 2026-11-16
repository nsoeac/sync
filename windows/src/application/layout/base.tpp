namespace layout {

template <Element T>
Manager::Child_View Manager::child_view(const T &parent) {
    return Child_View{ parent_child_references, Reference{ parent.id } };
}

template <Element T>
Reference::Reference(const T &element) : Reference{ element.id } {}

template <Element T>
[[nodiscard]] T &Manager::get(Reference reference) {
    auto &variant = get_variant(reference);
    return std::get<T>(variant);
}

template <Element T, typename... Ts>
Reference Manager::create_element(Ts &&...args) {
    size_t id = next_id++;
    elements.push_back(T{ id, std::forward<Ts>(args)... });
    return Reference{ id };
}

template <Element T, typename... Ts>
[[nodiscard]] Reference Manager::add_child(Reference parent, Ts &&...args) {
    Reference child = create_element<T>(std::forward<Ts>(args)...);
    add_child_impl(parent, child);
    return child;
}

template <typename F>
bool Manager::any_child(const Has_Children auto &parent, F functor) {
    auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

    for (Reference child : child_view(parent)) {
        const auto &variant = get_variant(child);
        if (std::visit(do_f, variant)) {
            return true;
        }
    }

    return false;
}

template <typename F>
bool Manager::no_child(const Has_Children auto &parent, F functor) {
    return !any_child(parent, functor);
}

template <typename F>
bool Manager::all_children(const Has_Children auto &parent, F functor) {
    auto do_f = [&functor](const auto &element) -> bool { return functor(element); };

    for (Reference child : child_view(parent)) {
        const auto &variant = get_variant(child);
        if (!std::visit(do_f, variant)) {
            return false;
        }
    }

    return true;
}

template <typename F>
void Manager::for_each_child(Has_Children auto &parent, F functor) {
    for (Reference child : child_view(parent)) {
        auto &variant = get_variant(child);
        std::visit([&functor](auto &element) { functor(element); }, variant);
    }
}

template <Has_Children T, typename F>
size_t Manager::count_children(T &element, F functor) {
    return std::ranges::count_if(element.children, [&](size_t id) {
        return std::visit([&](auto &child) { return functor(child); }, get_variant(id));
    });
}

template <bool Horizontal, Has_Children T>
[[nodiscard]] bool Manager::size_fit_element_inner(T &element) {
    if (dirty_size<Horizontal>(element) && has_sizing<Horizontal, Fit>(element)) {
        if (no_child(element, [](auto &child) { return blocks_fit_sizing<Horizontal>(child); })) {
            uint32_t size = 0;
            for_each_child(element, [&size](auto &child) {
                if (part_of_fit_size<Horizontal>(child)) {
                    if constexpr (Horizontal ^ !Row_Like<T>) {
                        size += get_size<Horizontal>(child);
                    } else {
                        size = std::max(get_size<Horizontal>(child), size);
                    }
                }
            });
            set_size<Horizontal>(element, size);
            print_verbose("\tDid {} Fit sizing for {} ({} is now {})", Alignment_String<Horizontal>, element, Dimension_String<Horizontal>, get_size<Horizontal>(element));
            return true;
        }
    }
    return false;
}

template <bool Horizontal>
[[nodiscard]] bool Manager::blocks_grow_sizing(const Element auto &element) {
    bool blocks = dirty_size<Horizontal>(element) && !has_sizing<Horizontal, Grow>(element);
    if (blocks) print_verbose("Child {} blocks {} Grow sizing", element, Alignment_String<Horizontal>);
    return blocks;
}

template <bool Horizontal, typename T>
void Manager::do_base_sizing(T &element, const Vec2U32 &dimensions) {
    if (dirty_size<Horizontal>(element)) {
        if (has_sizing<Horizontal, Grow>(element)) {
            set_size<Horizontal>(element, Horizontal ? dimensions.x : dimensions.y);
            print_verbose("Base: Grow {} sizing: {}", Alignment_String<Horizontal>, get_size<Horizontal>(element));
        } else if (has_sizing<Horizontal, Fixed>(element)) {
            set_size<Horizontal>(element, get_sizing<Horizontal, Fixed>(element).value);
            print_verbose("Base: Fixed {} sizing: {}", Alignment_String<Horizontal>, get_size<Horizontal>(element));
        } else {
            throw std::runtime_error("Unexpected");
        }
    }
}

template <Has_Children T>
[[nodiscard]] bool Manager::size_fit_element(T &element) {
    bool anything_changed = false;
    anything_changed |= size_fit_element_inner<true>(element);
    anything_changed |= size_fit_element_inner<false>(element);
    return anything_changed;
}

template <Has_Children T>
[[nodiscard]] bool Manager::size_grow_child_elements(T &element) {
    static constexpr bool Horizontal = Row_Like<T>;

    // Check whether any child blocks Grow sizing.

    if (any_child(element, [](const auto &child) { return blocks_grow_sizing<Horizontal>(child); })) {
        return false;
    }

    if (dirty_size<Horizontal>(element)) {
        print_verbose("Element {} itself blocks {} Grow sizing", element, Alignment_String<Horizontal>);
        return false;
    }

    // Do Grow sizing.

    uint32_t size = get_inner_size<Horizontal>(element);
    size_t count = 0;
    for_each_child(element, [&size, &count](auto &child) { account_for_child_while_grow_sizing<Horizontal>(child, size, count); });

    if (count != 0) {
        print_verbose("Element {} has {} children for grow sizing", element, count);
    } else {
        return false;
    }

    print_verbose("{} children demand Grow sizing in {}", count, element);

    for_each_child(element, [&](auto &child) {
        if (dirty_size<Horizontal>(child) && has_sizing<Horizontal, Grow>(child)) {
            print_verbose("\tChild {} demands {} Grow sizing", child, Alignment_String<Horizontal>);
            set_size<Horizontal>(child, static_cast<uint32_t>(size / count--));
            size -= get_size<Horizontal>(child);
        }
    });

    assert(count == 0);
    return true;
}

template <Has_Children T>
[[nodiscard]] bool Manager::size_child_elements(T &element, bool base_case) {
    if constexpr (std::same_as<T, Scrollable_List>) {
        // A scrollable list needs to be sized before sizing its children.
        // TODO: Support Fit and add Shrink sizing (max size and the element can be smaller if its children are).

        if (element.layout.dirty_dims()) {
            return false;
        }

        if ((element.get_string_view == nullptr)
            || (element.populate_child_inner_heights == nullptr)
            || (element.did_contents_change == nullptr)
            || (element.define_user_data == nullptr)) {
            throw std::runtime_error("Missing callback for scrollable list");
        }

        bool needs_update = false;

        if (element.last_inner_width != element.layout.inner_width()) {
            element.last_inner_width = element.layout.inner_width();
            needs_update = true;
        }

        // We also need to update if the contents change.

        if (element.did_contents_change(application, &element, element.user_data)) {
            element.scroll_offset = 0;
            needs_update = true;
        }

        if (needs_update) {
            Reference scrollable_list_ref{ element };
            remove_children(scrollable_list_ref);
            element = get<Scrollable_List>(scrollable_list_ref);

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

    bool anything_changed_overall = false;
    bool anything_changed = true;
    while ((base_case && any_child(element, [](auto &child) { return child.layout.dirty_dims() || child.layout.dirty_child(); })) || (!base_case && anything_changed)) {
        anything_changed = false;

        for_each_child(element, [&](auto &child) {
            anything_changed |= do_trivial_sizing(element, child);
        });

        anything_changed |= size_grow_child_elements(element);

        if (element.layout.dirty_child()) {
            for_each_child(element, [&]<typename T>(T &child) {
                if constexpr (Has_Children<T>) {
                    anything_changed |= size_child_elements(child, false);
                }
            });
        }

        anything_changed |= size_fit_element(element);

        if (element.layout.dirty_child()) {
            if (all_children(element, [](auto &child) { return !(child.layout.dirty_dims() || child.layout.dirty_child()); })) {
                print_verbose("All children of {} are clean", element);
                element.layout.mark_children_clean();
                anything_changed = true;
            }
        }

        anything_changed_overall |= anything_changed;

        if (base_case && !anything_changed) {
            throw std::logic_error("Sizing stalled");
        }
    }

    return anything_changed_overall;
}

template <bool Horizontal, Has_Children T, Element U>
[[nodiscard]] std::string do_trivial_sizing_inner(Manager &manager, T &element, U &child) {
    // TODO: Get rid of these strings because we surely don't need them anymore?

    if (dirty_size<Horizontal>(child)) {
        if (has_sizing<Horizontal, Special>(child)) {
            if constexpr (Has_Do_Sizing<Horizontal, U>) {
                do_sizing<Horizontal>(element, manager, child);
                if (!dirty_size<Horizontal>(child)) {
                    return std::format("{}: Special {} sizing: {}", child, Alignment_String<Horizontal>, get_size<Horizontal>(child));
                }
            } else {
                throw std::invalid_argument(std::format("{}: Requested special sizing but type doesn't support it", child));
            }
        } else if ((Horizontal ^ Row_Like<T>) && has_sizing<Horizontal, Grow>(child) && !dirty_size<Horizontal>(element)) {
            set_size<Horizontal>(child, get_inner_size<Horizontal>(element));
            return std::format("{}: Grow {} sizing: {}", child, Alignment_String<Horizontal>, get_size<Horizontal>(child));
        } else if (has_sizing<Horizontal, Fixed>(child)) {
            set_size<Horizontal>(child, get_sizing<Horizontal, Fixed>(child).value);
            return std::format("{}: Fixed {} sizing: {}", child, Alignment_String<Horizontal>, get_size<Horizontal>(child));
        }
    }
    return {};
}

template <Has_Children T, Element U>
[[nodiscard]] bool Manager::do_trivial_sizing(T &element, U &child) {
    if (!child.layout.dirty_dims()) {
        return false;
    }

    if constexpr (!Has_Children<U>) {
        child.layout.mark_children_clean();
    }

    std::string width_string = do_trivial_sizing_inner<true>(*this, element, child);
    std::string height_string = do_trivial_sizing_inner<false>(*this, element, child);

    std::string parent_width = element.layout.dirty_width() ? " (has dirty width)" : std::format(" (width: {})", element.layout.width());
    std::string parent_height = element.layout.dirty_height() ? " (dirty height)" : std::format(" (height: {})", element.layout.height());
    if (!width_string.empty() || !height_string.empty()) {
        print_verbose("Trivial sizing for {} whose parent is {} {}{}", child, element, parent_width, parent_height);
        if (!width_string.empty()) print_verbose("\t{}", width_string);
        if (!height_string.empty()) print_verbose("\t{}", height_string);
        return true;
    } else {
        print_verbose("No trivial sizing for {} whose parent is {} {}{}", child, element, parent_width, parent_height);
        return false;
    }
}

template <Element T>
void Manager::reset_layout(T &element) {
    element.layout.reset();

    if constexpr (Has_Children<T>) {
        for_each_child(element, [this](auto &child) { reset_layout(child); });
    }
}

}