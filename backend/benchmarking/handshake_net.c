/* Experiment A/B over a socket: the same authenticated handshake as handshake.c, but the two parties run in
 * separate threads and exchange the messages over TCP (TCP_NODELAY), so the wall-clock time includes the
 * 1.5 round trips, serialisation and kernel networking, not only the CPU time of the primitives.
 * usage: handshake_net [N] [HOST_IP] (default 500, 127.0.0.1 = loopback)
 * env NETNS=/var/run/netns/NAME: the responder thread joins that network namespace, so with a veth pair whose
 * peer is in NAME the handshake really crosses an Ethernet link (see scripts/setup_net.sh). */
#define _GNU_SOURCE
#include "common.h"
#include "crypto.h"
#include "handshake.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <pthread.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sched.h>
#include <unistd.h>

static int N = 500, PORT = 40061;
static const char* HOST = "127.0.0.1";
static const kex_alg_t* K;
static const sig_alg_t* S;
static hs_identity_t IA, IB;
static uint64_t* t_start;
static uint64_t* t_accept_b;
static uint64_t* t_done_a;
static int failures;

static void wr(int fd, const uint8_t* b, uint32_t n)
{
    uint8_t h[4] = {n >> 24, n >> 16, n >> 8, n};
    struct iovec iov[2] = {{h, 4}, {(void*) b, n}};
    struct msghdr m = {.msg_iov = iov, .msg_iovlen = 2};
    if (sendmsg(fd, &m, 0) != (ssize_t) (n + 4)) DIE("send");
}
static void rd_full(int fd, uint8_t* b, size_t n)
{
    size_t got = 0;
    while (got < n) { ssize_t r = recv(fd, b + got, n - got, 0); if (r <= 0) DIE("recv"); got += r; }
}
static uint32_t rd(int fd, uint8_t* b)
{
    uint8_t h[4];
    rd_full(fd, h, 4);
    uint32_t n = (uint32_t) h[0] << 24 | h[1] << 16 | h[2] << 8 | h[3];
    rd_full(fd, b, n);
    return n;
}
static void th(const uint8_t* a, size_t la, const uint8_t* b, size_t lb, int who, uint8_t out[32])
{
    EVP_MD_CTX* c = EVP_MD_CTX_new();
    unsigned int l = 32;
    uint8_t w = (uint8_t) who;
    EVP_DigestInit_ex(c, EVP_sha256(), NULL);
    EVP_DigestUpdate(c, a, la);
    EVP_DigestUpdate(c, b, lb);
    if (who) EVP_DigestUpdate(c, &w, 1);
    EVP_DigestFinal_ex(c, out, &l);
    EVP_MD_CTX_free(c);
}
static void fin(const uint8_t k[32], const uint8_t h[32], uint8_t out[32])
{
    uint8_t m[40];
    unsigned int l = 32;
    memcpy(m, "finished", 8);
    memcpy(m + 8, h, 32);
    HMAC(EVP_sha256(), k, 32, m, 40, out, &l);
}

static void* responder(void* arg)
{
    int ls = (int) (intptr_t) arg;
    uint8_t m1[8192], m2[16384], m3[16384], ss[64], h[32], k[32], f[32];
    for (int i = 0; i < N; i++) {
        int fd = accept(ls, NULL, NULL);
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        size_t l1 = rd(fd, m1);
        size_t l2 = K->ct_len + 32;
        K->encaps(K, m1, m2, ss);
        rand_bytes(m2 + K->ct_len, 32);
        size_t sl;
        th(m1, l1, m2, l2, 'B', h);
        S->sign(S, IB.sk, h, 32, m2 + l2, &sl);
        wr(fd, m2, (uint32_t) (l2 + sl));
        th(m1, l1, m2, l2, 0, h);
        hkdf_sha256(ss, K->ss_len, h, 32, "IEC61850 GOOSE group key", k, 32);
        size_t l3 = rd(fd, m3);
        uint8_t ha[32];
        th(m1, l1, m2, l2, 'A', ha);
        int ok = S->verify(S, IA.pub, ha, 32, m3, l3 - 32);
        fin(k, h, f);
        ok &= CRYPTO_memcmp(f, m3 + l3 - 32, 32) == 0;
        t_accept_b[i] = now_ns();
        if (!ok) failures++;
        close(fd);
    }
    return NULL;
}

int main(int argc, char** argv)
{
    if (argc > 1) N = atoi(argv[1]);
    if (argc > 2) HOST = argv[2];
    crypto_init();
    struct { int k, s; const char* label; } cfg[] = {
        {KEX_P256, SIG_ECDSA_P256, "Classical ECDH-P256 + ECDSA-P256"},
        {KEX_X25519, SIG_ED25519, "Classical X25519 + Ed25519"},
        {KEX_MLKEM768, SIG_MLDSA65, "PQC ML-KEM-768 + ML-DSA-65"},
        {KEX_HYBRID_X25519_MLKEM768, SIG_HYBRID_ED25519_MLDSA65, "Hybrid X25519+ML-KEM-768 + Ed25519+ML-DSA-65"},
    };
    print_stats_header(stdout);
    for (size_t c = 0; c < sizeof cfg / sizeof cfg[0]; c++) {
        K = kex_get(cfg[c].k);
        S = sig_get(cfg[c].s);
        handshake_identity_new(S, &IA);
        handshake_identity_new(S, &IB);
        t_start = calloc(N, 8); t_accept_b = calloc(N, 8); t_done_a = calloc(N, 8);
        failures = 0;

        int one = 1, origns = -1;
        if (getenv("NETNS")) {
            /* create the listening socket inside the responder's namespace, then switch back */
            origns = open("/proc/self/ns/net", O_RDONLY);
            int ns = open(getenv("NETNS"), O_RDONLY);
            if (ns < 0 || setns(ns, CLONE_NEWNET)) DIE("setns %s", getenv("NETNS"));
            close(ns);
        }
        int ls = socket(AF_INET, SOCK_STREAM, 0);
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORT + c)};
        inet_pton(AF_INET, HOST, &a.sin_addr);
        if (bind(ls, (void*) &a, sizeof a) || listen(ls, 16)) DIE("bind/listen");
        if (origns >= 0) { if (setns(origns, CLONE_NEWNET)) DIE("setns back"); close(origns); }
        pthread_t t;
        pthread_create(&t, NULL, responder, (void*) (intptr_t) ls);

        uint8_t m1[8192], m2[16384], m3[16384], ss[64], h[32], k[32];
        size_t bytes = 0;
        for (int i = 0; i < N; i++) {
            int fd = socket(AF_INET, SOCK_STREAM, 0);
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            if (connect(fd, (void*) &a, sizeof a)) DIE("connect");
            t_start[i] = now_ns(); /* TCP connection set-up excluded: it would be a long-lived link in a substation */
            size_t l1 = K->pk_len + 32;
            void* esk = K->keygen(K, m1);
            rand_bytes(m1 + K->pk_len, 32);
            wr(fd, m1, (uint32_t) l1);
            size_t lm2 = rd(fd, m2), l2 = K->ct_len + 32;
            th(m1, l1, m2, l2, 'B', h);
            if (!S->verify(S, IB.pub, h, 32, m2 + l2, lm2 - l2)) failures++;
            K->decaps(K, esk, m2, ss);
            K->free_sk(esk);
            th(m1, l1, m2, l2, 'A', h);
            size_t sl;
            S->sign(S, IA.sk, h, 32, m3, &sl);
            th(m1, l1, m2, l2, 0, h);
            hkdf_sha256(ss, K->ss_len, h, 32, "IEC61850 GOOSE group key", k, 32);
            fin(k, h, m3 + sl);
            wr(fd, m3, (uint32_t) (sl + 32));
            t_done_a[i] = now_ns();
            bytes = l1 + lm2 + sl + 32 + 12;
            char z;
            recv(fd, &z, 1, 0); /* wait for the responder to close: it has accepted */
            close(fd);
        }
        pthread_join(t, NULL);
        close(ls);
        uint64_t* d = malloc(N * 8);
        for (int i = 0; i < N; i++) d[i] = t_accept_b[i] - t_start[i];
        char nm[160];
        snprintf(nm, sizeof nm, "%s|TCP %s|until both sides hold the verified key", cfg[c].label, HOST);
        print_stats_row(stdout, "handshake-net", nm, (long) bytes, compute_stats(d, N));
        fprintf(stderr, "# %-48s %zu bytes incl. 4-byte length headers, failures=%d\n", cfg[c].label, bytes, failures);
        free(d); free(t_start); free(t_accept_b); free(t_done_a);
        handshake_identity_free(&IA);
        handshake_identity_free(&IB);
        if (failures) return 1;
    }
    return 0;
}
