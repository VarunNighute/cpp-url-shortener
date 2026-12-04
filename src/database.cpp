#include "database.hpp"
#include "base62.hpp"

#include <pqxx/pqxx>

#include <cstdint>
#include <stdexcept>
#include <utility>

Database::Database(std::string connection_string)
    : connection_string_(std::move(connection_string)) {

    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    txn.exec(R"(
        CREATE TABLE IF NOT EXISTS click_batches (
            batch_id TEXT PRIMARY KEY,
            short_code VARCHAR(16) NOT NULL,
            click_count BIGINT NOT NULL CHECK (click_count > 0),
            applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
        )
    )");

    txn.commit();
}

// CREATE URL
std::string Database::create_url(
    const std::string& original_url,
    const std::optional<std::int64_t>& expires_at_epoch,
    const std::optional<std::string>& custom_alias
) {
    try {
        pqxx::connection conn(connection_string_);
        pqxx::work txn(conn);

        auto result = txn.exec(
            "SELECT nextval('url_id_seq')"
        );

        const std::int64_t id =
            result[0][0].as<std::int64_t>();

        const std::string code = custom_alias
            ? *custom_alias
            : encode_base62(static_cast<std::uint64_t>(id));

        if (expires_at_epoch) {
            txn.exec_params(
                R"(
                    INSERT INTO urls
                    (id, short_code, original_url, expires_at)
                    VALUES ($1, $2, $3, to_timestamp($4))
                )",
                id, code, original_url, *expires_at_epoch
            );
        } else {
            txn.exec_params(
                R"(
                    INSERT INTO urls
                    (id, short_code, original_url, expires_at)
                    VALUES ($1, $2, $3, NULL)
                )",
                id, code, original_url
            );
        }

        txn.commit();
        return code;

    } catch (const pqxx::unique_violation&) {
        throw std::runtime_error("SHORT_CODE_EXISTS");
    }
}

// FIND ACTIVE URL
std::optional<UrlRecord> Database::find_active_url(
    const std::string& code
) {
    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    auto result = txn.exec_params(
        R"(
            SELECT short_code, original_url,
                   EXTRACT(EPOCH FROM expires_at)::BIGINT
                       AS expires_at_epoch,
                   click_count
            FROM urls
            WHERE short_code = $1
              AND (expires_at IS NULL OR expires_at > NOW())
        )",
        code
    );

    if (result.empty()) return std::nullopt;

    UrlRecord record;
    record.short_code = result[0]["short_code"].as<std::string>();
    record.original_url = result[0]["original_url"].as<std::string>();
    record.click_count = result[0]["click_count"].as<std::int64_t>();

    if (!result[0]["expires_at_epoch"].is_null()) {
        record.expires_at_epoch =
            result[0]["expires_at_epoch"].as<std::int64_t>();
    }

    return record;
}

// DELETE URL
bool Database::delete_url(const std::string& code) {
    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    auto result = txn.exec_params(
        "DELETE FROM urls WHERE short_code = $1",
        code
    );

    txn.commit();
    return result.affected_rows() > 0;
}

// GET STATISTICS
std::optional<UrlRecord> Database::get_url_stats(
    const std::string& code
) {
    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    auto result = txn.exec_params(
        R"(
            SELECT short_code, original_url,
                   EXTRACT(EPOCH FROM expires_at)::BIGINT
                       AS expires_at_epoch,
                   click_count
            FROM urls
            WHERE short_code = $1
        )",
        code
    );

    if (result.empty()) return std::nullopt;

    UrlRecord record;
    record.short_code = result[0]["short_code"].as<std::string>();
    record.original_url = result[0]["original_url"].as<std::string>();
    record.click_count = result[0]["click_count"].as<std::int64_t>();

    if (!result[0]["expires_at_epoch"].is_null()) {
        record.expires_at_epoch =
            result[0]["expires_at_epoch"].as<std::int64_t>();
    }

    return record;
}

// POSTGRESQL FALLBACK
void Database::increment_click_count(const std::string& code) {
    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    txn.exec_params(
        "UPDATE urls SET click_count = click_count + 1 "
        "WHERE short_code = $1",
        code
    );

    txn.commit();
}

// APPLY REDIS BATCH EXACTLY ONCE
void Database::apply_click_batch(
    const std::string& batch_id,
    const std::string& code,
    long long count
) {
    if (count <= 0) return;

    pqxx::connection conn(connection_string_);
    pqxx::work txn(conn);

    auto inserted = txn.exec_params(
        R"(
            INSERT INTO click_batches
                (batch_id, short_code, click_count)
            VALUES ($1, $2, $3)
            ON CONFLICT (batch_id) DO NOTHING
        )",
        batch_id,
        code,
        count
    );

    // Only increment if this batch is new.
    if (inserted.affected_rows() > 0) {
        txn.exec_params(
            R"(
                UPDATE urls
                SET click_count = click_count + $1
                WHERE short_code = $2
            )",
            count,
            code
        );
    }

    txn.commit();
}
