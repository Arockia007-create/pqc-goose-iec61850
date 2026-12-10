/* Uniform wrappers over OpenSSL (classical) and liboqs (post-quantum). */
#ifndef PQC_GOOSE_CRYPTO_H
#define PQC_GOOSE_CRYPTO_H

#include <stddef.h>
#include <stdint.h>

/* ---------- Key establishment, expressed as a KEM ----------
 * For ECDH the "ciphertext" is the responder's ephemeral public key. */
typedef struct kex_alg kex_alg_t;
struct kex_alg {
    const char* name;
    size_t pk_len, ct_len, ss_len;
    void* (*keygen)(const kex_alg_t* a, uint8_t* pk);                 /* returns opaque secret */
    int (*encaps)(const kex_alg_t* a, const uint8_t* pk, uint8_t* ct, uint8_t* ss);
    int (*decaps)(const kex_alg_t* a, void* sk, const uint8_t* ct, uint8_t* ss);
    void (*free_sk)(void* sk);
    void* impl;
};

enum { KEX_X25519, KEX_P256, KEX_MLKEM768, KEX_HYBRID_X25519_MLKEM768, KEX_COUNT };
const kex_alg_t* kex_get(int id);

/* ---------- Signatures ---------- */
typedef struct sig_alg sig_alg_t;
struct sig_alg {
    const char* name;
    size_t pk_len, max_sig_len;
    void* (*keygen)(const sig_alg_t* a, uint8_t* pk);                 /* returns opaque secret */
    void* (*load_pub)(const sig_alg_t* a, const uint8_t* pk);         /* returns opaque public */
    int (*sign)(const sig_alg_t* a, void* sk, const uint8_t* m, size_t mlen, uint8_t* sig, size_t* siglen);
    int (*verify)(const sig_alg_t* a, void* pub, const uint8_t* m, size_t mlen, const uint8_t* sig, size_t siglen); /* 1 = ok */
    void (*free_key)(void* k);
    void* impl;
};

enum { SIG_ED25519, SIG_ECDSA_P256, SIG_MLDSA65, SIG_HYBRID_ED25519_MLDSA65, SIG_COUNT };
const sig_alg_t* sig_get(int id);

/* ---------- Per-frame MAC ---------- */
enum { MAC_HMAC_SHA256_128, MAC_AES128_GMAC, MAC_COUNT };
typedef struct mac_ctx mac_ctx_t;
mac_ctx_t* mac_new(int alg, const uint8_t* key, size_t keylen);
const char* mac_name(int alg);
size_t mac_tag_len(int alg);
size_t mac_nonce_len(int alg);
/* nonce may be NULL when mac_nonce_len()==0 */
int mac_compute(mac_ctx_t* c, const uint8_t* nonce, const uint8_t* m, size_t mlen, uint8_t* tag);
int mac_verify(mac_ctx_t* c, const uint8_t* nonce, const uint8_t* m, size_t mlen, const uint8_t* tag); /* 1 = ok */
void mac_free(mac_ctx_t* c);

/* ---------- Misc ---------- */
void sha256(const uint8_t* m, size_t len, uint8_t out[32]);
int hkdf_sha256(const uint8_t* ikm, size_t ikmlen, const uint8_t* salt, size_t saltlen,
                const char* info, uint8_t* out, size_t outlen);
void rand_bytes(uint8_t* b, size_t n);
void crypto_init(void);

#endif
