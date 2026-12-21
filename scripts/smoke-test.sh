#!/usr/bin/env bash
set -euo pipefail

image="${1:?Usage: smoke-test.sh IMAGE}"
container=$(docker run -d -p 127.0.0.1::8080 "$image")

cleanup() {
    docker logs "$container" || true
    docker rm -f "$container" >/dev/null || true
}
trap cleanup EXIT

address=$(docker port "$container" 8080/tcp)

for attempt in {1..20}; do
    if body=$(curl -fsS --max-time 2 "http://$address/") &&
        [[ "$body" == *"Hello Docker from C++!"* ]]; then
        echo "Smoke test passed"
        exit 0
    fi
    sleep 1
done

echo "Smoke test failed" >&2
exit 1

