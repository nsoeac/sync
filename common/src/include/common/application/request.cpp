#include "request.hpp"

Directory_Listing_Response::Directory_Listing_Response(lib::mm::Outbound_Handle &sink, Application_Events &events_out, std::string_view path) :
    sink{ sink },
    application_events{ events_out },
    serialiser{ get_directory_listing(std::string{ path }) } {
    thread = { &Directory_Listing_Response::thread_entry, this, "Dir List Rsp" };
}

void Directory_Listing_Response::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, sink.write_event().base());

    while (!serialiser.complete()) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            print_warn("Stop token triggered; pushing cancelled event to application");
            application_events.push(Stream::Cancelled{ sink.manager.id(), sink.message.index });
            print_info("Handled stop token; returning from thread");
            return;
        }
        case 1: {
            print_warn("Write event is signaled; writing payload");
            lib::mm::Payload buffer; // TODO: Type.
            Serialisation_State state{ buffer };
            serialiser.write(state);

            bool finished = serialiser.complete();
            sink.add_payload({ buffer.begin(), state.bytes_written }, finished);

            if (finished) {
                print_info("Finished serialising; posting stream completed message to application");
                application_events.push(Stream::Completed{ sink.manager.id(), sink.message.index });
                print_info("Finished serialising; returning from thread");
                return;
            } else {
                print_info("Serialised a payload but there is more to go");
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

Directory_Listing_Request::Directory_Listing_Request(Stream::Inbound &source, Application_Events &events_out) :
    manager{ source.manager },
    message{ source.message },
    application_events{ events_out } {
    thread = lib::jthread{ &Directory_Listing_Request::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Request::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, message.read_event);

    Directory_Deserialiser deserialiser;

    while (true) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            print_warn("Stop token triggered; pushing cancelled event to application and removing inbound handle");
            application_events.push(Stream::Cancelled{ manager.id(), message.index });
            // TODO: Make sure the message resources (not the handle) get cleaned up in Message_Manager.
            manager.events_in.push(Stream::Cancelled{ manager.id(), message.index });
            print_info("Handled stop token; returning from thread");
            return;
        }
        case 1: {
            print_warn("Read event is signaled; reading payload");

            lib::mm::Payload payload = message.get_payload();
            Deserialisation_State state{ payload };
            deserialiser.read(state);

            if (message.finished()) {
                print_info("Finished deserialising; posting stream completed message to application");

                directory_listing = get_deserialised_directory(std::move(deserialiser));

                application_events.push(Stream::Completed{ manager.id(), message.index });
                manager.events_in.push(Stream::Completed{ manager.id(), message.index });
                print_info("Finished deserialising; returning from thread");
                return;
            } else {
                print_info("Deserialised {} bytes of data but there is more to go", state.bytes_read);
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
    Directory_Listing_Request &object = *reinterpret_cast<Directory_Listing_Request *>(argument);
    object.loop();
    return {};
}