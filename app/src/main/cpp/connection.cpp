#include "connection.hpp"

#include "message_manager/message_manager.hpp"

#include <arpa/inet.h>
#include <unistd.h>
#include <sys/eventfd.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/timerfd.h>

#include "utility.hpp"

Connection::Connection(struct Message_Manager *message_manager) : message_manager(message_manager) {
    auto do_epoll_create1 = [](int &epoll_instance) {
        if ((epoll_instance = epoll_create1(0)) == -1) {
            throw_linux("epoll_create");
        }
    };

    auto epoll_ctl_add = [](int &epoll_instance, int &socket, epoll_event &event) {
        if (epoll_ctl(epoll_instance, EPOLL_CTL_ADD, socket, &event) == -1) {
            throw_linux("epoll_ctl");
        }
    };

    print_debug("Creating sockets");

    if ((broadcast_socket = socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        throw_linux("socket");
    }
    if ((handshake_socket = socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        throw_linux("socket");
    }
    if ((client_socket = socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        throw_linux("socket");
    }

    if ((broadcast_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }
    if ((request_missing_packets_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }

    itimerspec broadcast_timer_spec = {};
    broadcast_timer_spec.it_value.tv_sec = UINT32_MAX;
    broadcast_timer_spec.it_interval.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(BROADCAST_TIMER_PERIOD).count();
    if (timerfd_settime(broadcast_timer, 0, &broadcast_timer_spec, nullptr) == -1) {
        throw_linux("timerfd_settime");
    }
    itimerspec request_missing_packets_timer_spec = {};
    request_missing_packets_timer_spec.it_value.tv_sec = UINT32_MAX;
    request_missing_packets_timer_spec.it_interval.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(REQUEST_MISSING_PACKETS_PERIOD).count();
    if (timerfd_settime(request_missing_packets_timer, 0, &request_missing_packets_timer_spec, nullptr) == -1) {
        throw_linux("timerfd_settime");
    }

    initialise_broadcast_socket();

    print_debug("Creating synchronisation objects");

    if ((shutdown_eventfd = eventfd(0, 0)) == -1) {
        throw_linux("eventfd");
    }

    do_epoll_create1(recv_epoll);
    do_epoll_create1(client_send_epoll);
    do_epoll_create1(handshake_send_epoll);

    print_debug("Registering synchronisation objects");

    // Apply the shutdown event to all epoll instances.

    {
        epoll_event shutdown_event = { .data.u32 = EPOLL_EVENT_SHUTDOWN };
        epoll_ctl_add(recv_epoll, shutdown_eventfd, shutdown_event);
        epoll_ctl_add(client_send_epoll, shutdown_eventfd, shutdown_event);
        epoll_ctl_add(handshake_send_epoll, shutdown_eventfd, shutdown_event);
    }

    {
        epoll_event client_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_CLIENT_READABLE };
        epoll_event handshake_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_HANDSHAKE_READABLE };
        epoll_ctl_add(recv_epoll, client_socket, client_readable);
        epoll_ctl_add(recv_epoll, handshake_socket, handshake_readable);
    }
    {
        epoll_event client_writable = { .events = EPOLLOUT | EPOLLET, .data.u32 = EPOLL_EVENT_CLIENT_WRITABLE };
        epoll_ctl_add(client_send_epoll, client_socket, client_writable);
    }
    {
        epoll_event handshake_writable = { .events = EPOLLOUT | EPOLLET, .data.u32 = EPOLL_EVENT_HANDSHAKE_WRITABLE };
        epoll_ctl_add(handshake_send_epoll, handshake_socket, handshake_writable);
    }
}

Connection::~Connection() {
    cleanup();
}

void Connection::cleanup() noexcept {
    auto do_close = [](int &fd) {
        if (fd != -1) {
            close(fd);
            fd = -1;
        }
    };

    do_close(broadcast_timer);
    do_close(request_missing_packets_timer);
    do_close(shutdown_eventfd);
    do_close(recv_epoll);
    do_close(client_send_epoll);
    do_close(handshake_send_epoll);
    do_close(client_socket);
    do_close(handshake_socket);
    do_close(broadcast_socket);
}

void Connection::initialise_broadcast_socket() {
    uint16_t port_short = std::atoi(port.c_str());

    print_debug("Finding broadcast address");

    ifaddrs *interface = nullptr;
    if (getifaddrs(&interface) == -1) {
        throw_linux("getifaddrs");
    }

    int required_flags = IFF_UP | IFF_RUNNING | IFF_BROADCAST;
    int invalid_flags = IFF_LOOPBACK | IFF_NOARP;

    while (interface != nullptr) {
        bool is_ipv4 = interface->ifa_addr->sa_family == AF_INET;
        bool has_valid_flags = ((interface->ifa_flags & required_flags) == required_flags) && !(interface->ifa_flags & invalid_flags);

        if (!is_ipv4) {
            print_debug("Interface %s is not IPv4", interface->ifa_name);
            goto NEXT_INTERFACE;
        } else if (!has_valid_flags) {
            print_debug("Interface %s lacks required flags or has invalid falgs", interface->ifa_name);
            goto NEXT_INTERFACE;
        } else {
            print_debug("Interface: %s", interface->ifa_name);
        }

        {
            sockaddr_in address = {};
            std::memcpy(&address, interface->ifa_addr, sizeof(sockaddr_in));

            char *address_string = inet_ntoa(address.sin_addr);
            print_debug("\tAddress: %s", address_string);

            std::string interface_flags = stringify_siocgifflags(interface->ifa_flags);
            print_debug("\tFlags: %s", interface_flags.c_str());

            sockaddr_in mask_address = {};
            std::memcpy(&mask_address, interface->ifa_netmask, sizeof(sockaddr_in));
            sockaddr_in broadcast_address = address;
            broadcast_address.sin_port = htons(port_short);
            uint32_t mask = 0;
            std::memcpy(&mask, &mask_address.sin_addr, sizeof(mask));
            broadcast_address.sin_addr.s_addr |= ~mask;

            std::vector<char> sockname_string(INET_ADDRSTRLEN);
            if (inet_ntop(HINTS.ai_family, &broadcast_address.sin_addr, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
                throw_linux("inet_ntop");
            }

            print_debug("\tConnecting to %s", sockname_string.data());

            if (::connect(broadcast_socket, &client_address, sizeof(client_address)) == -1) {
                throw_linux("connect");
            }

            print_debug("\tConnected; getting MTU");

            ifreq broadcast_socket_info = {};
            std::memcpy(broadcast_socket_info.ifr_ifrn.ifrn_name, interface->ifa_name, strlen(interface->ifa_name));
            if (ioctl(broadcast_socket, SIOCGIFMTU, &broadcast_socket_info) == -1) {
                throw_linux("ioctl");
            }

            print_debug("\tMTU is %d", broadcast_socket_info.ifr_ifru.ifru_mtu);

            network_interface.address = address;
            network_interface.broadcast_address = broadcast_address;
            network_interface.mtu = broadcast_socket_info.ifr_ifru.ifru_mtu;

            break;
        }

    NEXT_INTERFACE:;
        interface = interface->ifa_next;
    }

    freeifaddrs(interface);
}

// TODO: Make these call into one function.

void Connection::send_handshake(std::span<const std::byte> packet_buffer) {
    if (handshake_socket == -1) {
        throw std::runtime_error("Connection::send_handshake: Socket not initialised");
    }

    while (true) {
        epoll_event event = {};
        if (epoll_wait(handshake_send_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            print_debug("Connection::send_handshake: Shutdown received");
            goto FINISHED;
        case EPOLL_EVENT_HANDSHAKE_WRITABLE: {
            size_t bytes_written = 0;
            if (connected) {
                bytes_written = sendto(handshake_socket, packet_buffer.data(), packet_buffer.size(), 0, &client_address, sizeof(client_address));
            } else {
                bytes_written = write(handshake_socket, packet_buffer.data(), packet_buffer.size());
            }
            if (bytes_written == -1) {
                if (connected) {
                    throw_linux("sendto");
                } else {
                    throw_linux("write");
                }
            } else if (bytes_written < packet_buffer.size()) {
                throw std::runtime_error(std::format("Connection::send_handshake: Expected to write {} bytes but wrote {} instead", packet_buffer.size(), bytes_written));
            } else if (bytes_written > packet_buffer.size()) {
                throw std::runtime_error(std::format("Connection::send_handshake: Unidentified return value from write: {}", bytes_written));
            }
            goto FINISHED;
        }
        default:
            throw std::runtime_error(std::format("Connection::send_handshake: Unexpected epoll event user data: {}", event.data.u32));
        }
    }
FINISHED:;
}

void Connection::send(std::span<const std::byte> packet_buffer) {
    if (client_socket == -1) {
        print_warn("Connection::send: Socket has not been initialised yet; dropping payload of %zu bytes", packet_buffer.size());
        return;
    }

    std::scoped_lock lock(send_mutex);
    while (true) {
        epoll_event event = {};
        if (epoll_wait(client_send_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            print_debug("Connection::send: Shutdown received");
            goto FINISHED;
        case EPOLL_EVENT_CLIENT_WRITABLE: {
            size_t bytes_written = write(client_socket, packet_buffer.data(), packet_buffer.size());
            if (bytes_written == -1) {
                throw_linux("write");
            } else if (bytes_written < packet_buffer.size()) {
                throw std::runtime_error(std::format("Connection::send: Expected to write {} bytes but wrote {} instead", packet_buffer.size(), bytes_written));
            } else if (bytes_written > packet_buffer.size()) {
                throw std::runtime_error(std::format("Connection::send: Unidentified return value from write: {}", bytes_written));
            }
            goto FINISHED;
        }
        default:
            throw std::runtime_error(std::format("Connection::send_handshake: Unexpected epoll event user data: {}", event.data.u32));
        }
    }
FINISHED:;
}

void Connection::start(Connection_Settings connection_settings) {
    if (started) {
        throw std::runtime_error("Connection is already started");
    } else {
        started = true;
    }
    port = connection_settings.port;
    is_server = connection_settings.server;
    assert(is_server);
    thread = std::thread(&Connection::thread_function, this);
}

[[nodiscard]] std::vector<std::byte> Connection::read_client_packet() {
    std::vector<std::byte> buffer(PACKET_SIZE);
    int bytes_read = recv(client_socket, buffer.data(), buffer.size(), 0);
    if (bytes_read >= 0) {
        buffer.resize(bytes_read);
    } else {
        throw_linux("recv"); // Do not expect this to fail because with EWOULDBLOCK because this function should only be called when a packet is ready.
    }

    print_verbose("Connection::read_client_packet: %zu bytes received", buffer.size());
    return buffer;
}

[[nodiscard]] std::vector<std::byte> Connection::read_handshake_packet() {
    socklen_t source_address_size = sizeof(client_address);
    std::vector<std::byte> buffer(PACKET_SIZE);
    int bytes_read = recvfrom(handshake_socket, buffer.data(), buffer.size(), 0, &client_address, &source_address_size);
    if (bytes_read >= 0) {
        buffer.resize(bytes_read);
    } else {
        throw_linux("recvfrom"); // Do not expect this to fail because with EWOULDBLOCK because this function should only be called when a packet is ready.
    }

    print_debug("Connection::read_handshake_packet: %zu bytes received", buffer.size());
    return buffer;
}

void Connection::thread_function() {
    print_debug("Getting address info");

    addrinfo *address_info = nullptr;
    if (getaddrinfo(nullptr, port.c_str(), &HINTS, &address_info) != 0) {
        throw_linux("getaddrinfo");
    }

    print_debug("Binding socket");

    sockaddr_in address = {};
    std::memcpy(&address, address_info->ai_addr, sizeof(sockaddr_in));
    if (bind(handshake_socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == -1) {
        throw_linux("bind");
    }

    print_info("Entering receive loop");

    while (true) {
        epoll_event event = {};

        print_verbose("Waiting for epoll event");
        if (epoll_wait(recv_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            print_debug("Shutdown event received");
            break;
        case EPOLL_EVENT_CLIENT_READABLE: {
            print_verbose("Received on client socket");
            std::vector<std::byte> packet = read_client_packet();
            message_manager->receive(packet);
            break;
        }
        case EPOLL_EVENT_HANDSHAKE_READABLE: {
            print_debug("Received on handshake socket");
            std::vector<std::byte> packet = read_handshake_packet();
            message_manager->receive_handshake(packet);
            break;
        }
        default:
            throw std::runtime_error(std::format("Unexpected epoll event user data: {}", event.data.u32));
        }
    }

    print_info("Receive loop finished");
}

void Connection::stop() {
    if (thread.joinable()) {
        thread.join();
    }
}

void Connection::connect_to_server(uint16_t server_port) {
    assert(is_server);
    throw std::runtime_error("Connection::connect_to_client: Invalid on server");
}

void Connection::connect_to_client() {
    assert(is_server);

    print_debug("Connecting client socket to client remote address");

    if (::connect(client_socket, &client_address, sizeof(client_address)) == -1) {
        throw_linux("connect");
    }

    connected = true;

    print_debug("Getting client socket local address");

    sockaddr_in sockname = {};
    socklen_t sockname_length = sizeof(sockname);
    if (getsockname(client_socket, reinterpret_cast<sockaddr *>(&sockname), &sockname_length) != 0) {
        throw_linux("getsockname");
    }

    if (sockname.sin_family != AF_INET) {
        throw std::runtime_error("Expected IPv4 address");
    }

    std::vector<char> sockname_string(INET_ADDRSTRLEN);
    if (inet_ntop(HINTS.ai_family, &sockname.sin_addr, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
        throw_linux("inet_ntop");
    }

    local_port = sockname.sin_port;
    print_debug("Client socket local address is %s:%hu", sockname_string.data(), local_port);
}

uint16_t Connection::get_port() {
    return local_port;
}