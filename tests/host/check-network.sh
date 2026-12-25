#!/usr/bin/env bash
# Read-only LAN checks. Never changes interfaces, routing or firewall rules.
set -euo pipefail
[[ $# -ge 1 && $# -le 2 ]] || { echo "Usage: $0 BOARD_IPV4 [BACKEND_PORT]" >&2; exit 2; }
board_ip=$1
port=${2:-8080}
[[ $board_ip =~ ^([0-9]{1,3}\.){3}[0-9]{1,3}$ ]] || { echo 'Expected board IPv4 address' >&2; exit 2; }
[[ $port =~ ^[0-9]{1,5}$ ]] && (( 10#$port > 0 && 10#$port <= 65535 )) || { echo 'Invalid port' >&2; exit 2; }
route=$(ip -4 route get "$board_ip")
echo "$route"
interface=$(awk '{for(i=1;i<NF;i++) if($i=="dev") {print $(i+1); exit}}' <<< "$route")
local_ip=$(awk '{for(i=1;i<NF;i++) if($i=="src") {print $(i+1); exit}}' <<< "$route")
[[ -n $interface && -n $local_ip ]] || { echo 'No usable local route found'; exit 1; }
echo "Listening sockets on TCP $port:"
ss -ltn "sport = :$port"
if command -v curl > /dev/null; then
    echo 'Local backend response:'
    curl --noproxy '*' --max-time 3 -sS "http://$local_ip:$port/api/state" || true
    echo
fi
if (( EUID != 0 )); then
    echo 'Firewall and packet-header checks need administrator authentication.'
    echo "Run: sudo bash tests/host/check-network.sh $board_ip $port"
    exit 3
fi
if command -v ufw > /dev/null; then
    echo 'Current UFW status (no rule changes):'
    ufw status verbose
fi
if command -v tcpdump > /dev/null; then
    echo "Incoming/outgoing TCP $port headers on $interface for up to 10 seconds. No payload dump."
    status=0
    timeout --kill-after=1s 10s tcpdump -i "$interface" -nn -c 12 "tcp port $port" || status=$?
    [[ $status == 0 || $status == 124 ]] || exit "$status"
    echo 'No incoming SYN suggests a route/AP-isolation issue; SYN without a response suggests host filtering.'
    echo 'SYN-ACK leaving without a completed handshake suggests a return-path/filtering issue.'
fi
