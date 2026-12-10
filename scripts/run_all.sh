#!/bin/bash
# Runs every experiment and writes raw results to results/raw/. Needs root (raw Ethernet sockets, veth, netns).
# REPEATS (default 3) independent trials are run for every benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
R=${REPEATS:-3}
OUT=results/raw
rm -rf "$OUT"; mkdir -p "$OUT/frames"
./scripts/setup_net.sh >/dev/null

echo "== environment"
python3 scripts/capture_env.py > "$OUT/environment.json"

echo "== Experiment E: security tests"
./bin/security_tests > "$OUT/security_tests.csv" 2> "$OUT/security_tests.log" || echo "!! security tests FAILED (see $OUT/security_tests.csv)"

for t in $(seq 1 "$R"); do
  echo "== trial $t/$R: Experiments A+B (primitives, in-process handshakes)"
  ./bin/bench_crypto "${CRYPTO_N:-5000}" > "$OUT/crypto_t$t.csv" 2> "$OUT/crypto_t$t.log"
  echo "== trial $t/$R: Experiments A+B over TCP (loopback and veth link)"
  ./bin/handshake_net "${HS_N:-500}" 127.0.0.1 > "$OUT/handshake_lo_t$t.csv" 2>> "$OUT/handshake_net.log"
  NETNS=/var/run/netns/pqcsub ./bin/handshake_net "${HS_N:-500}" 10.61.0.2 > "$OUT/handshake_veth_t$t.csv" 2>> "$OUT/handshake_net.log"
  echo "== trial $t/$R: Experiment C (per-frame protection cost)"
  ./bin/bench_mac veth0 "${MAC_N:-20000}" "${SIG_N:-2000}" > "$OUT/frame_t$t.csv" 2> "$OUT/frame_t$t.log"
done

N=${E2E_N:-5000}
run_e2e() { # tag if_pub if_sub mode ds n period _ [VAR=value...]   (PREFIX="chrt -f 80" for real-time priority)
  local tag=$1; shift
  local a=("$@")
  env "${a[@]:7}" FRAME_LOG="$OUT/frames/$tag.csv" ${PREFIX:-} ./bin/goose_e2e "${a[@]:0:6}" > "$OUT/e2e_$tag.csv" 2> "$OUT/e2e_$tag.log" || true
  grep SUMMARY "$OUT/e2e_$tag.log" | sed 's/^SUMMARY //' > "$OUT/e2e_$tag.json"
}
for t in $(seq 1 "$R"); do
  echo "== trial $t/$R: Experiment D (end-to-end GOOSE over veth, 1 ms period, attacks every 100 frames)"
  for ds in 0 1 2; do
    for mode in 0 1 2 3 4; do
      run_e2e "m${mode}_d${ds}_t$t" veth0 veth1 $mode $ds "$N" 1000 _ ATTACK_EVERY=100
    done
  done
done
echo "== Experiment D variants"
run_e2e "m1_d0_classic" veth0 veth1 1 0 "$N" 1000 _ ATTACK_EVERY=100 HANDSHAKE=classic
run_e2e "m2_d0_classic" veth0 veth1 2 0 "$N" 1000 _ ATTACK_EVERY=100 HANDSHAKE=classic
run_e2e "m5_d0_mtu1500" veth0 veth1 5 0 500 2000 _ ATTACK_EVERY=100
run_e2e "m5_d0_jumbo"   veth4 veth5 5 0 2000 2000 _ ATTACK_EVERY=100
run_e2e "m5_d2_jumbo"   veth4 veth5 5 2 2000 2000 _ ATTACK_EVERY=100
for mode in 0 1 2; do   # throughput: back-to-back frames, no pacing
  run_e2e "m${mode}_d0_maxrate" veth0 veth1 $mode 0 50000 0 _
done
echo "== Experiment D under CPU load (3 busy processes on the other cores)"
for i in 1 2 3; do (timeout 60 sh -c 'while :; do :; done' &) ; done
sleep 1
run_e2e "m1_d0_load" veth0 veth1 1 0 "$N" 1000 _ ATTACK_EVERY=100
run_e2e "m2_d0_load" veth0 veth1 2 0 "$N" 1000 _ ATTACK_EVERY=100
pkill -f "while :; do :; done" || true
sleep 1

echo "== Experiment D with SCHED_FIFO priority 80 for publisher/subscriber threads (mitigation for OS-induced tail latency)"
for t in $(seq 1 "$R"); do
  for mode in 1 2; do PREFIX="chrt -f 80" run_e2e "m${mode}_d0_rt_t$t" veth0 veth1 $mode 0 "$N" 1000 _ ATTACK_EVERY=100; done
done
for i in 1 2 3; do (timeout 120 sh -c 'while :; do :; done' &) ; done
sleep 1
for t in $(seq 1 "$R"); do
  for mode in 1 2; do PREFIX="chrt -f 80" run_e2e "m${mode}_d0_loadrt_t$t" veth0 veth1 $mode 0 "$N" 1000 _ ATTACK_EVERY=100; done
done
pkill -f "while :; do :; done" || true

echo "== aggregating"
python3 scripts/aggregate.py
echo "done: results/results.json"
