#include "../lib/lib.hpp"

Adapter_Info::Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast) : unicast(unicast), broadcast(broadcast) {}

[[nodiscard]] Adapter_Info get_adapter_info() {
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

                Adapter_Info adapter_info{ unicast_address, broadcast_address };
                return adapter_info;
                // socket_address = socket_address->Next;
            }
        }

        adapter_count++;
        adapter = adapter->Next;
    }

    throw std::runtime_error("No adapter found");
}

void compile_shader(std::string_view source_path, std::string_view entrypoint, std::string_view target, std::string_view output_path) {
    if (!std::filesystem::exists(source_path)) {
        std::println("Source path {} does not exist (cwd is {})", source_path, w32::cwd());
        abort();
    }

    if (std::filesystem::exists(output_path)) {
        std::filesystem::file_time_type last_update = std::filesystem::last_write_time(source_path);
        std::filesystem::file_time_type last_compile = std::filesystem::last_write_time(output_path);
        if (last_update <= last_compile) {
            return;
        }
    }

    std::string command = std::format("dxc {} -T {} -E {} -Zi -Qembed_debug -Od -Fo {}", source_path, target, entrypoint, output_path);
    if (system(command.data()) != 0) {
        std::println("Command failed: {}", command);
        abort();
    } else {
        std::println("{} compiled", output_path);
    }
}

Microsoft::WRL::ComPtr<ID3DBlob> load_shader(std::string_view filepath) {
    Microsoft::WRL::ComPtr<ID3DBlob> shader;
    std::vector<std::byte> shader_code = read_file(filepath.data());
    w32::hresult(D3DCreateBlob(shader_code.size(), &shader));
    std::span<std::byte> data_buffer{ reinterpret_cast<std::byte *>(shader->GetBufferPointer()), shader->GetBufferSize() };
    std::ranges::copy(shader_code, data_buffer.begin());
    return shader;
}