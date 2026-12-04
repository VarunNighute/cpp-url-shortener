#include "base62.hpp"
#include <algorithm>
#include <stdexcept>

std::string encode_base62(std::uint64_t value) {
    static constexpr char alphabet[] =
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (value == 0) return "0";
    std::string result;
    while (value > 0) {
        result.push_back(alphabet[value % 62]);
        value /= 62;
    }
    std::reverse(result.begin(), result.end());
    return result;
}
