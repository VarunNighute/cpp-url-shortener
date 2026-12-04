
#!/usr/bin/env bash
set -euo pipefail

BASE="${BASE_URL:-http://localhost:8080}"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

echo "[1/3] Creating 50 URLs concurrently"

seq 1 50 | xargs -P 10 -I{} bash -c '
    response=$(curl -fsS -X POST "$1/api/shorten" \
        -H "Content-Type: application/json" \
        -d "{\"original_url\":\"https://example.com/concurrent/{}\"}")

    echo "$response" > "$2/result_{}.json"
' _ "$BASE" "$TEMP_DIR"

SUCCESS_COUNT=0

for file in "$TEMP_DIR"/result_*.json; do
    jq -e '.short_code != null and .short_url != null' \
        "$file" >/dev/null
    SUCCESS_COUNT=$((SUCCESS_COUNT + 1))
done

test "$SUCCESS_COUNT" -eq 50

echo "50 URL creations successful"

echo "[2/3] Checking short-code uniqueness"

CODE_COUNT=$(
    jq -r '.short_code' "$TEMP_DIR"/result_*.json |
    sort -u |
    wc -l
)

echo "Unique codes: $CODE_COUNT"
test "$CODE_COUNT" -eq 50

echo "[3/3] Checking redirects"

for file in "$TEMP_DIR"/result_*.json; do
    CODE=$(jq -r '.short_code' "$file")

    STATUS=$(curl -sS -o /dev/null \
        -w "%{http_code}" "$BASE/$CODE")

    test "$STATUS" = "302"
done

echo "All 50 URLs redirected successfully"
echo "Concurrent URL creation test passed"
