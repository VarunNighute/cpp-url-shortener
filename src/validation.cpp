#include "validation.hpp"

#include <regex>

bool valid_http_url(const std::string& url) {
    static const std::regex pattern(
        R"(^(https?)://[^\s/$.?#].[^\s]*$)",
        std::regex::icase
    );

    return url.size() <= 4096 &&
           std::regex_match(url, pattern);
}

bool valid_alias(const std::string& alias) {
    static const std::regex pattern(
        R"(^[A-Za-z0-9_-]{3,16}$)"
    );

    return std::regex_match(alias, pattern);
}
