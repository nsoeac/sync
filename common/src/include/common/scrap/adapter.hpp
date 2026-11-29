#pragma once

namespace lib {

template <std::ranges::continuous_range Container, typename Comparison = std::less, typename = std::enable_if_t<Comparison::is_transparent>>
struct sorted_unique_adapter : Container {
    using value_type = Container::value_type;

    // Inserts at the first position where Comparison is false for value.
    template <typename T>
    auto insert(T &&value) {
        auto it = std::ranges::lower_bound(static_cast<Container &>(*this), value);
        assert(it != this->end() ? *it != value : true);
        return this->insert(it, std::forward<T>(value));
    }
};

}