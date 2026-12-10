/* Mutually-authenticated key establishment (SIGMA-style, 3 messages):
 *   A -> B : m1 = epk_A || nonce_A
 *   B -> A : m2 = ct_B || nonce_B,  sig_B = Sign(sk_B, H(m1||m2||"B"))
 *   A -> B : m3 = sig_A = Sign(sk_A, H(m1||m2||"A")) || fin_A = HMAC(K, "finished" || H(m1||m2))
 *   K = HKDF-SHA256(ss, salt = H(m1||m2), info = "IEC61850 GOOSE group key")
 * B accepts only if sig_A verifies and fin_A proves A derived the same K (key confirmation).
 * Long-term signature public keys are assumed pre-provisioned (as with IEC 62351-9 certificates). */
#ifndef PQC_GOOSE_HANDSHAKE_H
#define PQC_GOOSE_HANDSHAKE_H

#include "crypto.h"

typedef struct {
    uint64_t a_ns, b_ns;      /* CPU time spent by initiator / responder */
    uint64_t kex_ns;          /* of which: keygen + encaps + decaps */
    uint64_t sig_ns;          /* of which: 2 x sign + 2 x verify */
    size_t m1, m2, m3;        /* bytes on the wire per message */
    uint8_t key[32];
} hs_result_t;

typedef struct {
    const sig_alg_t* sig;
    void* sk;   /* own secret */
    void* pub;  /* own public, as the peer would have loaded it */
} hs_identity_t;

/* returns 1 on success and both sides agreeing on the key */
/* Fault injection for the security tests: 0 none, 1 corrupt B's signature, 2 corrupt the KEM ciphertext /
 * ECDH share in transit, 3 B signs with a key that is not the provisioned identity, 4 corrupt A's signature. */
extern int handshake_fault;

int handshake_run(const kex_alg_t* kex, hs_identity_t* A, hs_identity_t* B, hs_result_t* r);

int handshake_identity_new(const sig_alg_t* sig, hs_identity_t* id);
void handshake_identity_free(hs_identity_t* id);

#endif
