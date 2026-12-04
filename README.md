# C++ URL Shortener

[![CI](https://github.com/VarunNighute/cpp-url-shortener/actions/workflows/ci.yml/badge.svg)](https://github.com/VarunNighute/cpp-url-shortener/actions/workflows/ci.yml)

A high-performance URL shortening REST API built using **C++20, Crow, PostgreSQL, Redis, and Docker Compose**. The project focuses on efficient redirects, caching, concurrent request handling, and reliable click-counter synchronization.

## Features

- **URL Shortening:** Generates compact Base62 short codes using PostgreSQL sequence IDs.
- **HTTP Redirects:** Resolves short codes and redirects using HTTP 302.
- **PostgreSQL Persistence:** Stores URLs, expiration timestamps, and click statistics.
- **Redis Cache-Aside:** Caches URL lookups to reduce database reads.
- **Cache Failure Handling:** Falls back to PostgreSQL when Redis is unavailable.
- **Click Tracking:** Uses Redis atomic counters for efficient redirect tracking.
- **Counter Synchronization:** Periodically batches Redis click counters into PostgreSQL.
- **Custom Aliases:** Supports user-defined short codes with duplicate protection.
- **URL Expiration:** Supports configurable TTL and automatic expiration checks.
- **REST API:** Includes URL creation, redirection, deletion, statistics, and health endpoints.
- **Containerization:** Runs using Docker Compose.
- **Automated Testing:** GoogleTest unit tests, API integration tests, and concurrency tests.
- **CI Pipeline:** GitHub Actions automatically builds and tests the project.

## Tech Stack

| Component | Technology |
|---|---|
| Language | C++20 |
| HTTP Framework | Crow |
| Database | PostgreSQL 16 |
| Cache | Redis 7 |
| JSON | nlohmann/json |
| Database Client | libpqxx |
| Redis Client | hiredis |
| Build System | CMake |
| Containerization | Docker, Docker Compose |
| Testing | GoogleTest, Shell, ApacheBench |
| CI/CD | GitHub Actions |

## Architecture

```text
                   Client
                     |
                     v
              Crow HTTP Server
                     |
          +----------+----------+
          |                     |
          v                     v
    POST /shorten          GET /{code}
          |                     |
          v                     v
      PostgreSQL             Redis Cache
      ID Sequence             Lookup
          |                     |
          v                +----+----+
      Base62 Code           |         |
          |               HIT       MISS
          v                |         |
      Store URL             |         v
          |                 |     PostgreSQL
          v                 |         |
       Response             +----+----+
                                   |
                                   v
                              HTTP 302
                                   |
                                   v
                              Click Count
                                   |
                              Redis INCR
                                   |
                                   v
                         Background Sync Worker
                                   |
                                   v
                               PostgreSQL
```

### Key Design Decisions

**1. Base62 ID Generation**

- PostgreSQL sequence generates unique numeric IDs.
- IDs are converted into Base62 strings.
- This produces compact short codes.
- Sequence allocation avoids collisions during concurrent URL creation.

**2. Redis Cache-Aside**

- Redirect requests first check Redis.
- Cache hits return the original URL without querying PostgreSQL.
- Cache misses retrieve the URL from PostgreSQL and populate Redis.
- Redis failures fall back to database lookups.

**3. Click Counter Synchronization**

- Redis `INCR` provides atomic click-counter updates.
- An active counter set tracks URLs with pending updates.
- A background worker periodically moves counters into pending batches.
- PostgreSQL applies each batch using a transaction and batch ledger.
- Batch IDs provide idempotency, preventing duplicate database increments when a batch is retried.
- Pending Redis batches are cleared only after successful database application.

**4. Concurrent Request Handling**

- PostgreSQL sequences allocate unique IDs.
- Database uniqueness constraints protect short codes.
- Redis atomic operations handle concurrent click increments.
- Integration tests verify concurrent redirects and URL creation.

## API Endpoints

| Method | Endpoint | Description |
|---|---|---|
| GET | `/health` | Health check |
| POST | `/api/shorten` | Create short URL |
| GET | `/{code}` | Redirect to original URL |
| GET | `/api/urls/{code}/stats` | Retrieve URL statistics |
| DELETE | `/api/urls/{code}` | Delete a short URL |

### Create a Short URL

```bash
curl -X POST http://localhost:8080/api/shorten \
  -H 'Content-Type: application/json' \
  -d '{
    "original_url": "https://www.amazon.in",
    "ttl_seconds": 86400
  }'
```

Custom alias example:

```bash
curl -X POST http://localhost:8080/api/shorten \
  -H 'Content-Type: application/json' \
  -d '{
    "original_url": "https://www.amazon.in",
    "custom_alias": "amazon123"
  }'
```

### Redirect

```bash
curl -i http://localhost:8080/CODE
```

### Retrieve Statistics

```bash
curl http://localhost:8080/api/urls/CODE/stats
```

### Delete a URL

```bash
curl -X DELETE http://localhost:8080/api/urls/CODE
```

### Health Check

```bash
curl http://localhost:8080/health
```

## Running with Docker

### Prerequisites

- Docker Engine
- Docker Compose plugin

### Start the application

```bash
git clone https://github.com/VarunNighute/cpp-url-shortener.git
cd cpp-url-shortener

docker compose up --build
```

API available at:

```text
http://localhost:8080
```

Run in detached mode:

```bash
docker compose up --build -d
```

Stop services:

```bash
docker compose down
```

Remove containers and persistent volumes:

```bash
docker compose down -v
```

## Testing

### Unit Tests

The project uses GoogleTest and CTest.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

Current unit test coverage includes:

- Base62 encoding and boundary values.
- URL validation.
- Custom alias validation.

**Current result:** 25 unit tests passing.

### API Integration Tests

Start the Docker services:

```bash
docker compose up --build -d
```

Run:

```bash
./tests/test_api.sh
```

The integration tests cover:

- Health endpoint.
- Invalid URL and alias validation.
- URL creation and duplicate aliases.
- Redirect responses.
- Concurrent redirects.
- Click statistics.
- URL deletion.
- URL expiration.

### Concurrency Tests

```bash
./tests/test_concurrency.sh
```

The concurrency test creates multiple URLs in parallel and verifies unique short codes and successful redirects.

### Redis Failure Testing

The application was also tested with Redis temporarily unavailable.

Observed behavior:

- Redirect requests continued working through PostgreSQL fallback.
- Click counts were maintained using the fallback path.
- Redis recovery restored normal cache operation.

## Performance Benchmark

ApacheBench was used to evaluate redirect throughput on the local development environment.

| Metric | Benchmark 1 | Benchmark 2 |
|---|---:|---:|
| Total Requests | 1,000 | 5,000 |
| Concurrent Requests | 50 | 100 |
| Requests/Second | 4,715.65 | 5,520.45 |
| Mean Response Time | 10.603 ms | 18.114 ms |
| 95th Percentile | 20 ms | 33 ms |
| Failed Requests | 0 | 0 |

Benchmark commands:

```bash
ab -n 1000 -c 50 http://localhost:8080/4
```

```bash
ab -n 5000 -c 100 http://localhost:8080/4
```

**Note:** These are local benchmark results, not production capacity measurements. HTTP 302 responses are expected for redirect requests.

## Continuous Integration

GitHub Actions automatically:

1. Installs build dependencies.
2. Configures the CMake project.
3. Builds the C++ application.
4. Executes unit tests.
5. Builds and starts Docker Compose services.
6. Waits for API readiness.
7. Runs API integration tests.
8. Cleans up Docker services.

Repository: https://github.com/VarunNighute/cpp-url-shortener

## Future Improvements

- Connection pooling for PostgreSQL and Redis.
- Rate limiting and abuse prevention.
- Authentication and API key support.
- Structured logging and monitoring.
- Distributed ID generation.
- Database migrations.
- Load balancing and horizontal API scaling.
- More extensive fault-injection and stress testing.

## Engineering Concepts Demonstrated

- REST API development in modern C++.
- Base62 encoding and ID generation.
- Database indexing and transaction handling.
- Redis caching and atomic counters.
- Cache failure handling.
- Idempotent batch processing.
- Concurrent request handling.
- Docker-based deployment.
- Automated unit and integration testing.
- Performance benchmarking.
- CI automation.
