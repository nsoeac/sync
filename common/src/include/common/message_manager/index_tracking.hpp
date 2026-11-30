#pragma once

#include "base.hpp"

namespace lib {

namespace mm {

template <std::ranges::contiguous_range Container>
struct Index_Tracking {
    using T = Container::value_type;
    T lowest_unhandled = 0;
    Container handled;

    bool is_handled(T index) const {
        if (index < lowest_unhandled) {
            return true;
        }

        return std::ranges::binary_search(handled, index);
    }

    void handle(T index) {
        if (is_handled(index)) {
            return;
        }

        if (index == lowest_unhandled) {
            lowest_unhandled++;
        } else {
            auto it = std::ranges::lower_bound(handled, index);
            handled.insert(it, index);
        }

        auto it = std::ranges::find_if(handled, [this](auto index) {
            if (index == lowest_unhandled) {
                lowest_unhandled++;
                return true;
            } else {
                return false;
            }
        });

        auto right_subrange = std::ranges::rotate(handled, it);
        handled.resize(std::distance(handled.begin(), right_subrange.begin()));
    }
};

using stream_indices_type = inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>;
using Stream_Index_Tracking = Index_Tracking<inplace_vector<Packet_Index, STREAM_MAX_PACKET_COUNT>>;

}

}