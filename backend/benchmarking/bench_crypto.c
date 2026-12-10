/* Benchmarks key establishment and signature primitives, and full authenticated handshakes,
 * classical (OpenSSL) vs post-quantum (liboqs). Writes CSV to stdout. */
#include "common.h"
#include "crypto.h"
#include "handshake.h"

#include <oqs/oqs.h>
#include <openssl/opensslv.h>

static int N = 5000;
static const int WARMUP = 200;

static void bench_kex(const kex_alg_t* k)
{
    uint64_t *tg = malloc(N * 8), *te = malloc(N * 8), *td = malloc(N * 8);
    uint8_t *pk = malloc(k->pk_len), *ct = malloc(k->ct_len), ss1[64], ss2[64];
    for (int i = -WARMUP; i < N; i++) {
        uint64_t t0 = now_ns();
        void* sk = k->keygen(k, pk);
        uint64_t t1 = now_ns();
        if (!k->encaps(k, pk, ct, ss1)) DIE("encaps");
        uint64_t t2 = now_ns();
        if (!k->decaps(k, sk, ct, ss2)) DIE("decaps");
        uint64_t t3 = now_ns();
        if (memcmp(ss1, ss2, k->ss_len)) DIE("%s: shared secrets differ", k->name);
        k->free_sk(sk);
        if (i >= 0) { tg[i] = t1 - t0; te[i] = t2 - t1; td[i] = t3 - t2; }
    }
    char n[96];
    snprintf(n, sizeof n, "%s keygen", k->name);  print_stats_row(stdout, "kex", n, (long) k->pk_len, compute_stats(tg, N));
    snprintf(n, sizeof n, "%s encaps", k->name);  print_stats_row(stdout, "kex", n, (long) k->ct_len, compute_stats(te, N));
    snprintf(n, sizeof n, "%s decaps", k->name);  print_stats_row(stdout, "kex", n, (long) k->ss_len, compute_stats(td, N));
    free(tg); free(te); free(td); free(pk); free(ct);
}

static void bench_sig(const sig_alg_t* s)
{
    int n = N;
    uint64_t *tg = malloc(n * 8), *ts = malloc(n * 8), *tv = malloc(n * 8);
    uint8_t *pk = malloc(s->pk_len), *sig = malloc(s->max_sig_len), msg[32];
    size_t siglen = 0, maxsl = 0;
    for (int i = -WARMUP; i < n; i++) {
        rand_bytes(msg, 32);
        uint64_t t0 = now_ns();
        void* sk = s->keygen(s, pk);
        uint64_t t1 = now_ns();
        void* pub = s->load_pub(s, pk);
        uint64_t t2 = now_ns();
        if (!s->sign(s, sk, msg, 32, sig, &siglen)) DIE("sign");
        uint64_t t3 = now_ns();
        if (!s->verify(s, pub, msg, 32, sig, siglen)) DIE("%s: verify failed", s->name);
        uint64_t t4 = now_ns();
        msg[0] ^= 1;
        if (s->verify(s, pub, msg, 32, sig, siglen)) DIE("%s: forged message verified", s->name);
        s->free_key(sk); s->free_key(pub);
        if (siglen > maxsl) maxsl = siglen;
        if (i >= 0) { tg[i] = t1 - t0; ts[i] = t3 - t2; tv[i] = t4 - t3; }
    }
    char nm[96];
    snprintf(nm, sizeof nm, "%s keygen", s->name); print_stats_row(stdout, "sig", nm, (long) s->pk_len, compute_stats(tg, n));
    snprintf(nm, sizeof nm, "%s sign", s->name);   print_stats_row(stdout, "sig", nm, (long) maxsl, compute_stats(ts, n));
    snprintf(nm, sizeof nm, "%s verify", s->name); print_stats_row(stdout, "sig", nm, (long) maxsl, compute_stats(tv, n));
    free(tg); free(ts); free(tv); free(pk); free(sig);
}

static void bench_handshake(int kid, int sid, const char* label)
{
    const kex_alg_t* k = kex_get(kid);
    const sig_alg_t* s = sig_get(sid);
    hs_identity_t A, B;
    handshake_identity_new(s, &A);
    handshake_identity_new(s, &B);
    uint64_t *tt = malloc(N * 8), *ta = malloc(N * 8), *tb = malloc(N * 8), *tk = malloc(N * 8), *tsg = malloc(N * 8);
    hs_result_t r;
    for (int i = -WARMUP; i < N; i++) {
        if (!handshake_run(k, &A, &B, &r)) DIE("handshake %s failed", label);
        if (i >= 0) { tt[i] = r.a_ns + r.b_ns; ta[i] = r.a_ns; tb[i] = r.b_ns; tk[i] = r.kex_ns; tsg[i] = r.sig_ns; }
    }
    long bytes = (long) (r.m1 + r.m2 + r.m3);
    char nm[160];
    snprintf(nm, sizeof nm, "%s total", label);      print_stats_row(stdout, "handshake", nm, bytes, compute_stats(tt, N));
    snprintf(nm, sizeof nm, "%s initiator", label);  print_stats_row(stdout, "handshake", nm, (long) (r.m1 + r.m3), compute_stats(ta, N));
    snprintf(nm, sizeof nm, "%s responder", label);  print_stats_row(stdout, "handshake", nm, (long) r.m2, compute_stats(tb, N));
    snprintf(nm, sizeof nm, "%s kex-part", label);   print_stats_row(stdout, "handshake", nm, bytes, compute_stats(tk, N));
    snprintf(nm, sizeof nm, "%s sig-part", label);   print_stats_row(stdout, "handshake", nm, bytes, compute_stats(tsg, N));
    fprintf(stderr, "# handshake %-40s m1=%zu m2=%zu m3=%zu total=%ld bytes\n", label, r.m1, r.m2, r.m3, bytes);
    handshake_identity_free(&A);
    handshake_identity_free(&B);
    free(tt); free(ta); free(tb); free(tk); free(tsg);
}

int main(int argc, char** argv)
{
    if (argc > 1) N = atoi(argv[1]);
    crypto_init();
    fprintf(stderr, "# liboqs %s, %s, N=%d\n", OQS_version(), OPENSSL_VERSION_TEXT, N);
    print_stats_header(stdout);
    for (int i = 0; i < KEX_COUNT; i++) bench_kex(kex_get(i));
    for (int i = 0; i < SIG_COUNT; i++) bench_sig(sig_get(i));
    bench_handshake(KEX_X25519, SIG_ED25519, "Classical X25519 + Ed25519");
    bench_handshake(KEX_P256, SIG_ECDSA_P256, "Classical ECDH-P256 + ECDSA-P256");
    bench_handshake(KEX_MLKEM768, SIG_MLDSA65, "PQC ML-KEM-768 + ML-DSA-65");
    bench_handshake(KEX_HYBRID_X25519_MLKEM768, SIG_HYBRID_ED25519_MLDSA65, "Hybrid X25519+ML-KEM-768 + Ed25519+ML-DSA-65");
    return 0;
}
