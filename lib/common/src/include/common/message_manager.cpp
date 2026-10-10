#include "message_manager.hpp"
#include "utility.hpp"

bool Inbound_Message::complete() const {
    return std::ranges::all_of(packet_statuses, std::identity());
}

size_t Inbound_Message::remaining() const {
    return packet_count - std::ranges::count(packet_statuses, true);
}

void Index_Tracking::reset() {
    lowest_unhandled = 0;
    handled.clear();
}

bool Index_Tracking::is_handled(uint64_t index) const {
    if (index < lowest_unhandled) {
        return true;
    }

    if (std::ranges::find(handled, index) != handled.end()) {
        return true;
    }

    return false;
}

void Index_Tracking::handle(uint64_t index) {
    if (is_handled(index)) {
        return;
    }

    if (index == lowest_unhandled) {
        lowest_unhandled++;
    } else {
        auto insert_it = std::ranges::lower_bound(handled, index);
        if (insert_it != handled.end()) {
            assert(*insert_it != index); // Duplicates `is_handled` check above.
        }
        handled.insert(insert_it, index);
    }

    while (!handled.empty() && (lowest_unhandled == handled.front())) {
        lowest_unhandled++;
        handled.erase(handled.begin());
    }
}

void Inbound_State::reset() {
    std::scoped_lock lock(mutex);
    messages.clear();
    indices.reset();
    highest_index_encountered_plus_one = 0;
}

void Outbound_State::reset() {
    std::scoped_lock lock(mutex);
    messages.clear();
    indices.reset();
    next_message_index = 0;
}