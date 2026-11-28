#include "request.hpp"

Directory_Listing_Response::Directory_Listing_Response(lib::mm::Response_Handle &sink, Application_Events &events_out, std::string_view path) :
    sink{ sink },
    application_events{ events_out },
    serialiser{ path } {
    thread = { &Directory_Listing_Response::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Response::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, sink.write_event().base());

    while (!serialiser.complete()) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            application_events.push(Stream::Cancelled{ sink.manager.id(), sink.message.index });
            return;
        }
        case 1: {
            lib::mm::Outbound::Stream::payload_type buffer; // TODO: Type.
            Serialisation_State state{ buffer };
            serialiser.write(state);

            bool finished = serialiser.complete();
            sink.add_payload({ buffer.begin(), state.bytes_written }, finished);

            if (finished) {
                application_events.push(Stream::Completed{ sink.manager.id(), sink.message.index });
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

// Directory_Listing_Request::Directory_Listing_Request(lib::mm::Request_Handle &source, Application_Events &events_out) :
//     source{ source },
//     events_out{ events_out } {
//     thread = lib::jthread{ &Directory_Listing_Request::thread_entry, this };
// }

// void Directory_Listing_Request::loop() {
//     wait_pool.add(0, thread);
//     wait_pool.add(1, source.storage.consumer_synchronisation_handle());

//     while (true) {
//         uint32_t wait_result = wait_pool.wait();
//         switch (wait_result) {
//         case 0: {
//             events_out.push(Stream::Cancelled{ source.message_manager->id(), source.message_index });
//             return;
//         }
//         case 1: {
//             std::span<const std::byte> payload = source.storage.next_read_span();
//             Deserialisation_State state{ payload };
//             deserialiser.read(state);
//             break;
//         }
//         default: {
//             throw std::runtime_error("Unexpected wait result");
//         }
//         }
//     }
// }

// lib::threads::return_type Directory_Listing_Request::thread_entry(lib::threads::argument_type argument) {
//     Directory_Listing_Request &object = *reinterpret_cast<Directory_Listing_Request *>(argument);
//     object.loop();
//     return {};
// }