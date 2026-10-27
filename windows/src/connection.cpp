#include "connection.hpp"

#include "application/application.hpp"

std::strong_ordering operator<=>(const SOCKADDR_IN &left, const SOCKADDR_IN &right) {
    uint32_t left_value = std::byteswap(left.sin_addr.S_un.S_addr);
    uint32_t right_value = std::byteswap(right.sin_addr.S_un.S_addr);
    return left_value <=> right_value;
}

bool operator==(const SOCKADDR_IN &left, const SOCKADDR_IN &right) {
    return (left.sin_addr.S_un.S_addr == right.sin_addr.S_un.S_addr) && (left.sin_port == right.sin_port);
}

[[nodiscard]] std::vector<Adapter_Info> get_adapter_infos() {
    ULONG buffer_size = 15'000;
    std::vector<std::byte> buffer(buffer_size);
    while (true) {
        ULONG result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_DNS_SERVER, NULL, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &buffer_size);
        switch (result) {
        case ERROR_SUCCESS:
            std::println("Got adapter addresses");
            goto GOT_ADAPTER_ADDRESSES;
        case ERROR_NOT_ENOUGH_MEMORY:
            std::println("Failed to get adapter addresses due to not enough memory; buffer can hold {} bytes but {} is needed", buffer.size(), buffer_size);
            buffer.resize(buffer_size);
            break;
        default:
            w32::error("GetAdaptersAddresses");
        }
    }
GOT_ADAPTER_ADDRESSES:;

    std::vector<Adapter_Info> result;

    size_t adapter_count = 0;
    PIP_ADAPTER_ADDRESSES adapter = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
    while (adapter != nullptr) {
        if (adapter->FriendlyName == nullptr) {
            throw std::runtime_error("Missing adapter friendly name");
        }

        if (adapter->Description == nullptr) {
            throw std::runtime_error("Missing adapter description");
        }

        std::string friendly_name = utf::convert(adapter->FriendlyName);
        std::string description = utf::convert(adapter->Description);

        bool has_valid_flags = !(adapter->ReceiveOnly | adapter->NoMulticast);
        bool has_valid_interface = (adapter->IfType == IF_TYPE_ETHERNET_CSMACD) || (adapter->IfType == IF_TYPE_IEEE80211);
        bool has_valid_status = adapter->OperStatus == IfOperStatusUp;

        std::println("Adapter {}: {} ({})", adapter_count, friendly_name, description);

        if (!has_valid_flags) {
            std::println("\tHas invalid flags");
        } else if (!has_valid_interface) {
            std::println("\tHas invalid interface");
        } else if (!has_valid_status) {
            std::println("\tHas invalid status");
        } else {
            std::println("\tIs valid with a {}-byte MTU", adapter->Mtu);

            PIP_ADAPTER_UNICAST_ADDRESS_LH socket_address = adapter->FirstUnicastAddress;
            while (socket_address != nullptr) {
                if (socket_address->Address.iSockaddrLength != sizeof(SOCKADDR_IN)) {
                    throw std::runtime_error("Expected IPv4 address");
                }

                SOCKADDR_IN unicast_address;
                std::memcpy(&unicast_address, socket_address->Address.lpSockaddr, sizeof(unicast_address));

                uint32_t mask = std::byteswap(0xFF'FF'FF'FF >> socket_address->OnLinkPrefixLength);
                SOCKADDR_IN broadcast_address = unicast_address;
                broadcast_address.sin_addr.S_un.S_addr |= mask;

                std::println("\tUnicast {}", unicast_address);
                std::println("\tBroadcast {}", broadcast_address);

                Adapter_Info adapter_info = {};
                adapter_info.broadcast_address = broadcast_address;
                adapter_info.unicast_address = unicast_address;
                result.push_back(adapter_info);

                socket_address = socket_address->Next;
            }
        }

        adapter_count++;
        adapter = adapter->Next;
    }

    return result;
}

bool is_set(HANDLE &event) {
    if (DWORD result = WaitForSingleObject(event, 0); result == WAIT_OBJECT_0) {
        return true;
    } else if (result == WAIT_TIMEOUT) {
        return false;
    } else {
        w32::error("WaitForSingleObject");
    }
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

    wrapper->message_manager.on_connected(w32::Receive_Resource::PACKET_SIZE);
}

void Connection::connect(sockaddr_in peer_address_) {
    if (!wrapper->connection_manager.reset_connection_cooldown()) {
        std::println("Not connecting to {} because of connection cooldown", peer_address_);
        return;
    }

    remote_address = peer_address_;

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

                Handshake_Broadcast handshake{ local_port(), w32::Receive_Resource::PACKET_SIZE, peer_address.sin_addr.S_un.S_addr };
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
void Connection_Manager::handle(std::span<const std::byte> buffer) {
    if (is_broadcast(buffer) || is_handshake_broadcast(buffer)) {
        print_debug("Ignoring broadcast/handshake broadcast on connection manager object (already connected)");
        return;
    }

    throw std::runtime_error("This is being deprecated"); // TODO
}

void Connection_Manager::loop() {
    auto prime_receive = [this](w32::Receive_Resource &resource) {
        while (true) {
            if (auto opt = socket.receive_from(resource)) {
                handle(*opt);
            } else {
                break;
            }
        }
    };

    prime_receive(resource);
    std::println("Receiving on {}", socket.local_address());
    while (true) {
        DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(wait_objects.size()), reinterpret_cast<HANDLE *>(wait_objects.data()), FALSE, INFINITE);
        bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(wait_objects.size())));
        if (!wait_succeeded) {
            w32::error("WaitForMultipleObjects");
        }

        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        switch (wait_index) {
        case Receive_Event: {
            std::println("Received on broadcast socket");
            std::span<const std::byte> buffer = socket.get_overlapped_result(resource);
            if (reset_connection_cooldown()) {
                // The cooldown timer is set so we can connect.
                handle(buffer);
                prime_receive(resource);
            } else {
                std::println("Can't connect as connection cooldown timer is active");
            }
            break;
        }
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

            Broadcast broadcast{ broadcast_port, static_cast<uint16_t>(w32::Receive_Resource::PACKET_SIZE) };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&broadcast), sizeof(broadcast) };
            socket.send_to(send_buffer, adapter_info.broadcast_address);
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
    std::vector<Adapter_Info> adapter_infos = get_adapter_infos();
    adapter_info = adapter_infos.front();
    adapter_info.broadcast_address.sin_port = htons(port);

    sockaddr_in listen_address = {};
    listen_address.sin_family = AF_INET;
    listen_address.sin_addr.S_un.S_addr = INADDR_ANY;
    listen_address.sin_port = port;

    std::println("Binding connection manager to {}", listen_address);
    socket.bind(listen_address);

    {
        Thread_Initialisation_Lock thread_initialisation_lock{ &connection };
        HANDLE thread_handle = CreateThread(NULL, 0, &Connection::thread_entry, &thread_initialisation_lock, 0, NULL);
        if (thread_handle == NULL) {
            w32::error("CreateThread");
        }
        connection_thread = w32::thread{ thread_handle, "Sync Connection Thread" };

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
    char *port_string_view_end = nullptr;
    long raw_port = std::strtol(port_string_view.data(), &port_string_view_end, 10);
    ptrdiff_t characters_read = port_string_view_end - port_string_view.data();
    if (characters_read != static_cast<ptrdiff_t>(port_string_view.size())) {
        throw std::runtime_error(std::format("strtol read a different number of characters for the port than expected (expected {} and got {})", port_string_view.size(), characters_read));
    }
    if ((raw_port <= 0) || (raw_port > std::numeric_limits<uint16_t>::max())) {
        throw std::runtime_error(std::format("Invalid port: {}", raw_port));
    }
    port = static_cast<uint16_t>(raw_port);

    HANDLE thread_handle = CreateThread(NULL, 0, &Connection_Manager::thread_entry, this, 0, NULL);
    if (thread_handle == NULL) {
        w32::error("CreateThread");
    }
    thread = w32::thread{ thread_handle, "Sync Connection Manager Thread" };
}

void Connection_Manager::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock{ send_mutex };
    socket.send_to(buffer, adapter_info.broadcast_address);
}
#pragma endregion