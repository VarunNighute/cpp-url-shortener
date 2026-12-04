#include "redis_cache.hpp"

#include <hiredis/hiredis.h>

#include <memory>
#include <string>
#include <vector>
#include <utility>

namespace {

struct ContextDeleter {
    void operator()(redisContext* ctx) const {
        if (ctx) redisFree(ctx);
    }
};

using ContextPtr =
    std::unique_ptr<redisContext, ContextDeleter>;

using ReplyPtr =
    std::unique_ptr<redisReply, decltype(&freeReplyObject)>;

ContextPtr connect_redis(
    const std::string& host,
    int port
) {
    timeval timeout{1, 500000};

    ContextPtr ctx(
        redisConnectWithTimeout(
            host.c_str(),
            port,
            timeout
        )
    );

    if (!ctx || ctx->err) return nullptr;

    return ctx;
}

std::optional<long long> read_integer(
    redisContext* ctx,
    const std::string& key
) {
    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(ctx, "GET %s", key.c_str())
        ),
        freeReplyObject
    );

    if (!reply) return std::nullopt;

    if (reply->type == REDIS_REPLY_NIL) return 0;

    if (reply->type != REDIS_REPLY_STRING) {
        return std::nullopt;
    }

    try {
        return std::stoll(
            std::string(reply->str, reply->len)
        );
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<std::string> read_set(
    redisContext* ctx,
    const std::string& key
) {
    std::vector<std::string> values;

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(ctx, "SMEMBERS %s", key.c_str())
        ),
        freeReplyObject
    );

    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return values;
    }

    for (size_t i = 0; i < reply->elements; ++i) {
        auto* element = reply->element[i];

        if (element && element->type == REDIS_REPLY_STRING) {
            values.emplace_back(
                element->str,
                element->len
            );
        }
    }

    return values;
}

} // namespace

RedisCache::RedisCache(std::string host, int port)
    : host_(std::move(host)), port_(port) {
}

std::optional<std::string> RedisCache::get(
    const std::string& key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return std::nullopt;

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(ctx.get(), "GET %s", key.c_str())
        ),
        freeReplyObject
    );

    if (!reply || reply->type != REDIS_REPLY_STRING) {
        return std::nullopt;
    }

    return std::string(reply->str, reply->len);
}

void RedisCache::set(
    const std::string& key,
    const std::string& value,
    int ttl_seconds
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return;

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(
                ctx.get(),
                "SETEX %s %d %s",
                key.c_str(),
                ttl_seconds,
                value.c_str()
            )
        ),
        freeReplyObject
    );
}

void RedisCache::erase(const std::string& key) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return;

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(ctx.get(), "DEL %s", key.c_str())
        ),
        freeReplyObject
    );
}

std::optional<long long> RedisCache::increment_counter(
    const std::string& key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return std::nullopt;

    const std::string code =
        key.rfind("clicks:", 0) == 0
            ? key.substr(7)
            : key;

    static const char* script =
        "local n=redis.call('INCR',KEYS[1]); "
        "redis.call('SADD',KEYS[2],ARGV[1]); "
        "return n";

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(
                ctx.get(),
                "EVAL %s 2 %s clicks:active %s",
                script,
                key.c_str(),
                code.c_str()
            )
        ),
        freeReplyObject
    );

    if (!reply || reply->type != REDIS_REPLY_INTEGER) {
        return std::nullopt;
    }

    return reply->integer;
}

std::optional<long long> RedisCache::get_counter(
    const std::string& key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return std::nullopt;

    auto current = read_integer(ctx.get(), key);

    if (!current) return std::nullopt;

    long long total = *current;

    const std::string code =
        key.rfind("clicks:", 0) == 0
            ? key.substr(7)
            : key;

    const std::string prefix =
        "clicks:pending:" + code + ":";

    for (const auto& pending : read_set(
             ctx.get(), "clicks:pending")) {

        if (pending.rfind(prefix, 0) != 0) continue;

        auto value = read_integer(ctx.get(), pending);

        if (value) total += *value;
    }

    return total;
}

std::vector<std::string>
RedisCache::active_counter_codes() const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return {};

    return read_set(ctx.get(), "clicks:active");
}

bool RedisCache::move_counter_to_pending(
    const std::string& code,
    const std::string& pending_key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return false;

    const std::string counter_key = "clicks:" + code;

    static const char* script =
        "if redis.call('EXISTS',KEYS[1]) == 1 then "
        "redis.call('RENAME',KEYS[1],KEYS[2]); "
        "redis.call('SADD',KEYS[3],KEYS[2]); "
        "return 1; "
        "else "
        "redis.call('SREM',KEYS[4],ARGV[1]); "
        "return 0; "
        "end";

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(
                ctx.get(),
                "EVAL %s 4 %s %s clicks:pending "
                "clicks:active %s",
                script,
                counter_key.c_str(),
                pending_key.c_str(),
                code.c_str()
            )
        ),
        freeReplyObject
    );

    return reply &&
           reply->type == REDIS_REPLY_INTEGER &&
           reply->integer == 1;
}

std::vector<std::string>
RedisCache::pending_batches() const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return {};

    return read_set(ctx.get(), "clicks:pending");
}

std::optional<long long>
RedisCache::get_pending_counter(
    const std::string& key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return std::nullopt;

    return read_integer(ctx.get(), key);
}

void RedisCache::complete_pending(
    const std::string& code,
    const std::string& pending_key
) const {
    auto ctx = connect_redis(host_, port_);

    if (!ctx) return;

    static const char* script =
        "redis.call('DEL',KEYS[1]); "
        "redis.call('SREM',KEYS[2],KEYS[1]); "
        "if redis.call('EXISTS',KEYS[3]) == 0 then "
        "redis.call('SREM',KEYS[4],ARGV[1]); "
        "end "
        "return 1";

    const std::string counter_key = "clicks:" + code;

    ReplyPtr reply(
        static_cast<redisReply*>(
            redisCommand(
                ctx.get(),
                "EVAL %s 4 %s clicks:pending %s "
                "clicks:active %s",
                script,
                pending_key.c_str(),
                counter_key.c_str(),
                code.c_str()
            )
        ),
        freeReplyObject
    );
}
