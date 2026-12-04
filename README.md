# C++ URL Shortener

A REST API built with C++20, Crow, PostgreSQL, Redis and Docker Compose.

## Features
- Create short URLs using database sequence IDs encoded in Base62.
- Redirect using HTTP 302.
- PostgreSQL persistence and unique short-code constraint.
- Redis cache-aside lookup with graceful cache failure behavior.
- Optional URL TTL and configurable default expiry.
- Delete endpoint and basic statistics endpoint.
- URL input validation and health endpoint.

## Important implementation notes
- This is an educational portfolio project, not production-hardened software.
- The stats endpoint uses a read-only query. Redirect click counts are incremented by the active-URL lookup path.
- Redis connections are created per operation for simplicity. A production service should use a connection pool.
- Add authentication, rate limiting, abuse/malware checks, structured logging, metrics, migrations, and secrets management before public deployment.
- Sequential Base62 codes are predictable. Use a distributed ID generator or random opaque identifiers if enumeration resistance is required.

## Run with Docker
Requires Docker Engine and Docker Compose plugin.

```bash
docker compose up --build
```

API: `http://localhost:8080`

## API examples

Create:
```bash
curl -i -X POST http://localhost:8080/api/shorten \
  -H 'Content-Type: application/json' \
  -d '{"original_url":"https://www.amazon.in","ttl_seconds":86400}'
```

Redirect (replace CODE):
```bash
curl -i http://localhost:8080/CODE
```

Stats:
```bash
curl http://localhost:8080/api/urls/CODE/stats
```

Delete:
```bash
curl -i -X DELETE http://localhost:8080/api/urls/CODE
```

Health:
```bash
curl http://localhost:8080/health
```

## Build locally (Debian/Ubuntu)
Install:
```bash
sudo apt update
sudo apt install -y build-essential cmake git pkg-config libpqxx-dev libhiredis-dev libssl-dev zlib1g-dev nlohmann-json3-dev
```
Crow is fetched by CMake. Configure and build:
```bash
cmake -S . -B build
cmake --build build -j2
```
Start PostgreSQL and Redis locally, apply `sql/init.sql`, then set:
```bash
export DATABASE_URL='postgresql://shortener:shortener@localhost:5432/shortener'
export REDIS_HOST=127.0.0.1
export REDIS_PORT=6379
export PORT=8080
export BASE_URL=http://localhost:8080
./build/url-shortener
```

## Manual test checklist
1. `GET /health` returns `{"status":"ok"}`.
2. `POST /api/shorten` returns HTTP 201 and a short code.
3. `GET /{code}` returns HTTP 302 with a `Location` header.
4. Repeat redirect to exercise Redis cache.
5. Create with `ttl_seconds: 60`, wait at least 60 seconds, and verify 404.
6. Delete a code and verify subsequent lookup returns 404.
7. Test invalid URLs and malformed JSON return HTTP 400.

## API smoke test

After `docker compose up --build` has started the service, install `jq` and run:

```bash
sudo apt install -y jq
./tests/test_api.sh
```

The script checks health, URL creation, redirect headers, statistics and deletion.

## Suggested deeper automated tests
Use CTest or a test framework such as Catch2/GoogleTest for:
- Base62 boundary values (0, 61, 62, 3843).
- URL validation (http, https, invalid scheme, whitespace, oversized input).
- Expiry boundaries.
- Database uniqueness and concurrent ID allocation.
- Redis cache hit/miss and cache outage behavior.
- API response codes and redirect headers.

## Interview talking points
- Base62 encoding: O(log_62(n)) time and space in the number of digits.
- Redirect path: Redis cache hit avoids a PostgreSQL read.
- Database index: unique B-tree index on `short_code` supports efficient lookup.
- Expiration: enforce expiry in the database query, not only in Redis.
- Concurrency: PostgreSQL sequence provides atomic unique IDs across concurrent requests.
- Scale-out: stateless API instances behind a load balancer, shared PostgreSQL and Redis, database replication/partitioning as traffic grows.
