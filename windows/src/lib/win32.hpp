#pragma once

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

[[nodiscard]] Adapter_Info get_adapter_info();

void compile_shader(std::string_view source_path, std::string_view entrypoint, std::string_view target, std::string_view output_path);
Microsoft::WRL::ComPtr<ID3DBlob> load_shader(std::string_view filepath);

template <typename T>
void set_name(Microsoft::WRL::ComPtr<T> object, std::wstring_view name) {
    reinterpret_cast<ID3D12Object *>(object.Get())->SetName(name.data());
}

template <typename T>
void set_name(Microsoft::WRL::ComPtr<T> object, std::string_view name) {
    set_name(object, utf::convert(name));
}