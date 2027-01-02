#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -Wall -Wextra -Werror -O2 -std=c11 -Icommon tests/test_wire.c -o "$tmp/wire"
"$tmp/wire"
cc -Wall -Wextra -Werror -O2 -std=c11 -Icommon tests/test_gateway.c -o "$tmp/gateway"
"$tmp/gateway"
cc -Wall -Wextra -Werror -O2 -std=c11 tests/test_lte.c -o "$tmp/lte"
"$tmp/lte"
cc -Wall -Wextra -Werror -O2 -std=c11 tests/test_cmux.c -o "$tmp/cmux"
"$tmp/cmux"
cc -Wall -Wextra -Werror -O2 -std=c11 tests/test_vlan.c -o "$tmp/vlan"
"$tmp/vlan"
python -m unittest discover -s tests -v
sh tests/usb_sim.sh
