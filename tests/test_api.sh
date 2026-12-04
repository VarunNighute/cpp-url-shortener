
#!/usr/bin/env bash
set -euo pipefail

BASE="${BASE_URL:-http://localhost:8080}"
SKIP_EXPIRY="${SKIP_EXPIRY:-0}"

command -v curl >/dev/null || {
    echo "curl is required"
    exit 1
}

command -v jq >/dev/null || {
    echo "jq is required"
    exit 1
}

BODY="$(mktemp)"
HEADERS="$(mktemp)"
trap 'rm -f "$BODY" "$HEADERS"' EXIT

request_status() {
    curl -sS -o "$BODY" -w "%{http_code}" "$@"
}

echo "[1/8] Health endpoint"

STATUS="$(request_status "$BASE/health")"
test "$STATUS" = "200"
jq -e '.status == "ok"' "$BODY" >/dev/null

echo "[2/8] Invalid URL validation"

STATUS="$(request_status -X POST "$BASE/api/shorten" \
    -H 'Content-Type: application/json' \
    -d '{"original_url":"ftp://example.com"}')"
test "$STATUS" = "400"

echo "[3/8] Invalid alias validation"

STATUS="$(request_status -X POST "$BASE/api/shorten" \
    -H 'Content-Type: application/json' \
    -d '{"original_url":"https://example.com","custom_alias":"ab"}')"
test "$STATUS" = "400"

echo "[4/8] Create URL with custom alias"

ALIAS="apitest$$"

STATUS="$(request_status -X POST "$BASE/api/shorten" \
    -H 'Content-Type: application/json' \
    -d "{\"original_url\":\"https://example.com/path\",\"custom_alias\":\"$ALIAS\",\"ttl_seconds\":3600}")"

test "$STATUS" = "201"

jq -e --arg alias "$ALIAS" \
    '.short_code == $alias' "$BODY" >/dev/null

echo "Created alias: $ALIAS"

echo "[5/8] Duplicate alias rejection"

STATUS="$(request_status -X POST "$BASE/api/shorten" \
    -H 'Content-Type: application/json' \
    -d "{\"original_url\":\"https://another.com\",\"custom_alias\":\"$ALIAS\"}")"

test "$STATUS" = "409"

echo "[6/8] Redirect and concurrent requests"

STATUS="$(curl -sS -D "$HEADERS" -o /dev/null \
    -w "%{http_code}" "$BASE/$ALIAS")"

test "$STATUS" = "302"

LOCATION="$(awk 'BEGIN{IGNORECASE=1} /^Location:/ {
    sub(/\r$/, "", $2)
    print $2
}' "$HEADERS")"

test "$LOCATION" = "https://example.com/path"

CONCURRENT_CODES="$(
    seq 1 20 |
    xargs -P 5 -I{} curl -sS -o /dev/null \
        -w '%{http_code}\n' "$BASE/$ALIAS"
)"

SUCCESS_COUNT="$(grep -c '^302$' <<< "$CONCURRENT_CODES")"
test "$SUCCESS_COUNT" -eq 20

echo "20 concurrent redirects successful"

echo "[7/8] Click statistics"

STATUS="$(request_status "$BASE/api/urls/$ALIAS/stats")"
test "$STATUS" = "200"

jq -e --arg alias "$ALIAS" \
    '.short_code == $alias and .click_count == 21' "$BODY" >/dev/null

echo "Click count verified: 21"

echo "[8/8] URL deletion"

STATUS="$(request_status -X DELETE "$BASE/api/urls/$ALIAS")"
test "$STATUS" = "200"

jq -e '.deleted == true' "$BODY" >/dev/null

STATUS="$(curl -sS -o /dev/null -w "%{http_code}" "$BASE/$ALIAS")"
test "$STATUS" = "404"

echo "URL deletion verified"

if [[ "$SKIP_EXPIRY" != "1" ]]; then
    echo "[Optional] URL expiration"

    EXPIRE_ALIAS="expire$$"

    STATUS="$(request_status -X POST "$BASE/api/shorten" \
        -H 'Content-Type: application/json' \
        -d "{\"original_url\":\"https://example.com/expiry\",\"custom_alias\":\"$EXPIRE_ALIAS\",\"ttl_seconds\":60}")"

    test "$STATUS" = "201"

    echo "Waiting 65 seconds for URL expiration..."
    sleep 65

    STATUS="$(curl -sS -o /dev/null -w "%{http_code}" \
        "$BASE/$EXPIRE_ALIAS")"

    test "$STATUS" = "404"

    echo "URL expiration verified"
else
    echo "Skipping expiry test in CI"
fi

echo
echo "All API integration tests passed."
