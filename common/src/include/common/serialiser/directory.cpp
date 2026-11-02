#include "serialiser.hpp"

Directory_Serialiser_Base::~Directory_Serialiser_Base() {
    close();
}

Directory_Serialiser::Directory_Serialiser(std::string_view path) : Directory_Serialiser_Base{ path } {}

void Directory_Serialiser::write(Serialisation_State &state) {
    if (complete) {
        throw std::runtime_error("Can't write from directory serialiser while complete");
    }

    while (!complete) {
        if (entry_opt == std::nullopt) {
            throw std::logic_error("Invalid state");
        }

        Directory_Entry_Serialiser &entry = *entry_opt;

        if (entry.complete()) {
            throw std::logic_error("Entry already completed");
        }

        entry.write(state);

        if (!entry.complete()) {
            return;
        } else {
            entry_opt = std::nullopt;
            next_entry();
        }
    }
}