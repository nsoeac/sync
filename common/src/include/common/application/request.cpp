#include "request.hpp"

Stream_Base::Stream_Base(size_t id) : id{ id } {}

Directory_Listing_Response::Directory_Listing_Response(size_t id, std::string_view path, Stream_Event_Queue *events_out, lib::mm::Response_Handle *sink) : Stream_Base{ id }, serialiser{ path }, sink{ sink }, events_out{ events_out } {
    thread = { &Directory_Listing_Response::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Response::loop() {
    wait_objects[0] = thread.stop_token();
    wait_objects[1] = sink->storage.producer_synchronisation_handle();

    while (!serialiser.complete) {
        DWORD wait_result = w32::wait_for_multiple_objects(wait_objects);
        switch (wait_result) {
        case 0: {
            events_out->push(Stopped{ static_cast<Stream_Base &>(*this) });
            return;
        }
        case 1: {
            lib::inplace_vector<std::byte, lib::mm::PAYLOAD_SIZE> payload;
            Serialisation_State state{ payload };
            serialiser.write(state);

            if (serialiser.complete) {
                events_out->push(Complete{ static_cast<Stream_Base &>(*this) });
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

lib::threads::return_type Directory_Listing_Response::thread_entry(lib::threads::argument_type argument) {
    Directory_Listing_Response *object = reinterpret_cast<Directory_Listing_Response *>(argument);
    object->loop();
    return {};
}

Directory_Listing_Request::Directory_Listing_Request(size_t id, Stream_Event_Queue *events_out, lib::mm::Request_Handle *source) : Stream_Base{ id }, source{ source }, events_out{ events_out } {
    thread = lib::jthread{ &Directory_Listing_Request::thread_entry, this };
}

void Directory_Listing_Request::loop() {
    std::array<HANDLE, 2> wait_objects;
    wait_objects[0] = thread.stop_token();
    wait_objects[1] = source->storage.consumer_synchronisation_handle();

    while (true) {
        DWORD wait_result = w32::wait_for_multiple_objects(wait_objects);
        switch (wait_result) {
        case 0: {
            events_out->push(Stopped{ static_cast<Stream_Base &>(*this) });
            return;
        }
        case 1: {
            std::span<const std::byte> payload = source->storage.next_read_span();
            Deserialisation_State state{ payload };
            deserialiser.read(state);
            break;
        }
        default: {
            throw std::runtime_error("Unexpected wait result");
        }
        }
    }
}

lib::threads::return_type Directory_Listing_Request::thread_entry(lib::threads::argument_type argument) {
    Directory_Listing_Request &object = *reinterpret_cast<Directory_Listing_Request *>(argument);
    object.loop();
    return {};
}