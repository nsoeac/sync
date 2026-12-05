#include "request.hpp"

Directory_Listing_Response::Directory_Listing_Response(lib::mm::Outbound_Handle &sink, Application_Events &events_out, Serialisable_Directory_Listing &&directory_listing) :
    sink{ sink },
    application_events{ events_out },
    directory_listing{ std::move(directory_listing) } {
    thread = { &Directory_Listing_Response::thread_entry, this, "Dir List Rsp" };
}

void Directory_Listing_Response::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, sink.message.write_event);

    Serialise_Result serialise_result;

    while (true) {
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
            buffer.resize(lib::mm::PAYLOAD_SIZE);
            serialise_result = serialise(directory_listing, buffer, std::move(serialise_result));

            if (serialise_result.complete()) {
                print_info("Finished serialising; adding final packet and posting stream completed message to application");

                sink.add_payload({ buffer.begin(), serialise_result.bytes_read() % buffer.capacity() }, true);

                print_info("Posting stream completed message to application");

                application_events.push(Stream::Completed{ sink.manager.id(), sink.message.index });
                print_info("Finished serialising; returning from thread");
                return;
            } else {
                sink.add_payload(buffer, false);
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

Directory_Listing_Request::Directory_Listing_Request(lib::mm::Inbound_Handle source, Application_Events &events_out) :
    source{ source },
    application_events{ events_out } {
    thread = lib::jthread{ &Directory_Listing_Request::thread_entry, this, "Dir List Req" };
}

void Directory_Listing_Request::loop() {
    wait_pool.add(0, thread);
    wait_pool.add(1, source.message.read_event);

    while (true) {
        uint32_t wait_result = wait_pool.wait();
        switch (wait_result) {
        case 0: {
            print_warn("Stop token triggered; pushing cancelled event to application and removing inbound handle");
            application_events.push(Stream::Cancelled{ source.manager.id(), source.message.index });
            // TODO: Make sure the message resources (not the handle) get cleaned up in Message_Manager.
            source.manager.events_in.push(Stream::Cancelled{ source.manager.id(), source.message.index });
            print_info("Handled stop token; returning from thread");
            return;
        }
        case 1: {
            print_warn("Read event is signaled; reading payload");

            lib::mm::Payload payload = source.take_payload();
            deserialise_result = deserialise<Serialisable_Directory_Listing>(std::span<const std::byte>{ payload.begin(), payload.size() }, std::move(deserialise_result));

            if (source.message.finished()) {
                print_info("Finished deserialising; posting stream completed message to application");

                application_events.push(Stream::Completed{ source.manager.id(), source.message.index });
                source.manager.events_in.push(Stream::Completed{ source.manager.id(), source.message.index });
                print_info("Finished deserialising; returning from thread");
                return;
            } else {
                print_info("Deserialised some data but there is more to go");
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