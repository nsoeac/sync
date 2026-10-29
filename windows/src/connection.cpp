#include "connection.hpp"

#include "lib/win32.hpp"

#include "application/application.hpp"

static uint16_t read_port(std::string_view string) {
    char *string_end = nullptr;
    long port = std::strtol(string.data(), &string_end, 10);
    ptrdiff_t characters_read = string_end - string.data();

    if (characters_read != static_cast<ptrdiff_t>(string.size())) {
        throw std::runtime_error(std::format("strtol read a different number of characters for the port than expected (expected {} and got {})", string.size(), characters_read));
    }

    if ((port <= 0) || (port > std::numeric_limits<uint16_t>::max())) {
        throw std::runtime_error(std::format("Invalid port: {}", port));
    }

    return static_cast<uint16_t>(port);
}

std::strong_ordering operator<=>(const SOCKADDR_IN &left, const SOCKADDR_IN &right) {
    uint32_t left_value = std::byteswap(left.sin_addr.S_un.S_addr);
    uint32_t right_value = std::byteswap(right.sin_addr.S_un.S_addr);
    return left_value <=> right_value;
}

bool operator==(const SOCKADDR_IN &left, const SOCKADDR_IN &right) {
    return (left.sin_addr.S_un.S_addr == right.sin_addr.S_un.S_addr) && (left.sin_port == right.sin_port);
}

#pragma region Connection
Connection::Connection(Wrapper *wrapper) :
    wrapper(wrapper) {
    wait_objects[Stop_Event] = wrapper->stop_event.base();
}

void Connection::on_connected() {
    status_ = Status::Connected;

    std::println("Connected to {}", remote_address);
    w32::set_timer_periodic(heartbeat_timer, HEARTBEAT_PERIOD);
    w32::set_timer_periodic(request_missing_packets_timer, HEARTBEAT_PERIOD);
    w32::set_event(interrupt_socket_event);

    wrapper->message_manager.on_connected(lib::PACKET_SIZE);
}

void Connection::connect(sockaddr_in remote_address) {
    if (!wrapper->connection_manager.reset_connection_cooldown()) {
        std::println("Not connecting to {} because of connection cooldown", remote_address);
        return;
    }

    socket.connect(remote_address);
    std::println("Connected to {} (as the lower address)", socket.remote_address());
}

void Connection::disconnect() {
    if (status_ == Status::Unbound) {
        throw std::runtime_error("Shouldn't disconnect when not bound");
    } else if (status_ != Status::Connected) {
        std::println("Not disconnecting; not connected");
        return;
    }

    static constexpr SOCKADDR_IN UNSPECIFIED_ADDRESS = {};
    socket.connect(UNSPECIFIED_ADDRESS);

    status_ = Status::Listening;

    w32::cancel_timer(heartbeat_timer);
    w32::cancel_timer(request_missing_packets_timer);
}

void Connection::bind() {
    local_address = {};
    local_address.sin_family = AF_INET;
    local_address.sin_addr.S_un.S_addr = INADDR_ANY;

    socket.bind(local_address);
    std::println("Bound connection socket to {}", socket.local_address());

    status_ = Status::Listening;
}

DWORD Connection::thread_entry(LPVOID thread_parameter) {
    Thread_Initialisation_Lock<Connection> &thread_initialisation_lock = *reinterpret_cast<Thread_Initialisation_Lock<Connection> *>(thread_parameter);
    thread_initialisation_lock.object->bind();
    thread_initialisation_lock.signal();
    thread_initialisation_lock.object->loop();
    return 0;
}

Connection::Status Connection::status() {
    return status_;
}

uint16_t Connection::local_port() {
    return local_address.sin_port;
}

void Connection::send_heartbeat() {
    std::vector<std::byte> packet(sizeof(uint64_t)); // TODO: Don't allocate every time.
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
}

void Connection::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock{ send_mutex };
    if (status_ == Status::Connected) {
        socket.send(buffer);
    } else {
        socket.send_to(buffer, remote_address);
    }
}

void Connection::handle(std::span<std::byte> buffer) {
    using enum Status;
    switch (status_) {
    case Connected: {
        if (is_acknowledgement_packet(buffer)) {
            print_debug("Acknowledgement packet received");
            wrapper->application.on_connected();
        } else {
            w32::set_timer(peer_heartbeat_timer, TIMEOUT_DURATION);
            if (!is_heartbeat(buffer)) {
                wrapper->message_manager.receive(buffer);
            }
        }
        break;
    }
    case Listening: {
        if (is_broadcast(buffer)) {
            Broadcast broadcast{ buffer };
            if (wrapper->connection_manager.adapter_info.unicast_address > resource.address) {
                sockaddr_in peer_address = resource.address;
                peer_address.sin_port = htons(broadcast.port);

                // Connect.

                connect(peer_address);

                // Send handshake broadcast.

                Handshake_Broadcast handshake{ local_port(), lib::PACKET_SIZE, peer_address.sin_addr.S_un.S_addr };
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&handshake), sizeof(handshake) };
                wrapper->connection_manager.socket.send(send_buffer);

                print_debug(std::format("Handshake broadcast sent advertising port {} MTU {} for peer address {}.{}.{}.{}", handshake.port, handshake.mtu, handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3]));
            } else {
                print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", resource.address, broadcast.port));
            }
        } else if (is_handshake_broadcast(buffer)) {
            Handshake_Broadcast handshake{ buffer };

            uint32_t handshake_address;
            static_assert(sizeof(handshake_address) == sizeof(handshake.address));
            std::memcpy(&handshake_address, handshake.address, sizeof(handshake_address));

            if (handshake_address == wrapper->connection_manager.adapter_info.unicast_address.sin_addr.S_un.S_addr) {
                if (resource.address < wrapper->connection_manager.adapter_info.unicast_address) {
                    throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", resource.address, wrapper->connection_manager.adapter_info.unicast_address));
                }

                sockaddr_in peer_address = resource.address;
                peer_address.sin_port = htons(handshake.port);

                print_debug(std::format("Connecting to {} as whose address is higher", peer_address));
                connect(peer_address);
                wrapper->application.on_connected();

                print_debug(std::format("Sending acknowledgement to {}", resource.address));
                Acknowledgement_Packet ack;
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&ack), sizeof(ack) };
                send(send_buffer);
            } else {
                throw std::runtime_error(std::format("Unhandled peer address other than the one for this device: {}.{}.{}.{} (this is {})", handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3], wrapper->connection_manager.adapter_info.unicast_address));
            }
        } else {

            if (!wrapper->connection_manager.reset_connection_cooldown()) {
                std::println("Not connecting to {} because of connection cooldown", resource.address);
                return;
            }

            if (buffer.size() != sizeof(Broadcast)) {
                throw std::runtime_error(std::format("Expected {} bytes while unconnected but got {}", sizeof(Broadcast), buffer.size()));
            }

            Broadcast broadcast{ buffer };
            remote_address = resource.address; // The packet will be from 'socket 2' so it will already have the port.

            socket.connect(remote_address);

            on_connected();
        }
        break;
    }
    default:
        throw std::runtime_error("Invalid status for handling");
    }
}

void Connection::prime() {
    using enum Status;
    while (true) {
        switch (status_) {
        case Connected:
            if (auto opt = socket.receive(resource)) {
                handle(*opt);
            } else {
                goto FINISHED;
            }
            break;
        case Listening:
            if (auto opt = socket.receive_from(resource)) {
                handle(*opt);
            } else {
                goto FINISHED;
            }
            break;
        default:
            throw std::runtime_error("Invalid status for receiving");
        }
    }
FINISHED:;
}

void Connection::loop() {
    assert(status_ == Status::Listening);
    prime();
    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), reinterpret_cast<HANDLE *>(wait_objects.data()), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            w32::error("WaitForMultipleObjects");
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        switch (wait_index) {
        case Receive_Event: {
            std::span<std::byte> buffer = socket.get_overlapped_result(resource);
            handle(buffer);
            prime();
            break;
        }
        case Stop_Event:
            std::println("Stop received for Connection");
            goto STOP_RECEIVED;
        case Interrupt_Socket_Event: {
            std::println("Listening interrupted; assuming now connected and switching to waiting for a connect result");
            socket.cancel();
            prime();
            break;
        }
        case Heartbeat_Timer: {
            assert(status_ == Status::Connected);
            send_heartbeat();
            break;
        }
        case Peer_Heartbeat_Timer:
            std::println("Peer timed out");
            socket.cancel();
            disconnect();
            prime();
            break;
        case Request_Missing_Packets_Timer:
            wrapper->message_manager.request_missing_packets();
            w32::set_timer(request_missing_packets_timer, HEARTBEAT_PERIOD);
            break;
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", wait_index));
        }
    }
STOP_RECEIVED:;
    status_ = Status::Unbound;
}
#pragma endregion

#pragma region Connection_Manager
void Connection_Manager::handle(const sockaddr_in &address, std::span<const std::byte> buffer) {
    if (is_broadcast(buffer)) {
        if (socket.local_address() > address) {
            Broadcast broadcast{ buffer };
            sockaddr_in peer_address = address;
            peer_address.sin_port = htons(broadcast.port);
            connection.connect(peer_address);

            Handshake_Broadcast handshake{ connection.socket.local_address(), lib::PACKET_SIZE };
            send(lib::wrap(handshake));
        } else {
            print_debug(std::format("Received broadcast from {}, but socket address {} is lower so not doing anything", address, socket.local_address()));
        }
    }

    if (is_broadcast(buffer) || is_handshake_broadcast(buffer)) {
        print_debug("Ignoring broadcast/handshake broadcast on connection manager object (already connected)");
        return;
    }

    throw std::runtime_error("This is being deprecated"); // TODO
}

void Connection_Manager::loop() {
    auto prime = [this]() {
        while (true) {
            if (auto opt = socket.receive_from()) {
                auto &[address, buffer] = *opt;
                handle(address, buffer);
            } else {
                break;
            }
        }
    };

    prime();
    std::println("Receiving on {}", socket.local_address());
    while (true) {
        DWORD wait_index = w32::wait_for_multiple_objects(wait_objects);
        switch (wait_index) {
        case Receive_Event:
            prime();
            break;
        case Stop_Event:
            goto STOP;
        case Broadcast_Timer: {
            if (connection.status() == Connection::Status::Connected) {
                continue;
            }

            if (connection.status() == Connection::Status::Unbound) {
                std::println("Assuming stop event has been set and exiting");
                return;
            }
            uint16_t broadcast_port = ntohs(connection.local_port());

            Broadcast broadcast{ broadcast_port, static_cast<uint16_t>(lib::PACKET_SIZE) };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&broadcast), sizeof(broadcast) };
            send(send_buffer);
            break;
        }
        case Event: {
            std::println("Connection event received");
            while (true) {
                auto batch = events.pull();

                if (batch.empty()) {
                    break;
                }

                auto event_handlers = Overloads{
                    [this](Connection_Settings_Changed &connection_settings_changed) {
                        can_connect_automatically = connection_settings_changed.can_connect_automatically;
                        if (can_connect_automatically) {
                            std::println("Can connect automatically");
                        } else {
                            std::println("Can't connect automatically");
                        }
                    },
                    [](auto &) {
                        throw std::runtime_error("Unhandled event");
                    }
                };

                std::ranges::for_each(batch, [&event_handlers](auto &event) { std::visit(event_handlers, event); });
            }
            break;
        }
        default:
            throw std::runtime_error("Unexpected wait result");
        }
    }
STOP:;
    std::println("Connection manager finished");
}

bool Connection_Manager::reset_connection_cooldown() {
    DWORD wait_result = WaitForSingleObject(connection_cooldown_timer.base(), 0);
    if (wait_result != WAIT_OBJECT_0) {
        if (wait_result == WAIT_TIMEOUT) {
            return false;
        } else {
            w32::error("WaitForSingleObject");
        }
    }

    w32::set_timer_periodic(connection_cooldown_timer, TIMEOUT_DURATION);
    return true;
}

Connection_Manager::Connection_Manager(Wrapper *wrapper) :
    wrapper(wrapper),
    connection(wrapper) {
    wait_objects[Stop_Event] = wrapper->stop_event.base();
    socket.set_broadcast();

    w32::set_timer(connection_cooldown_timer); // Set the cooldown timer immediately so that we can accept connections.
    w32::set_timer_periodic(broadcast_timer, HEARTBEAT_PERIOD);
}

void Connection_Manager::connect() {
    Adapter_Info adapter_info = get_adapter_info();
    broadcast_address = adapter_info.broadcast;
    broadcast_address.sin_port = htons(port);

    sockaddr_in listen_address{};
    listen_address.sin_family = AF_INET;
    listen_address.sin_port = port;
    std::println("Binding connection manager to {}", listen_address);
    socket.bind(listen_address);

    {
        Thread_Initialisation_Lock thread_initialisation_lock{ &connection };
        connection_thread = lib::thread{ Connection::thread_entry, &thread_initialisation_lock, "Sync Conn" };
        thread_initialisation_lock.wait();
    }

    loop();
}

DWORD Connection_Manager::thread_entry(LPVOID thread_parameter) {
    Connection_Manager *connection_manager = reinterpret_cast<Connection_Manager *>(thread_parameter);
    connection_manager->connect();
    return 0;
}

void Connection_Manager::start(std::string_view port_string_view) {
    port = read_port(port_string_view);
    thread = lib::thread{ Connection_Manager::thread_entry, this, "Sync Conn Mgr" };
}

void Connection_Manager::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock{ send_mutex };
    socket.send_to(buffer, broadcast_address);
}
#pragma endregion