#include "request.hpp"

Request_Base::Request_Base(size_t id) : id{ id } {}

Directory_Listing_Request::Directory_Listing_Request(size_t id, std::string_view path, Request_Event_Queue *events_out, lib::mm::Message_Manager_Handle *sink) : Request_Base{ id }, serialiser{ path }, sink{ sink }, events_out{ events_out } {
    thread = { &Directory_Listing_Request::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Request::loop() {
    wait_objects[0] = thread.stop_token();
    wait_objects[1] = sink->producer_synchronisation_handle();

    while (!serialiser.complete) {
        DWORD wait_result = w32::wait_for_multiple_objects(wait_objects);
        switch (wait_result) {
        case 0: {
            events_out->push(Request_Stopped{ static_cast<Request_Base &>(*this) });
            return;
        }
        case 1: {
            lib::inplace_vector<std::byte, lib::mm::PAYLOAD_SIZE> payload;
            Serialisation_State state{ payload };
            serialiser.write(state);

            if (serialiser.complete) {
                events_out->push(Request_Complete{ static_cast<Request_Base &>(*this) });
                return;
            }

            break;
        }
        default: {
            throw std::runtime_error("Unexpected wait result");
        }
        }
    }
}

lib::threads::return_type Directory_Listing_Request::thread_entry(lib::threads::argument_type argument) {
    Directory_Listing_Request *object = reinterpret_cast<Directory_Listing_Request *>(argument);
    object->loop();
    return {};
}