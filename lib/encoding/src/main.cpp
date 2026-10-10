#include <encoding/encoding.hpp>

#include <print>

int main() {
    std::wstring utf16_from_utf8 = utf::convert("€50. é 😊");
    std::string utf8_from_utf16 = utf::convert(L"€50. é 😊");
    return 0;
}