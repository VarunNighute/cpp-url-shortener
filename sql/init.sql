CREATE SEQUENCE IF NOT EXISTS url_id_seq START 1;

CREATE TABLE IF NOT EXISTS urls (
    id          BIGINT PRIMARY KEY,
    short_code  VARCHAR(16) NOT NULL UNIQUE,
    original_url TEXT NOT NULL,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    expires_at  TIMESTAMPTZ,
    click_count BIGINT NOT NULL DEFAULT 0 CHECK (click_count >= 0)
);

CREATE INDEX IF NOT EXISTS idx_urls_expires_at ON urls (expires_at);
