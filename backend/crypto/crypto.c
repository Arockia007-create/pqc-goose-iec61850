#include "crypto.h"
#include "common.h"

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <oqs/oqs.h>

/* ======================= helpers ======================= */

void rand_bytes(uint8_t* b, size_t n)
{
    if (RAND_bytes(b, (int) n) != 1) DIE("RAND_bytes failed");
}

void sha256(const uint8_t* m, size_t len, uint8_t out[32])
{
    unsigned int l = 32;
    if (!EVP_Digest(m, len, out, &l, EVP_sha256(), NULL)) DIE("sha256 failed");
}

/* HKDF-SHA256 (RFC 5869) built directly on HMAC, so it behaves the same on every OpenSSL 3.x.
 * (OpenSSL 3.5, e.g. Ubuntu 26.04, rejects an empty salt through the EVP_PKEY HKDF interface; RFC 5869
 * defines an absent salt as HashLen zero bytes, which is what we use here.) */
int hkdf_sha256(const uint8_t* ikm, size_t ikmlen, const uint8_t* salt, size_t saltlen,
                const char* info, uint8_t* out, size_t outlen)
{
    static const uint8_t zeros[32] = {0};
    uint8_t prk[32], t[32 + 255 + 1];
    unsigned int l = 32;
    size_t infolen = strlen(info), done = 0, tlen = 0;
    if (!salt || saltlen == 0) { salt = zeros; saltlen = sizeof zeros; }
    if (outlen > 255 * 32 || infolen > 255) return 0;
    if (!HMAC(EVP_sha256(), salt, (int) saltlen, ikm, ikmlen, prk, &l)) return 0; /* extract */
    for (uint8_t i = 1; done < outlen; i++) {                                          /* expand */
        uint8_t blk[32];
        memcpy(t + tlen, info, infolen);
        t[tlen + infolen] = i;
        l = 32;
        if (!HMAC(EVP_sha256(), prk, 32, t, tlen + infolen + 1, blk, &l)) return 0;
        size_t n = outlen - done < 32 ? outlen - done : 32;
        memcpy(out + done, blk, n);
        done += n;
        memcpy(t, blk, 32);
        tlen = 32;
    }
    OPENSSL_cleanse(prk, sizeof prk);
    return 1;
}

void crypto_init(void)
{
    OQS_init();
}

/* ======================= ECDH as KEM ======================= */

typedef struct { int nid_x25519; } ecdh_impl_t; /* 1 = X25519, 0 = P-256 */

static EVP_PKEY* ecdh_gen(int x25519)
{
    EVP_PKEY* k = x25519 ? EVP_PKEY_Q_keygen(NULL, NULL, "X25519")
                         : EVP_PKEY_Q_keygen(NULL, NULL, "EC", "P-256");
    if (!k) DIE("ECDH keygen failed");
    return k;
}

static void ecdh_pub(EVP_PKEY* k, int x25519, uint8_t* out)
{
    size_t len = x25519 ? 32 : 65;
    if (x25519) {
        if (EVP_PKEY_get_raw_public_key(k, out, &len) != 1) DIE("get pub");
    } else {
        if (EVP_PKEY_get_octet_string_param(k, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, out, 65, &len) != 1 || len != 65)
            DIE("get EC pub");
    }
}

static EVP_PKEY* ecdh_load_pub(const uint8_t* pk, int x25519)
{
    if (x25519) return EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, pk, 32);
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL);
    EVP_PKEY* k = NULL;
    OSSL_PARAM params[] = {
        OSSL_PARAM_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, "P-256", 0),
        OSSL_PARAM_octet_string(OSSL_PKEY_PARAM_PUB_KEY, (void*) pk, 65),
        OSSL_PARAM_END};
    if (!ctx || EVP_PKEY_fromdata_init(ctx) <= 0 || EVP_PKEY_fromdata(ctx, &k, EVP_PKEY_PUBLIC_KEY, params) <= 0)
        k = NULL; /* not a valid P-256 point: the caller rejects it */
    EVP_PKEY_CTX_free(ctx);
    return k;
}

static int ecdh_derive(EVP_PKEY* priv, EVP_PKEY* peer, uint8_t* ss, size_t sslen)
{
    if (!priv || !peer) return 0;
    EVP_PKEY_CTX* c = EVP_PKEY_CTX_new(priv, NULL);
    size_t l = sslen;
    int ok = c && EVP_PKEY_derive_init(c) > 0 && EVP_PKEY_derive_set_peer(c, peer) > 0 &&
             EVP_PKEY_derive(c, ss, &l) > 0 && l == sslen;
    EVP_PKEY_CTX_free(c);
    return ok;
}

static void* ecdh_keygen(const kex_alg_t* a, uint8_t* pk)
{
    int x = ((ecdh_impl_t*) a->impl)->nid_x25519;
    EVP_PKEY* k = ecdh_gen(x);
    ecdh_pub(k, x, pk);
    return k;
}

static int ecdh_encaps(const kex_alg_t* a, const uint8_t* pk, uint8_t* ct, uint8_t* ss)
{
    int x = ((ecdh_impl_t*) a->impl)->nid_x25519;
    EVP_PKEY* peer = ecdh_load_pub(pk, x);
    EVP_PKEY* eph = ecdh_gen(x);
    ecdh_pub(eph, x, ct);
    int ok = ecdh_derive(eph, peer, ss, a->ss_len);
    EVP_PKEY_free(peer);
    EVP_PKEY_free(eph);
    return ok;
}

static int ecdh_decaps(const kex_alg_t* a, void* sk, const uint8_t* ct, uint8_t* ss)
{
    int x = ((ecdh_impl_t*) a->impl)->nid_x25519;
    EVP_PKEY* peer = ecdh_load_pub(ct, x);
    int ok = ecdh_derive((EVP_PKEY*) sk, peer, ss, a->ss_len);
    EVP_PKEY_free(peer);
    return ok;
}

static void evp_free(void* k) { EVP_PKEY_free((EVP_PKEY*) k); }

/* ======================= ML-KEM via liboqs ======================= */

typedef struct { OQS_KEM* kem; } oqs_kem_impl_t;

static void* oqskem_keygen(const kex_alg_t* a, uint8_t* pk)
{
    OQS_KEM* k = ((oqs_kem_impl_t*) a->impl)->kem;
    uint8_t* sk = malloc(k->length_secret_key);
    if (OQS_KEM_keypair(k, pk, sk) != OQS_SUCCESS) DIE("ML-KEM keypair");
    return sk;
}
static int oqskem_encaps(const kex_alg_t* a, const uint8_t* pk, uint8_t* ct, uint8_t* ss)
{
    return OQS_KEM_encaps(((oqs_kem_impl_t*) a->impl)->kem, ct, ss, pk) == OQS_SUCCESS;
}
static int oqskem_decaps(const kex_alg_t* a, void* sk, const uint8_t* ct, uint8_t* ss)
{
    return OQS_KEM_decaps(((oqs_kem_impl_t*) a->impl)->kem, ss, ct, sk) == OQS_SUCCESS;
}
static void plain_free(void* p) { free(p); }

/* ======================= Hybrid X25519 + ML-KEM-768 ======================= */
/* pk = x25519_pk(32) || mlkem_pk ; ct = x25519_ct(32) || mlkem_ct ; ss = x25519_ss || mlkem_ss
 * (the concatenation is fed to HKDF by the handshake, as in draft-ietf-tls-ecdhe-mlkem). */
typedef struct { void* x; void* m; } hyb_sk_t;

static void* hyb_keygen(const kex_alg_t* a, uint8_t* pk)
{
    (void) a;
    const kex_alg_t* X = kex_get(KEX_X25519);
    const kex_alg_t* M = kex_get(KEX_MLKEM768);
    hyb_sk_t* s = malloc(sizeof(*s));
    s->x = X->keygen(X, pk);
    s->m = M->keygen(M, pk + X->pk_len);
    return s;
}
static int hyb_encaps(const kex_alg_t* a, const uint8_t* pk, uint8_t* ct, uint8_t* ss)
{
    (void) a;
    const kex_alg_t* X = kex_get(KEX_X25519);
    const kex_alg_t* M = kex_get(KEX_MLKEM768);
    return X->encaps(X, pk, ct, ss) && M->encaps(M, pk + X->pk_len, ct + X->ct_len, ss + X->ss_len);
}
static int hyb_decaps(const kex_alg_t* a, void* sk, const uint8_t* ct, uint8_t* ss)
{
    (void) a;
    const kex_alg_t* X = kex_get(KEX_X25519);
    const kex_alg_t* M = kex_get(KEX_MLKEM768);
    hyb_sk_t* s = sk;
    return X->decaps(X, s->x, ct, ss) && M->decaps(M, s->m, ct + X->ct_len, ss + X->ss_len);
}
static void hyb_free(void* p)
{
    hyb_sk_t* s = p;
    EVP_PKEY_free(s->x);
    free(s->m);
    free(s);
}

static ecdh_impl_t impl_x25519 = {1}, impl_p256 = {0};
static oqs_kem_impl_t impl_mlkem;
static kex_alg_t kex_tab[KEX_COUNT];
static int kex_inited;

const kex_alg_t* kex_get(int id)
{
    if (!kex_inited) {
        impl_mlkem.kem = OQS_KEM_new(OQS_KEM_alg_ml_kem_768);
        if (!impl_mlkem.kem) DIE("ML-KEM-768 not enabled in liboqs");
        OQS_KEM* k = impl_mlkem.kem;
        kex_tab[KEX_X25519] = (kex_alg_t){"X25519", 32, 32, 32, ecdh_keygen, ecdh_encaps, ecdh_decaps, evp_free, &impl_x25519};
        kex_tab[KEX_P256] = (kex_alg_t){"ECDH-P256", 65, 65, 32, ecdh_keygen, ecdh_encaps, ecdh_decaps, evp_free, &impl_p256};
        kex_tab[KEX_MLKEM768] = (kex_alg_t){"ML-KEM-768", k->length_public_key, k->length_ciphertext, k->length_shared_secret,
                                            oqskem_keygen, oqskem_encaps, oqskem_decaps, plain_free, &impl_mlkem};
        kex_tab[KEX_HYBRID_X25519_MLKEM768] = (kex_alg_t){"X25519+ML-KEM-768", 32 + k->length_public_key,
                                                          32 + k->length_ciphertext, 32 + k->length_shared_secret,
                                                          hyb_keygen, hyb_encaps, hyb_decaps, hyb_free, NULL};
        kex_inited = 1;
    }
    return &kex_tab[id];
}

/* ======================= Classical signatures ======================= */

typedef struct { int ed; } evpsig_impl_t; /* 1 = Ed25519, 0 = ECDSA P-256/SHA-256 */

static void* evpsig_keygen(const sig_alg_t* a, uint8_t* pk)
{
    int ed = ((evpsig_impl_t*) a->impl)->ed;
    EVP_PKEY* k = ed ? EVP_PKEY_Q_keygen(NULL, NULL, "ED25519") : EVP_PKEY_Q_keygen(NULL, NULL, "EC", "P-256");
    if (!k) DIE("sig keygen");
    size_t len = a->pk_len;
    if (ed) {
        if (EVP_PKEY_get_raw_public_key(k, pk, &len) != 1) DIE("ed pub");
    } else {
        if (EVP_PKEY_get_octet_string_param(k, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, pk, 65, &len) != 1) DIE("ec pub");
    }
    return k;
}

static void* evpsig_load_pub(const sig_alg_t* a, const uint8_t* pk)
{
    int ed = ((evpsig_impl_t*) a->impl)->ed;
    if (ed) return EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pk, 32);
    return ecdh_load_pub(pk, 0);
}

static int evpsig_sign(const sig_alg_t* a, void* sk, const uint8_t* m, size_t mlen, uint8_t* sig, size_t* siglen)
{
    int ed = ((evpsig_impl_t*) a->impl)->ed;
    EVP_MD_CTX* c = EVP_MD_CTX_new();
    *siglen = a->max_sig_len;
    int ok = EVP_DigestSignInit(c, NULL, ed ? NULL : EVP_sha256(), NULL, (EVP_PKEY*) sk) > 0 &&
             EVP_DigestSign(c, sig, siglen, m, mlen) > 0;
    EVP_MD_CTX_free(c);
    return ok;
}

static int evpsig_verify(const sig_alg_t* a, void* pub, const uint8_t* m, size_t mlen, const uint8_t* sig, size_t siglen)
{
    int ed = ((evpsig_impl_t*) a->impl)->ed;
    EVP_MD_CTX* c = EVP_MD_CTX_new();
    int ok = EVP_DigestVerifyInit(c, NULL, ed ? NULL : EVP_sha256(), NULL, (EVP_PKEY*) pub) > 0 &&
             EVP_DigestVerify(c, sig, siglen, m, mlen) == 1;
    EVP_MD_CTX_free(c);
    return ok;
}

/* ======================= ML-DSA via liboqs ======================= */

typedef struct { OQS_SIG* sig; } oqs_sig_impl_t;

static void* oqssig_keygen(const sig_alg_t* a, uint8_t* pk)
{
    OQS_SIG* s = ((oqs_sig_impl_t*) a->impl)->sig;
    uint8_t* sk = malloc(s->length_secret_key);
    if (OQS_SIG_keypair(s, pk, sk) != OQS_SUCCESS) DIE("ML-DSA keypair");
    return sk;
}
static void* oqssig_load_pub(const sig_alg_t* a, const uint8_t* pk)
{
    uint8_t* p = malloc(a->pk_len);
    memcpy(p, pk, a->pk_len);
    return p;
}
static int oqssig_sign(const sig_alg_t* a, void* sk, const uint8_t* m, size_t mlen, uint8_t* sig, size_t* siglen)
{
    return OQS_SIG_sign(((oqs_sig_impl_t*) a->impl)->sig, sig, siglen, m, mlen, sk) == OQS_SUCCESS;
}
static int oqssig_verify(const sig_alg_t* a, void* pub, const uint8_t* m, size_t mlen, const uint8_t* sig, size_t siglen)
{
    return OQS_SIG_verify(((oqs_sig_impl_t*) a->impl)->sig, m, mlen, sig, siglen, pub) == OQS_SUCCESS;
}

/* ======================= Hybrid Ed25519 + ML-DSA-65 (both must verify) ======================= */
typedef struct { void* e; void* d; } hyb_key_t;

static void* hsig_keygen(const sig_alg_t* a, uint8_t* pk)
{
    (void) a;
    const sig_alg_t* E = sig_get(SIG_ED25519);
    const sig_alg_t* D = sig_get(SIG_MLDSA65);
    hyb_key_t* k = malloc(sizeof(*k));
    k->e = E->keygen(E, pk);
    k->d = D->keygen(D, pk + E->pk_len);
    return k;
}
static void* hsig_load_pub(const sig_alg_t* a, const uint8_t* pk)
{
    (void) a;
    const sig_alg_t* E = sig_get(SIG_ED25519);
    const sig_alg_t* D = sig_get(SIG_MLDSA65);
    hyb_key_t* k = malloc(sizeof(*k));
    k->e = E->load_pub(E, pk);
    k->d = D->load_pub(D, pk + E->pk_len);
    return k;
}
static int hsig_sign(const sig_alg_t* a, void* sk, const uint8_t* m, size_t mlen, uint8_t* sig, size_t* siglen)
{
    (void) a;
    const sig_alg_t* E = sig_get(SIG_ED25519);
    const sig_alg_t* D = sig_get(SIG_MLDSA65);
    hyb_key_t* k = sk;
    size_t l1, l2;
    if (!E->sign(E, k->e, m, mlen, sig, &l1)) return 0;
    if (!D->sign(D, k->d, m, mlen, sig + l1, &l2)) return 0;
    *siglen = l1 + l2;
    return 1;
}
static int hsig_verify(const sig_alg_t* a, void* pub, const uint8_t* m, size_t mlen, const uint8_t* sig, size_t siglen)
{
    (void) a;
    const sig_alg_t* E = sig_get(SIG_ED25519);
    const sig_alg_t* D = sig_get(SIG_MLDSA65);
    hyb_key_t* k = pub;
    return siglen > 64 && E->verify(E, k->e, m, mlen, sig, 64) && D->verify(D, k->d, m, mlen, sig + 64, siglen - 64);
}
static void hsig_free(void* p)
{
    hyb_key_t* k = p;
    EVP_PKEY_free(k->e);
    free(k->d);
    free(k);
}

static evpsig_impl_t impl_ed = {1}, impl_ecdsa = {0};
static oqs_sig_impl_t impl_mldsa;
static sig_alg_t sig_tab[SIG_COUNT];
static int sig_inited;

const sig_alg_t* sig_get(int id)
{
    if (!sig_inited) {
        impl_mldsa.sig = OQS_SIG_new(OQS_SIG_alg_ml_dsa_65);
        if (!impl_mldsa.sig) DIE("ML-DSA-65 not enabled in liboqs");
        OQS_SIG* s = impl_mldsa.sig;
        sig_tab[SIG_ED25519] = (sig_alg_t){"Ed25519", 32, 64, evpsig_keygen, evpsig_load_pub, evpsig_sign, evpsig_verify, evp_free, &impl_ed};
        sig_tab[SIG_ECDSA_P256] = (sig_alg_t){"ECDSA-P256", 65, 72, evpsig_keygen, evpsig_load_pub, evpsig_sign, evpsig_verify, evp_free, &impl_ecdsa};
        sig_tab[SIG_MLDSA65] = (sig_alg_t){"ML-DSA-65", s->length_public_key, s->length_signature,
                                           oqssig_keygen, oqssig_load_pub, oqssig_sign, oqssig_verify, plain_free, &impl_mldsa};
        sig_tab[SIG_HYBRID_ED25519_MLDSA65] = (sig_alg_t){"Ed25519+ML-DSA-65", 32 + s->length_public_key, 64 + s->length_signature,
                                                          hsig_keygen, hsig_load_pub, hsig_sign, hsig_verify, hsig_free, NULL};
        sig_inited = 1;
    }
    return &sig_tab[id];
}

/* ======================= Per-frame MACs ======================= */

struct mac_ctx {
    int alg;
    EVP_MAC* mac;
    EVP_MAC_CTX* hctx;
    EVP_CIPHER_CTX* gctx;
};

const char* mac_name(int alg) { return alg == MAC_HMAC_SHA256_128 ? "HMAC-SHA256-128" : "AES-128-GMAC"; }
size_t mac_tag_len(int alg) { (void) alg; return 16; }
size_t mac_nonce_len(int alg) { return alg == MAC_AES128_GMAC ? 12 : 0; }

mac_ctx_t* mac_new(int alg, const uint8_t* key, size_t keylen)
{
    mac_ctx_t* c = calloc(1, sizeof(*c));
    c->alg = alg;
    if (alg == MAC_HMAC_SHA256_128) {
        c->mac = EVP_MAC_fetch(NULL, "HMAC", NULL);
        c->hctx = EVP_MAC_CTX_new(c->mac);
        OSSL_PARAM p[] = {OSSL_PARAM_utf8_string(OSSL_MAC_PARAM_DIGEST, "SHA256", 0), OSSL_PARAM_END};
        if (!c->hctx || EVP_MAC_init(c->hctx, key, keylen, p) != 1) DIE("HMAC init");
    } else {
        if (keylen < 16) DIE("GMAC key too short");
        c->gctx = EVP_CIPHER_CTX_new();
        if (EVP_EncryptInit_ex(c->gctx, EVP_aes_128_gcm(), NULL, key, NULL) != 1) DIE("GMAC init");
    }
    return c;
}

int mac_compute(mac_ctx_t* c, const uint8_t* nonce, const uint8_t* m, size_t mlen, uint8_t* tag)
{
    if (c->alg == MAC_HMAC_SHA256_128) {
        uint8_t full[32];
        size_t l = 0;
        /* NULL key re-uses the key schedule from mac_new() */
        if (EVP_MAC_init(c->hctx, NULL, 0, NULL) != 1 || EVP_MAC_update(c->hctx, m, mlen) != 1 ||
            EVP_MAC_final(c->hctx, full, &l, sizeof(full)) != 1)
            return 0;
        memcpy(tag, full, 16); /* truncated to 128 bits */
        return 1;
    }
    int l;
    if (EVP_EncryptInit_ex(c->gctx, NULL, NULL, NULL, nonce) != 1 ||
        EVP_EncryptUpdate(c->gctx, NULL, &l, m, (int) mlen) != 1 || /* AAD only => GMAC */
        EVP_EncryptFinal_ex(c->gctx, NULL, &l) != 1 ||
        EVP_CIPHER_CTX_ctrl(c->gctx, EVP_CTRL_GCM_GET_TAG, 16, tag) != 1)
        return 0;
    return 1;
}

int mac_verify(mac_ctx_t* c, const uint8_t* nonce, const uint8_t* m, size_t mlen, const uint8_t* tag)
{
    uint8_t t[16];
    if (!mac_compute(c, nonce, m, mlen, t)) return 0;
    return CRYPTO_memcmp(t, tag, 16) == 0;
}

void mac_free(mac_ctx_t* c)
{
    if (!c) return;
    EVP_MAC_CTX_free(c->hctx);
    EVP_MAC_free(c->mac);
    EVP_CIPHER_CTX_free(c->gctx);
    free(c);
}
