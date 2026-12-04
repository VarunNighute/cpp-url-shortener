#pragma once

#include <optional>
#include <string>
#include <vector>

class RedisCache {
public:
    RedisCache(std::string host, int port);

    std::optional<std::string> get(
        const std::string& key
    ) const;

    void set(
        const std::string& key,
        const std::string& value,
        int ttl_seconds
    ) const;

    void erase(const std::string& key) const;

    std::optional<long long> increment_counter(
        const std::string& key
    ) const;

    std::optional<long long> get_counter(
        const std::string& key
    ) const;

    std::vector<std::string> active_counter_codes() const;

    bool move_counter_to_pending(
        const std::string& code,
        const std::string& pending_key
    ) const;

    std::vector<std::string> pending_batches() const;

    std::optional<long long> get_pending_counter(
        const std::string& key
    ) const;

    void complete_pending(
        const std::string& code,
        const std::string& pending_key
    ) const;

private:
    std::string host_;
    int port_;
};
