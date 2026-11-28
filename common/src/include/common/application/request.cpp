#include "request.hpp"

Stream_Base::Stream_Base(size_t connection_identifier, lib::mm::Message_Index message_index) :
    connection_identifier{ connection_identifier },
    message_index{ message_index } {}

Directory_Listing_Response::Directory_Listing_Response(lib::mm::Response_Handle &sink, std::string_view path, Stream_Event_Queue *events_out) : sink{ sink }, serialiser{ path }, events_out{ events_out } {
    thread = { &Directory_Listing_Response::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Response::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, sink.storage.producer_synchronisation_handle());

    while (!serialiser.complete) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            events_out->push(Stopped{ { sink.message_manager->connection_identifier(), sink.message_index } });
            return;
        }
        case 1: {
            lib::inplace_vector<std::byte, lib::mm::PAYLOAD_SIZE> payload;
            Serialisation_State state{ payload };
            serialiser.write(state);

            if (serialiser.complete) {
                events_out->push(Complete{ { sink.message_manager->connection_identifier(), sink.message_index } });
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

Directory_Listing_Request::Directory_Listing_Request(lib::mm::Request_Handle &source, Stream_Event_Queue *events_out) :
    Stream_Base{ source.message_manager->connection_identifier(), source.message_index },
    source{ source },
    events_out{ events_out } {
    thread = lib::jthread{ &Directory_Listing_Request::thread_entry, this };
}

void Directory_Listing_Request::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, source.storage.consumer_synchronisation_handle());

    while (true) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            events_out->push(Stopped{ static_cast<Stream_Base &>(*this) });
            return;
        }
        case 1: {
            std::span<const std::byte> payload = source.storage.next_read_span();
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