#!/bin/sh
set -eu
method=${1:-GET}
resource=${2:-/status}
body_file=${3:-}
key=${MPUW1801_API_KEY:-${ESP_RELAY_API_KEY:-}}
base=${MPUW1801_API_BASE:-http://mpuw1801.local/api/v1}
[ -n "$key" ] || { echo 'Set MPUW1801_API_KEY to a generated key.' >&2; exit 2; }
case "$resource" in /*) ;; *) echo 'Use a resource path such as /status.' >&2; exit 2;; esac
case "$resource" in //*) echo 'Network-path URLs are not allowed.' >&2; exit 2;; esac
set -- --fail-with-body --silent --show-error --max-time 15 --max-redirs 0 --proto '=http,https' --request "$method" --header @- --header 'Accept: application/json'
case "$method" in
    POST|PUT|PATCH)
        [ -n "$body_file" ] || { echo 'Provide a JSON body file.' >&2; exit 2; }
        set -- "$@" --header 'Content-Type: application/json' --data-binary "@$body_file";;
    GET|DELETE)
        [ -z "$body_file" ] || { echo 'GET/DELETE do not accept a body.' >&2; exit 2; };;
    *) echo 'Use GET, POST, PUT, PATCH or DELETE.' >&2; exit 2;;
esac
if [ -n "${MPUW1801_ETAG:-}" ]; then set -- "$@" --header "If-Match: $MPUW1801_ETAG"; fi
# Feed the bearer header over stdin; never retry a mutating request automatically.
printf 'Authorization: Bearer %s\n' "$key" | curl "$@" "${base%/}$resource"
