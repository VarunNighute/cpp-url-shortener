#pragma once

#include <cstdint>
#include <optional>
#include <string>

struct UrlRecord {
    std::string short_code;
    std::string original_url;
    std::optional<std::int64_t> expires_at_epoch;
    std::int64_t click_count{};
};

class Database {
public:
    explicit Database(std::string connection_string);

    std::string create_url(
        const std::string& original_url,
        const std::optional<std::int64_t>& expires_at_epoch,
        const std::optional<std::string>& custom_alias = std::nullopt
    );

    std::optional<UrlRecord> find_active_url(
        const std::string& code
    );

    bool delete_url(const std::string& code);

    std::optional<UrlRecord> get_url_stats(
        const std::string& code
    );

    void increment_click_count(const std::string& code);

    // Apply each Redis batch exactly once.
    void apply_click_batch(
        const std::string& batch_id,
        const std::string& code,
        long long count
    );

private:
    std::string connection_string_;
};

