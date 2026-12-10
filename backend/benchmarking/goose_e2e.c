/* Experiment D/E: end-to-end GOOSE over a real Ethernet link (a veth pair in our runs).
 *   publisher thread : libiec61850 encode -> append tag -> raw Ethernet send on IF_PUB
 *   subscriber thread: raw Ethernet receive on IF_SUB -> verify tag + replay check + strip -> libiec61850 parse
 *                      -> listener callback
 * The session key is first established with an authenticated handshake (PQC: ML-KEM-768 + ML-DSA-65 by default,
 * HANDSHAKE=classic for ECDH-P256 + ECDSA-P256).
 * Latency = listener callback time - time the application handed the data set to the publisher: the
 * IEC 61850-5 transfer time that must stay under 3 ms for type 1A (trip) messages. Both ends run on one host
 * and use the same CLOCK_MONOTONIC, so no clock synchronisation error enters the measurement.
 *
 * usage: goose_e2e IF_PUB IF_SUB MODE DATASET N PERIOD_US
 *   MODE: 0 none, 1 HMAC-SHA256-128, 2 AES-128-GMAC, 3 Ed25519, 4 ECDSA-P256, 5 ML-DSA-65 (needs MTU > 1500)
 *   DATASET: 0 trip, 1 medium, 2 large;  PERIOD_US 0 = back-to-back (throughput test)
 * env: ATTACK_EVERY=k   every k frames an on-path attacker injects a replayed, a tampered, a wrong-session
 *                       and an unauthenticated frame (Experiment E over the wire)
 *      FRAME_LOG=path   per-frame CSV;  BUSY_POLL=1 spin on the socket instead of poll()
 * stdout: stats CSV; stderr: "SUMMARY {json}" */
#define _GNU_SOURCE
#include "common.h"
#include "crypto.h"
#include "goose_util.h"
#include "handshake.h"
#include "secure_goose.h"

#include <hal_ethernet.h>
#include <openssl/crypto.h>
#include <oqs/oqs.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <sys/resource.h>
#include <unistd.h>

static const char *if_pub, *if_sub;
static int mode, ds, N, period_us, attack_every, busy_poll;
static goose_sec_t *sec_pub, *sec_sub, *sec_attacker;
static uint64_t *t_app, *t_sent, *t_rx, *t_done;
static atomic_int ready, pub_done;
static int frame_len, received, dup_or_unknown;
static int rejected[SECERR_COUNT_];          /* by -code */
static int injected[4];                      /* replay, tamper, wrong session, unauthenticated */
static uint64_t cur_rx;
static struct rusage ru_pub, ru_sub;
static uint64_t pub_wall_ns, sub_wall_ns;

static void pin(int cpu)
{
    cpu_set_t s;
    CPU_ZERO(&s);
    CPU_SET(cpu, &s);
    pthread_setaffinity_np(pthread_self(), sizeof s, &s);
}

static void on_goose(GooseSubscriber sub, void* p)
{
    (void) p;
    uint64_t t = now_ns();
    uint32_t sq = GooseSubscriber_getSqNum(sub); /* libiec61850 sends the pre-increment sqNum: frame i has sqNum i */
    if ((int) sq >= N || t_done[sq]) { dup_or_unknown++; return; }
    t_rx[sq] = cur_rx;
    t_done[sq] = t;
    received++;
}

static void* subscriber(void* arg)
{
    (void) arg;
    pin(2);
    EthernetSocket s = Ethernet_createSocket(if_sub, NULL);
    if (!s) DIE("cannot open %s (needs root / CAP_NET_RAW)", if_sub);
    Ethernet_setProtocolFilter(s, 0x88b8);
    uint8_t buf[16384];
    Ethernet_receivePacket(s, buf, sizeof buf); /* binds the socket to the interface */
    EthernetHandleSet hs = EthernetHandleSet_new();
    EthernetHandleSet_addSocket(hs, s);

    GooseReceiver rcv = GooseReceiver_create();
    GooseSubscriber sub = GooseSubscriber_create(GOCB_REF, NULL);
    GooseSubscriber_setAppId(sub, GOOSE_APPID);
    GooseSubscriber_setListener(sub, on_goose, NULL);
    GooseReceiver_addSubscriber(rcv, sub);

    atomic_store(&ready, 1);
    uint64_t idle_since = 0, t0 = now_ns();
    for (;;) {
        int len, got = 0;
        if (busy_poll || EthernetHandleSet_waitReady(hs, 50) > 0) {
            while ((len = Ethernet_receivePacket(s, buf, sizeof buf)) > 0) {
                got = 1;
                cur_rx = now_ns();
                int pl = goose_unprotect(sec_sub, buf, len);
                if (pl < 0) { rejected[-pl]++; continue; }
                GooseReceiver_handleMessage(rcv, buf, pl);
            }
        }
        if (got) idle_since = 0;
        else if (atomic_load(&pub_done)) {
            if (!idle_since) idle_since = now_ns();
            else if (now_ns() - idle_since > 300000000ull) break;
        }
    }
    sub_wall_ns = now_ns() - t0;
    getrusage(RUSAGE_THREAD, &ru_sub);
    GooseReceiver_destroy(rcv);
    EthernetHandleSet_destroy(hs);
    Ethernet_destroySocket(s);
    return NULL;
}

static void inject_attacks(EthernetSocket s, GoosePublisher apub, LinkedList data, const uint8_t* last, int last_len)
{
    uint8_t f[16384];
    /* 1. replay: re-send the last legitimate frame unchanged */
    Ethernet_sendPacket(s, (uint8_t*) last, last_len);
    injected[0]++;
    /* 2. tamper: flip a bit in the APDU (e.g. trip=false -> true) of a captured frame */
    memcpy(f, last, last_len);
    f[last_len - (sec_pub->mac ? 28 : 12 + (int) sec_pub->sig->max_sig_len) - 3] ^= 0x01;
    Ethernet_sendPacket(s, f, last_len);
    injected[1]++;
    /* 3. wrong session: a correctly formed frame protected with a key from another session */
    int l = GoosePublisher_encode(apub, data, f, sizeof f);
    l = goose_protect(sec_attacker, f, l, sizeof f);
    Ethernet_sendPacket(s, f, l);
    injected[2]++;
    /* 4. unauthenticated: a plain GOOSE frame without a security trailer */
    l = GoosePublisher_encode(apub, data, f, sizeof f);
    Ethernet_sendPacket(s, f, l);
    injected[3]++;
}

static void* publisher(void* arg)
{
    (void) arg;
    pin(1);
    GoosePublisher pub = pub_create(if_pub);   /* used for encoding only */
    GoosePublisher apub = pub_create(if_pub);  /* the attacker's own encoder */
    uint8_t dst[6] = {0x01, 0x0c, 0xcd, 0x01, 0x00, 0x01};
    EthernetSocket s = Ethernet_createSocket(if_pub, dst);
    if (!pub || !apub || !s) DIE("cannot open %s (needs root / CAP_NET_RAW)", if_pub);
    GoosePublisher_setStNum(apub, 7777);
    LinkedList data = ds_build(ds);
    uint8_t frame[16384];
    while (!atomic_load(&ready)) usleep(1000);
    usleep(100000);

    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    uint64_t t_start = now_ns();
    for (int i = 0; i < N; i++) {
        if (period_us > 0) {
            /* sleep (not spin) to the next period, so the kernel runs the network softirq as on a real IED */
            next.tv_nsec += (long) period_us * 1000;
            while (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        }
        uint64_t t0 = now_ns();
        MmsValue_setBoolean(LinkedList_getData(LinkedList_get(data, 0)), i & 1);
        int len = GoosePublisher_encode(pub, data, frame, sizeof frame);
        len = goose_protect(sec_pub, frame, len, sizeof frame);
        if (len < 0) DIE("protect failed");
        uint64_t t1 = now_ns();
        Ethernet_sendPacket(s, frame, len);
        t_app[i] = t0;
        t_sent[i] = t1;
        frame_len = len;
        if (attack_every && mode != SEC_NONE && i % attack_every == attack_every - 1)
            inject_attacks(s, apub, data, frame, len);
    }
    pub_wall_ns = now_ns() - t_start;
    getrusage(RUSAGE_THREAD, &ru_pub);
    atomic_store(&pub_done, 1);
    ds_free(data);
    Ethernet_destroySocket(s);
    GoosePublisher_destroy(apub);
    GoosePublisher_destroy(pub);
    return NULL;
}

static double cpu_us(struct rusage* r)
{
    return r->ru_utime.tv_sec * 1e6 + r->ru_utime.tv_usec + r->ru_stime.tv_sec * 1e6 + r->ru_stime.tv_usec;
}

int main(int argc, char** argv)
{
    if (argc > 1 && !strcmp(argv[1], "--version")) {
        printf("goose_e2e built %s %s, hkdf=rfc5869-hmac, OpenSSL runtime: %s, liboqs %s\n", __DATE__, __TIME__,
               OpenSSL_version(OPENSSL_VERSION), OQS_version());
        return 0;
    }
    if (argc < 7) DIE("usage: %s IF_PUB IF_SUB MODE DATASET N PERIOD_US", argv[0]);
    if_pub = argv[1]; if_sub = argv[2];
    mode = atoi(argv[3]); ds = atoi(argv[4]); N = atoi(argv[5]); period_us = atoi(argv[6]);
    busy_poll = getenv("BUSY_POLL") && atoi(getenv("BUSY_POLL"));
    attack_every = getenv("ATTACK_EVERY") ? atoi(getenv("ATTACK_EVERY")) : 0;
    const char* hs_env = getenv("HANDSHAKE");
    int classic = hs_env && !strcmp(hs_env, "classic");
    crypto_init();

    /* 1. control plane: establish the session key with an authenticated handshake */
    const sig_alg_t* sg = sig_get(classic ? SIG_ECDSA_P256 : SIG_MLDSA65);
    const kex_alg_t* kx = kex_get(classic ? KEX_P256 : KEX_MLKEM768);
    hs_identity_t A, B;
    hs_result_t r;
    handshake_identity_new(sg, &A);
    handshake_identity_new(sg, &B);
    if (!handshake_run(kx, &A, &B, &r)) DIE("handshake failed");
    uint8_t other[32];
    rand_bytes(other, 32);

    /* 2. data plane: publisher and subscriber contexts from the same session key; attacker from another */
    sec_pub = sec_new(mode, r.key);
    sec_sub = sec_new(mode, r.key);
    sec_share_sig_key(sec_pub, sec_sub);
    sec_attacker = sec_new(mode, other);
    sec_attacker->key_id = 2; /* frames from a different (or stale) session carry a different key id */

    t_app = calloc(N, 8); t_sent = calloc(N, 8); t_rx = calloc(N, 8); t_done = calloc(N, 8);
    pthread_t tp, ts;
    pthread_create(&ts, NULL, subscriber, NULL);
    pthread_create(&tp, NULL, publisher, NULL);
    pthread_join(tp, NULL);
    pthread_join(ts, NULL);

    uint64_t *tot = malloc(N * 8), *pubp = malloc(N * 8), *wire = malloc(N * 8), *subp = malloc(N * 8);
    int n = 0, over3ms = 0;
    uint64_t first = 0, last = 0;
    double max_total = 0;
    FILE* fl = getenv("FRAME_LOG") ? fopen(getenv("FRAME_LOG"), "w") : NULL;
    if (fl) fprintf(fl, "seq,total_us,publisher_us,network_us,subscriber_us,deadline_met\n");
    for (int i = 0; i < N; i++) {
        if (!t_done[i]) { if (fl) fprintf(fl, "%d,,,,,lost\n", i); continue; }
        tot[n] = t_done[i] - t_app[i];
        pubp[n] = t_sent[i] - t_app[i];
        wire[n] = t_rx[i] - t_sent[i];
        subp[n] = t_done[i] - t_rx[i];
        if (tot[n] > 3000000) over3ms++;
        if (tot[n] / 1e3 > max_total) max_total = tot[n] / 1e3;
        if (fl) fprintf(fl, "%d,%.3f,%.3f,%.3f,%.3f,%d\n", i, tot[n] / 1e3, pubp[n] / 1e3, wire[n] / 1e3, subp[n] / 1e3, tot[n] <= 3000000);
        if (!first) first = t_app[i];
        last = t_done[i];
        n++;
    }
    if (fl) fclose(fl);
    /* jitter: RFC 3550-style mean absolute deviation of consecutive transfer times */
    double jit = 0;
    for (int i = 1; i < n; i++) jit += fabs((double) tot[i] - (double) tot[i - 1]) / 1e3;
    jit = n > 1 ? jit / (n - 1) : 0;

    char nm[160];
    const char* m = sec_name(mode);
    print_stats_header(stdout);
    stats_t st = compute_stats(tot, n);
    snprintf(nm, sizeof nm, "%s|%s|total", ds_names[ds], m);      print_stats_row(stdout, "e2e", nm, frame_len, st);
    snprintf(nm, sizeof nm, "%s|%s|publisher", ds_names[ds], m);  print_stats_row(stdout, "e2e", nm, frame_len, compute_stats(pubp, n));
    snprintf(nm, sizeof nm, "%s|%s|network", ds_names[ds], m);    print_stats_row(stdout, "e2e", nm, frame_len, compute_stats(wire, n));
    snprintf(nm, sizeof nm, "%s|%s|subscriber", ds_names[ds], m); print_stats_row(stdout, "e2e", nm, frame_len, compute_stats(subp, n));

    struct rusage self;
    getrusage(RUSAGE_SELF, &self);
    double secs = (last - first) / 1e9;
    fprintf(stderr,
            "SUMMARY {\"mode\":\"%s\",\"dataset\":\"%s\",\"handshake\":\"%s\",\"handshake_cpu_us\":%.1f,"
            "\"handshake_bytes\":%zu,\"frame_bytes\":%d,\"period_us\":%d,\"sent\":%d,\"received\":%d,\"lost\":%d,"
            "\"deadline_ms\":3,\"deadline_misses\":%d,\"compliance_pct\":%.4f,\"max_us\":%.1f,\"p95_us\":%.1f,"
            "\"p99_us\":%.1f,\"median_us\":%.1f,\"mean_us\":%.1f,\"min_us\":%.1f,\"stddev_us\":%.1f,\"jitter_us\":%.2f,"
            "\"throughput_fps\":%.1f,\"pub_cpu_us_per_frame\":%.2f,\"sub_cpu_us_per_frame\":%.2f,"
            "\"pub_cpu_util_pct\":%.2f,\"sub_cpu_util_pct\":%.2f,\"max_rss_kb\":%ld,"
            "\"attacks_injected\":{\"replay\":%d,\"tamper\":%d,\"wrong_session\":%d,\"unauthenticated\":%d},"
            "\"rejected\":{\"malformed\":%d,\"bad_tag\":%d,\"replay\":%d,\"wrong_session\":%d},\"duplicates_accepted\":%d}\n",
            m, ds_names[ds], classic ? "ECDH-P256+ECDSA-P256" : "ML-KEM-768+ML-DSA-65", (r.a_ns + r.b_ns) / 1e3,
            r.m1 + r.m2 + r.m3, frame_len, period_us, N, received, N - received, over3ms,
            n ? 100.0 * (n - over3ms) / N : 0.0, max_total, st.p95_us, st.p99_us, st.median_us, st.mean_us,
            st.min_us, st.stddev_us, jit, secs > 0 ? n / secs : 0, cpu_us(&ru_pub) / N, cpu_us(&ru_sub) / (n ? n : 1),
            100.0 * cpu_us(&ru_pub) / (pub_wall_ns / 1e3), 100.0 * cpu_us(&ru_sub) / (sub_wall_ns / 1e3),
            self.ru_maxrss, injected[0], injected[1], injected[2], injected[3], rejected[1], rejected[2], rejected[3],
            rejected[4], dup_or_unknown);
    return received == N ? 0 : 2;
}
