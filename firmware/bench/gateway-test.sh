#!/bin/sh
# Run only against an already authorized, isolated live gateway.
set -eu
cd "$(dirname "$0")"
: "${PORT:?Set PORT to the Walter USB serial device}"
: "${IFACE:?Set IFACE to the dedicated Ethernet adapter}"
peer=192.168.250.2
target=1.1.1.1

check_route() {
    route=$(ip -4 route get "${1:-$target}" from "$peer")
    case " $route " in
        *" via 192.168.250.1 dev $IFACE "*) ;;
        *) echo "Unexpected path: $route" >&2; exit 1 ;;
    esac
}

status() {
    state=$(python3 bridge.py -p "$PORT" gateway)
    echo "$state"
    case "$state" in gateway=online*) ;; *) exit 1 ;; esac
}

check_route
status
ping -n -I "$peer" -c 2 -W 4 192.168.250.1
check_route
ping -n -I "$peer" -c 3 -W 5 "$target"
# Deliberately use a different address from the original single-host test.
check_route 8.8.8.8
answers=$(dig -b "$peer" @8.8.8.8 example.com A +tries=1 +time=6 +short)
test -n "$answers"
echo 'DNS answer received'
# Verify a port outside the old 443/53 allowlist with the same DNS answer.
web=$(printf '%s\n' "$answers" | awk '/^[0-9]+[.][0-9]+[.][0-9]+[.][0-9]+$/ {print; exit}')
test -n "$web"
check_route "$web"
curl --noproxy '*' --interface "$peer" --max-time 20 --fail --silent --show-error \
    --resolve "example.com:80:$web" --output /dev/null --write-out 'HTTP status %{http_code}\n' \
    http://example.com/
check_route
curl --noproxy '*' --interface "$peer" --max-time 20 --fail --silent --show-error \
    --output /dev/null --write-out 'HTTPS status %{http_code}\n' "https://$target/cdn-cgi/trace"
status
