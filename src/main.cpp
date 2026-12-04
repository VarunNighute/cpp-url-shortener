
#include "database.hpp"
#include "redis_cache.hpp"
#include "validation.hpp"

#include <crow.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

using json = nlohmann::json;

// ==================================================
// HELPERS
// ==================================================

std::string env_or(
    const char* name,
    const std::string& fallback
) {
    const char* value = std::getenv(name);
    return value ? value : fallback;
}

crow::response json_response(
    int status,
    const json& body
) {
    crow::response response(status, body.dump());

    response.set_header(
        "Content-Type",
        "application/json"
    );

    return response;
}

std::optional<std::int64_t> expiry_from_request(
    const json& body,
    int default_ttl_seconds
) {
    if (body.contains("ttl_seconds")) {
        if (!body["ttl_seconds"].is_number_integer()) {
            throw std::invalid_argument(
                "ttl_seconds must be an integer"
            );
        }

        const auto ttl =
            body["ttl_seconds"].get<std::int64_t>();

        if (ttl < 60 || ttl > 31536000) {
            throw std::invalid_argument(
                "ttl_seconds must be between 60 and 31536000"
            );
        }

        return static_cast<std::int64_t>(std::time(nullptr))
               + ttl;
    }

    if (default_ttl_seconds > 0) {
        return static_cast<std::int64_t>(std::time(nullptr))
               + default_ttl_seconds;
    }

    return std::nullopt;
}

// ==================================================
// REDIS -> POSTGRESQL SYNCHRONIZATION
// ==================================================

void flush_clicks_once(
    Database& db,
    RedisCache& cache
) {
    static std::atomic<unsigned long long> sequence{0};

    // Move active Redis counters into pending batches.
    for (const auto& code : cache.active_counter_codes()) {
        const auto timestamp =
            std::chrono::system_clock::now()
                .time_since_epoch()
                .count();

        const std::string pending_key =
            "clicks:pending:" + code + ":" +
            std::to_string(timestamp) + "-" +
            std::to_string(sequence.fetch_add(1));

        cache.move_counter_to_pending(
            code,
            pending_key
        );
    }

    // Apply pending batches to PostgreSQL.
    for (const auto& pending : cache.pending_batches()) {
        const std::string prefix = "clicks:pending:";

        if (pending.rfind(prefix, 0) != 0) {
            continue;
        }

        const std::string remainder =
            pending.substr(prefix.size());

        const auto separator = remainder.rfind(':');

        if (separator == std::string::npos) {
            continue;
        }

        const std::string code =
            remainder.substr(0, separator);

        try {
            auto count =
                cache.get_pending_counter(pending);

            if (!count) {
                continue;
            }

            db.apply_click_batch(
                pending,
                code,
                *count
            );

            // Delete Redis batch only after DB commit.
            cache.complete_pending(
                code,
                pending
            );

            std::cout
                << "[SYNC] " << code
                << " -> PostgreSQL: "
                << *count << " clicks\n";

        } catch (const std::exception& e) {
            std::cerr
                << "[SYNC ERROR] "
                << e.what() << '\n';

            // Leave pending batch for retry.
        }
    }
}

// ==================================================
// MAIN
// ==================================================

int main() {

    const std::string database_url = env_or(
        "DATABASE_URL",
        "postgresql://shortener:shortener@localhost:5432/shortener"
    );

    const std::string redis_host =
        env_or("REDIS_HOST", "127.0.0.1");

    const int redis_port =
        std::stoi(env_or("REDIS_PORT", "6379"));

    const int port =
        std::stoi(env_or("PORT", "8080"));

    const std::string base_url =
        env_or("BASE_URL", "http://localhost:8080");

    const int default_ttl =
        std::stoi(env_or("DEFAULT_TTL_SECONDS", "2592000"));

    Database db(database_url);
    RedisCache cache(redis_host, redis_port);

    crow::SimpleApp app;

    // ==================================================
    // 1. HEALTH
    // ==================================================

    CROW_ROUTE(app, "/health")
    ([] {
        return json_response(
            200,
            {{"status", "ok"}}
        );
    });

    // ==================================================
    // 2. CREATE URL
    // ==================================================

    CROW_ROUTE(app, "/api/shorten")
    .methods(crow::HTTPMethod::POST)
    ([&db, &base_url, default_ttl](
        const crow::request& req
    ) {
        try {
            const auto body = json::parse(req.body);

            if (!body.is_object() ||
                !body.contains("original_url") ||
                !body["original_url"].is_string()) {

                return json_response(
                    400,
                    {{"error", "original_url is required"}}
                );
            }

            const std::string original =
                body["original_url"].get<std::string>();

            if (!valid_http_url(original)) {
                return json_response(
                    400,
                    {{"error", "A valid http or https URL is required"}}
                );
            }

            std::optional<std::string> custom_alias;

            if (body.contains("custom_alias")) {
                if (!body["custom_alias"].is_string()) {
                    return json_response(
                        400,
                        {{"error", "custom_alias must be a string"}}
                    );
                }

                const std::string alias =
                    body["custom_alias"].get<std::string>();

                if (!valid_alias(alias)) {
                    return json_response(
                        400,
                        {{
                            "error",
                            "Alias must contain 3-16 characters: "
                            "letters, numbers, hyphens or underscores"
                        }}
                    );
                }

                custom_alias = alias;
            }

            const auto expires =
                expiry_from_request(body, default_ttl);

            const std::string code =
                db.create_url(original, expires, custom_alias);

            return json_response(
                201,
                {
                    {"short_code", code},
                    {"short_url", base_url + "/" + code},
                    {"original_url", original}
                }
            );

        } catch (const std::invalid_argument& e) {
            return json_response(
                400,
                {{"error", e.what()}}
            );

        } catch (const std::runtime_error& e) {
            if (std::string(e.what()) == "SHORT_CODE_EXISTS") {
                return json_response(
                    409,
                    {{"error", "Custom alias already exists"}}
                );
            }

            return json_response(
                500,
                {{"error", "Unable to create short URL"}}
            );

        } catch (const json::exception&) {
            return json_response(
                400,
                {{"error", "Invalid JSON request"}}
            );

        } catch (const std::exception&) {
            return json_response(
                500,
                {{"error", "Unable to create short URL"}}
            );
        }
    });

    // ==================================================
    // 3. REDIRECT
    // ==================================================

    CROW_ROUTE(app, "/<string>")
    ([&db, &cache](
        const crow::request&,
        const std::string& code
    ) {
        if (code == "favicon.ico") {
            return crow::response(404);
        }

        try {
            const std::string key = "url:" + code;
            const std::string counter_key = "clicks:" + code;

            std::string original_url;

            auto cached = cache.get(key);

            if (cached) {
                original_url = *cached;
            } else {
                auto record = db.find_active_url(code);

                if (!record) {
                    return json_response(
                        404,
                        {{"error", "Short URL not found or expired"}}
                    );
                }

                original_url = record->original_url;

                int ttl = 300;

                if (record->expires_at_epoch) {
                    const auto remaining =
                        *record->expires_at_epoch -
                        std::time(nullptr);

                    ttl = static_cast<int>(
                        std::clamp<std::int64_t>(
                            remaining, 1, 3600
                        )
                    );
                }

                cache.set(key, original_url, ttl);
            }

            auto count =
                cache.increment_counter(counter_key);

            if (!count) {
                db.increment_click_count(code);
            }

            crow::response response(302);
            response.set_header("Location", original_url);

            return response;

        } catch (const std::exception&) {
            return json_response(
                500,
                {{"error", "Unable to resolve short URL"}}
            );
        }
    });

    // ==================================================
    // 4. DELETE URL
    // ==================================================

    CROW_ROUTE(app, "/api/urls/<string>")
    .methods(crow::HTTPMethod::DELETE)
    ([&db, &cache](const std::string& code) {

        try {
            const bool deleted = db.delete_url(code);

            cache.erase("url:" + code);
            cache.erase("clicks:" + code);

            if (!deleted) {
                return json_response(
                    404,
                    {{"error", "URL not found"}}
                );
            }

            return json_response(
                200,
                {
                    {"deleted", true},
                    {"short_code", code}
                }
            );

        } catch (const std::exception&) {
            return json_response(
                500,
                {{"error", "Unable to delete URL"}}
            );
        }
    });

    // ==================================================
    // 5. STATISTICS
    // ==================================================

    CROW_ROUTE(app, "/api/urls/<string>/stats")
    ([&db, &cache](const std::string& code) {

        try {
            auto record = db.get_url_stats(code);

            if (!record) {
                return json_response(
                    404,
                    {{"error", "URL not found or expired"}}
                );
            }

            const auto redis_count =
                cache.get_counter("clicks:" + code);

            const long long total_clicks =
                record->click_count +
                redis_count.value_or(0);

            return json_response(
                200,
                {
                    {"short_code", record->short_code},
                    {"original_url", record->original_url},
                    {"click_count", total_clicks}
                }
            );

        } catch (const std::exception&) {
            return json_response(
                500,
                {{"error", "Unable to fetch URL statistics"}}
            );
        }
    });

    // ==================================================
    // 6. BACKGROUND SYNC THREAD
    // ==================================================

    std::atomic<bool> running{true};

    std::thread sync_worker([&]() {

        while (running.load()) {

            std::this_thread::sleep_for(
                std::chrono::seconds(5)
            );

            if (!running.load()) {
                break;
            }

            try {
                flush_clicks_once(db, cache);
            } catch (const std::exception& e) {
                std::cerr
                    << "[SYNC ERROR] "
                    << e.what() << '\n';
            }
        }
    });

    // ==================================================
    // START SERVER
    // ==================================================

    std::cout << "Click synchronization interval: 5 seconds\n";

    app.port(static_cast<std::uint16_t>(port))
       .multithreaded()
       .run();

    running = false;
    sync_worker.join();

    // Final synchronization attempt during shutdown.
    flush_clicks_once(db, cache);

    return 0;
}
