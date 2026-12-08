#!/bin/bash
# Run as root on a Linux lab host. Only temporary network namespaces are changed.

set -euo pipefail
umask 077
temp=$(mktemp -d)
suffix=$(basename "$temp" | tr -cd '[:alnum:]' | cut -c1-16)
client=uc-client-$suffix
server=uc-server-$suffix
serverpid=
cleanup() {
    if [ -n "$serverpid" ]; then kill "$serverpid" 2>/dev/null || true; wait "$serverpid" 2>/dev/null || true; fi
    ip netns del "$client" 2>/dev/null || true
    ip netns del "$server" 2>/dev/null || true
    rm -rf "$temp"
}
trap cleanup EXIT
ip netns add "$server"
ip netns add "$client"
ip -n "$server" link add sv type veth peer name cv
ip -n "$server" link set cv netns "$client"
ip -n "$server" address add 198.18.44.1/24 dev sv
ip -n "$server" link set sv up
ip -n "$client" link set cv up
static() {
    ip -n "$client" -4 address flush dev cv
    ip -n "$client" address add 198.18.44.20/24 dev cv
    ip -n "$client" route replace default via 198.18.44.1 dev cv
}
verify_static() {
    ip -n "$client" -o -4 address show dev cv | grep -q '198.18.44.20/24'
    ip -n "$client" route show default | grep -q 'via 198.18.44.1 dev cv'
    ip netns exec "$client" ping -c 1 -W 1 198.18.44.1 >/dev/null
}
static
verify_static
cat > "$temp/lease" <<'HOOK'
#!/bin/sh
set -eu
case "$1" in
  bound)
    [ "$subnet" = 255.255.255.0 ] && [ "$ip" = 198.18.44.120 ] && [ "$router" = 198.18.44.1 ]
    ip -4 addr replace "$ip/24" dev "$interface"
    ip route replace default via "$router" dev "$interface"
    printf '%s\n' "$dns" > "$UC_LEASE_PATH"
  ;;
esac
HOOK
chmod 700 "$temp/lease"
ip netns exec "$server" dnsmasq --keep-in-foreground --user=root --group=root --log-facility=- --log-dhcp --dhcp-broadcast --conf-file=/dev/null --no-resolv --port=0 --interface=sv --bind-interfaces --dhcp-range=198.18.44.120,198.18.44.120,255.255.255.0,10m --dhcp-option=option:router,198.18.44.1 --dhcp-option=option:dns-server,198.18.44.2,198.18.44.3 --dhcp-leasefile="$temp/server.leases" --pid-file="$temp/dnsmasq.pid" > "$temp/server.log" 2>&1 &
serverpid=$!
for n in 1 2 3; do test ! -s "$temp/dnsmasq.pid" || break; sleep 1; done
ip -n "$client" -4 address flush dev cv
ip netns exec "$client" env UC_LEASE_PATH="$temp/lease-dns" busybox udhcpc -B -i cv -n -q -t 3 -T 1 -s "$temp/lease" > "$temp/dhcp.log" 2>&1 || { cat "$temp/dhcp.log" "$temp/server.log"; exit 1; }
ip -n "$client" -o -4 address show dev cv | grep -q '198.18.44.120/24'
ip -n "$client" route show default | grep -q 'via 198.18.44.1 dev cv'
grep -qx '198.18.44.2 198.18.44.3' "$temp/lease-dns"
ip netns exec "$client" ping -c 1 -W 1 198.18.44.1 >/dev/null
echo 'Isolated static-to-DHCP transition reached the gateway with the offered route and ordered DNS'
kill "$serverpid"
wait "$serverpid" || true
serverpid=
static
verify_static
ip -n "$client" -4 address flush dev cv
if ip netns exec "$client" env UC_LEASE_PATH="$temp/lease-dns" busybox udhcpc -B -i cv -n -q -t 2 -T 1 -s "$temp/lease" > "$temp/no-lease.log" 2>&1; then
    exit 1
fi
static
verify_static
echo 'No-lease case restored the static address and gateway in the isolated test'
