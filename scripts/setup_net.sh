#!/bin/sh
# Creates the test links (needs root):
#   veth0 <-> veth1          : layer-2 GOOSE link (both ends in the root namespace, MTU 1500)
#   veth2 <-> veth3 (netns)  : IP link for the TCP handshake; veth3 lives in namespace "pqcsub"
#   veth4 <-> veth5          : jumbo-frame link (MTU 9000) for the out-of-standard ML-DSA-per-frame experiment
set -e
ip link show veth0 >/dev/null 2>&1 || ip link add veth0 type veth peer name veth1
ip link set veth0 up; ip link set veth1 up
# a namespace file can survive a restart without its mount (e.g. after "wsl --shutdown"): recreate it then
if ! ip netns exec pqcsub true 2>/dev/null; then
  ip netns delete pqcsub 2>/dev/null || rm -f /var/run/netns/pqcsub
  ip link delete veth2 2>/dev/null || true
  ip netns add pqcsub
fi
if ! ip link show veth2 >/dev/null 2>&1; then
  ip link add veth2 type veth peer name veth3
  ip link set veth3 netns pqcsub
  ip addr add 10.61.0.1/24 dev veth2
  ip netns exec pqcsub ip addr add 10.61.0.2/24 dev veth3
fi
ip link set veth2 up
ip netns exec pqcsub ip link set veth3 up
ip netns exec pqcsub ip link set lo up
ip link show veth4 >/dev/null 2>&1 || ip link add veth4 type veth peer name veth5
ip link set veth4 mtu 9000; ip link set veth5 mtu 9000
ip link set veth4 up; ip link set veth5 up
ip -br link | grep veth
