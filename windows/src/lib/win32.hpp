#pragma once

[[noreturn]] void throw_win32_code(std::string_view function, DWORD error_code);
[[noreturn]] void throw_win32(std::string_view function);
[[noreturn]] void throw_wsa(std::string_view function);
void hresult(HRESULT result);
void compile_shader(std::string_view source_path, std::string_view entrypoint, std::string_view target, std::string_view output_path);
std::string get_working_directory();
Microsoft::WRL::ComPtr<ID3DBlob> load_shader(std::string_view filepath);
void close_handle(HANDLE &handle);

HANDLE get_module_handle();

template <typename T>
void set_name(Microsoft::WRL::ComPtr<T> object, std::wstring_view name) {
    reinterpret_cast<ID3D12Object *>(object.Get())->SetName(name.data());
}