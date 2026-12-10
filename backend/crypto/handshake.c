#include "handshake.h"
#include "common.h"

#include <openssl/crypto.h>
#include <openssl/hmac.h>
#include <openssl/evp.h>

#define NONCE 32
int handshake_fault;

static void finished(const uint8_t k[32], const uint8_t th[32], uint8_t out[32])
{
    uint8_t m[8 + 32];
    unsigned int l = 32;
    memcpy(m, "finished", 8);
    memcpy(m + 8, th, 32);
    HMAC(EVP_sha256(), k, 32, m, sizeof m, out, &l);
}

int handshake_identity_new(const sig_alg_t* sig, hs_identity_t* id)
{
    uint8_t* pk = malloc(sig->pk_len);
    id->sig = sig;
    id->sk = sig->keygen(sig, pk);
    id->pub = sig->load_pub(sig, pk);
    free(pk);
    return id->sk && id->pub;
}

void handshake_identity_free(hs_identity_t* id)
{
    id->sig->free_key(id->sk);
    id->sig->free_key(id->pub);
}

static void th(const uint8_t* m1, size_t l1, const uint8_t* m2, size_t l2, const char* who, uint8_t out[32])
{
    uint8_t* buf = malloc(l1 + l2 + 1);
    memcpy(buf, m1, l1);
    memcpy(buf + l1, m2, l2);
    size_t n = l1 + l2;
    if (who) buf[n++] = (uint8_t) who[0];
    sha256(buf, n, out);
    free(buf);
}

int handshake_run(const kex_alg_t* kex, hs_identity_t* A, hs_identity_t* B, hs_result_t* r)
{
    const sig_alg_t* sig = A->sig;
    size_t l1 = kex->pk_len + NONCE, l2 = kex->ct_len + NONCE;
    uint8_t* m1 = malloc(l1);
    uint8_t* m2 = malloc(l2);
    uint8_t* sigB = malloc(sig->max_sig_len);
    uint8_t* sigA = malloc(sig->max_sig_len);
    uint8_t ssA[64], ssB[64], h[32], kA[32], kB[32], finA[32], finB[32];
    size_t sigBlen, sigAlen;
    int ok = 1;
    uint64_t t, kex_ns = 0, sig_ns = 0, a_ns = 0, b_ns = 0, d;

    /* ---- A: message 1 ---- */
    t = now_ns();
    void* esk = kex->keygen(kex, m1);
    rand_bytes(m1 + kex->pk_len, NONCE);
    d = now_ns() - t; a_ns += d; kex_ns += d;

    /* ---- B: message 2 ---- */
    t = now_ns();
    ok &= kex->encaps(kex, m1, m2, ssB);
    rand_bytes(m2 + kex->ct_len, NONCE);
    d = now_ns() - t; b_ns += d; kex_ns += d;

    t = now_ns();
    th(m1, l1, m2, l2, "B", h);
    if (handshake_fault == 3) {
        /* impostor: a valid signature, but by a key that was never provisioned for B */
        hs_identity_t X;
        handshake_identity_new(sig, &X);
        ok &= sig->sign(sig, X.sk, h, 32, sigB, &sigBlen);
        handshake_identity_free(&X);
    } else {
        ok &= sig->sign(sig, B->sk, h, 32, sigB, &sigBlen);
    }
    d = now_ns() - t; b_ns += d; sig_ns += d;
    if (handshake_fault == 1) sigB[sigBlen / 2] ^= 0x01;
    if (handshake_fault == 2) m2[kex->ct_len / 2] ^= 0x01; /* after B signed: an on-path modification */

    t = now_ns();
    th(m1, l1, m2, l2, NULL, h);
    ok &= hkdf_sha256(ssB, kex->ss_len, h, 32, "IEC61850 GOOSE group key", kB, 32);
    b_ns += now_ns() - t;

    /* ---- A: verify B, decaps, message 3 ---- */
    t = now_ns();
    th(m1, l1, m2, l2, "B", h);
    int vB = sig->verify(sig, B->pub, h, 32, sigB, sigBlen);
    ok &= vB;
    d = now_ns() - t; a_ns += d; sig_ns += d;

    t = now_ns();
    ok &= kex->decaps(kex, esk, m2, ssA);
    d = now_ns() - t; a_ns += d; kex_ns += d;

    t = now_ns();
    th(m1, l1, m2, l2, "A", h);
    ok &= sig->sign(sig, A->sk, h, 32, sigA, &sigAlen);
    d = now_ns() - t; a_ns += d; sig_ns += d;

    t = now_ns();
    th(m1, l1, m2, l2, NULL, h);
    ok &= hkdf_sha256(ssA, kex->ss_len, h, 32, "IEC61850 GOOSE group key", kA, 32);
    finished(kA, h, finA);
    a_ns += now_ns() - t;
    if (handshake_fault == 4) sigA[sigAlen / 2] ^= 0x01;

    /* ---- B: verify A ---- */
    t = now_ns();
    th(m1, l1, m2, l2, "A", h);
    ok &= sig->verify(sig, A->pub, h, 32, sigA, sigAlen);
    d = now_ns() - t; b_ns += d; sig_ns += d;

    /* B: key confirmation */
    t = now_ns();
    th(m1, l1, m2, l2, NULL, h);
    finished(kB, h, finB);
    ok &= CRYPTO_memcmp(finA, finB, 32) == 0;
    b_ns += now_ns() - t;

    r->a_ns = a_ns; r->b_ns = b_ns; r->kex_ns = kex_ns; r->sig_ns = sig_ns;
    r->m1 = l1; r->m2 = l2 + sigBlen; r->m3 = sigAlen + 32;
    memcpy(r->key, kA, 32);

    kex->free_sk(esk);
    free(m1); free(m2); free(sigA); free(sigB);
    return ok;
}
