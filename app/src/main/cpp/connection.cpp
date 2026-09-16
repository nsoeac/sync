#include "connection.hpp"

#include "message_manager/message_manager.hpp"

#include <arpa/inet.h>
#include <unistd.h>
#include <sys/eventfd.h>

#include "utility.hpp"

// TODO: Make these call into one function.

void Connection::send_handshake(std::span<const std::byte> packet_buffer) {
    if (handshake_socket == -1) {
        throw std::runtime_error("Connection::send_handshake: Socket not initialised");
    }

    print_info("Sending %zu bytes on handshake socket", packet_buffer.size());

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

    print_verbose("Sending %zu bytes on client socket", packet_buffer.size());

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
    while (true) {
        int bytes_read = recv(client_socket, buffer.data(), buffer.size(), 0);
        if (bytes_read > 0) {
            print_debug("Received %d bytes from packet for client socket", bytes_read);
            buffer.resize(bytes_read);
        } else if (bytes_read == 0) {
            print_debug("Received 0 bytes on client socket");
            goto FINISHED;
        } else if (bytes_read == -1) {
            switch (errno) {
            case EAGAIN:
                print_debug("Nothing to receive on client socket");
                goto FINISHED;
            default:
                throw_linux("recv");
            }
        }
    }

FINISHED:
    print_info("Finished reading buffer with %zu bytes for client socket", buffer.size());

    return buffer;
}

[[nodiscard]] std::vector<std::byte> Connection::read_handshake_packet() {
    socklen_t source_address_size = sizeof(client_address);
    std::vector<std::byte> buffer(PACKET_SIZE);
    while (true) {
        int bytes_read = recvfrom(handshake_socket, buffer.data(), buffer.size(), 0, &client_address, &source_address_size);
        if (bytes_read > 0) {
            print_debug("Received %d bytes from packet for handshake socket", bytes_read);
            buffer.resize(bytes_read);
        } else if (bytes_read == 0) {
            goto FINISHED;
        } else if (bytes_read == -1) {
            switch (errno) {
            case EAGAIN:
                goto FINISHED;
            default:
                throw_linux("recv");
            }
        }
    }

FINISHED:
    print_info("Finished reading buffer with %zu bytes for handshake socket", buffer.size());

    return buffer;
}

void Connection::thread_function() {
    print_debug("Getting address info");

    addrinfo *address_info = nullptr;
    if (getaddrinfo(nullptr, port.c_str(), &handshake_hints, &address_info) != 0) {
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

        print_debug("Waiting for epoll event");
        if (epoll_wait(recv_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            print_debug("Shutdown event received");
            break;
        case EPOLL_EVENT_CLIENT_READABLE: {
            print_debug("Received on client socket");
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

    try {
        print_debug("Creating sockets");

        if ((handshake_socket = socket(handshake_hints.ai_family, handshake_hints.ai_socktype | SOCK_NONBLOCK, handshake_hints.ai_protocol)) == -1) {
            throw_linux("socket");
        }
        if ((client_socket = socket(client_hints.ai_family, client_hints.ai_socktype | SOCK_NONBLOCK, client_hints.ai_protocol)) == -1) {
            throw_linux("socket");
        }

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
    } catch (std::exception e) {
        cleanup();
        throw;
    }
}

void Connection::cleanup() noexcept {
    auto do_close = [](int &fd) {
        if (fd != -1) {
            close(fd);
            fd = -1;
        }
    };

    do_close(shutdown_eventfd);
    do_close(recv_epoll);
    do_close(client_send_epoll);
    do_close(handshake_send_epoll);
    do_close(client_socket);
    do_close(handshake_socket);
}

Connection::~Connection() {
    cleanup();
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
    if (inet_ntop(client_hints.ai_family, &sockname.sin_addr, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
        throw_linux("inet_ntop");
    }

    local_port = sockname.sin_port;
    print_debug("Client socket local address is %s:%hu", sockname_string.data(), local_port);
}

uint16_t Connection::get_port() {
    return local_port;
}