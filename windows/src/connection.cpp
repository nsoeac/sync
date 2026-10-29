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
    std::println("Connected to {}", socket.remote_address());
    heartbeat_timer.arm(HEARTBEAT_PERIOD);
    request_missing_packets_timer.arm(HEARTBEAT_PERIOD);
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
    // TODO: Tear down whole connection.
}

DWORD Connection::thread_entry(LPVOID thread_parameter) {
    Connection &connection = *reinterpret_cast<Connection *>(thread_parameter);
    connection.loop();
    return 0;
}

void Connection::send_heartbeat() {
    std::vector<std::byte> packet(sizeof(uint64_t)); // TODO: Don't allocate every time.
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
}

void Connection::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock{ send_mutex };
    socket.send(buffer);
}

void Connection::handle(std::span<std::byte> buffer) {
    if (is_acknowledgement_packet(buffer)) {
        print_debug("Acknowledgement packet received");
        wrapper->application.on_connected();
    } else {
        peer_heartbeat_timer.arm(TIMEOUT_DURATION);
        if (!is_heartbeat(buffer)) {
            wrapper->message_manager.receive(buffer);
        }
    }
}

void Connection::prime() {
    while (true) {
        if (auto opt = socket.receive()) {
            handle(*opt);
        } else {
            break;
        }
    }
}

void Connection::loop() {
    prime();
    while (true) {
        DWORD wait_index = w32::wait_for_multiple_objects(wait_objects);
        switch (wait_index) {
        case Receive_Event: {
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
            request_missing_packets_timer.arm(HEARTBEAT_PERIOD);
            break;
        default:
            throw std::runtime_error(std::format("Unhandled wait result {}", wait_index));
        }
    }
STOP_RECEIVED:;
}
#pragma endregion

#pragma region Connection_Manager
void Connection_Manager::handle(const sockaddr_in &address, std::span<const std::byte> buffer) {
    if (is_broadcast(buffer)) {
        Broadcast broadcast{ buffer };
        if (socket.local_address() > address) {
            sockaddr_in peer_address = address;
            peer_address.sin_port = htons(broadcast.port);

            // Connect.

            connection.connect(peer_address);

            // Send handshake broadcast.

            Handshake_Broadcast handshake{ socket.local_address(), lib::PACKET_SIZE };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&handshake), sizeof(handshake) };
            wrapper->connection_manager.socket.send(send_buffer);

            print_debug(std::format("Handshake broadcast sent advertising port {} MTU {} for peer address {}.{}.{}.{}", handshake.port, handshake.mtu, handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3]));
        } else {
            print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", address, broadcast.port));
        }
    } else if (is_handshake_broadcast(buffer)) {
        Handshake_Broadcast handshake{ buffer };

        uint32_t handshake_address;
        static_assert(sizeof(handshake_address) == sizeof(handshake.address));
        std::memcpy(&handshake_address, handshake.address, sizeof(handshake_address));

        sockaddr_in local_address = socket.local_address();
        if (std::memcmp(&handshake_address, &local_address.sin_addr, sizeof(handshake_address)) == 0) {
            if (address < socket.local_address()) {
                throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", address, socket.local_address()));
            }

            sockaddr_in peer_address = address;
            peer_address.sin_port = htons(handshake.port);

            print_debug(std::format("Connecting to {} as whose address is higher", peer_address));
            connection.connect(peer_address);
            wrapper->application.on_connected();

            print_debug(std::format("Sending acknowledgement to {}", address));
            Acknowledgement_Packet ack;
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&ack), sizeof(ack) };
            send(send_buffer);
        } else {
            throw std::runtime_error(std::format("Unhandled peer address other than the one for this device: {}.{}.{}.{} (this is {})", handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3], socket.local_address()));
        }
    } else {

        if (!wrapper->connection_manager.reset_connection_cooldown()) {
            std::println("Not connecting to {} because of connection cooldown", address);
            return;
        }

        if (buffer.size() != sizeof(Broadcast)) {
            throw std::runtime_error(std::format("Expected {} bytes while unconnected but got {}", sizeof(Broadcast), buffer.size()));
        }

        Broadcast broadcast{ buffer };
    }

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
            // TODO: Check connection status.
            uint16_t broadcast_port = ntohs(connection.socket.local_address().sin_port);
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

    connection_cooldown_timer.arm(TIMEOUT_DURATION);
    return true;
}

Connection_Manager::Connection_Manager(Wrapper *wrapper) :
    wrapper(wrapper),
    connection(wrapper) {
    wait_objects[Stop_Event] = wrapper->stop_event.base();
    socket.set_broadcast();

    connection_cooldown_timer.signal();
    broadcast_repeater.arm(HEARTBEAT_PERIOD);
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
    // TODO: Start the connection thread when there's something to connect to.
    // connection_thread = lib::thread{ Connection::thread_entry, &connection, "Sync Conn" };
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