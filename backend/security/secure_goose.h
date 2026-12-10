/* IEC 62351-6 style authentication of GOOSE frames, with replay protection.
 *
 * Wire format appended after the libiec61850-encoded APDU:
 *   [alg 1][keyId 1][tagLen 2][secSeq 8][tag tagLen]
 * GOOSE header: Length = 8 + |APDU| + |trailer|, Reserved1 = |trailer| (as in IEC 62351-6, where Reserved1
 * signals the length of the security extension).
 *
 * The tag covers the whole Ethernet frame from the destination MAC up to (not including) the tag, minus any
 * 802.1Q VLAN tag (NICs strip it, switches may rewrite it). So addresses, GOOSE header, APDU (incl. stNum/sqNum),
 * algorithm, key id and the security sequence number are all authenticated.
 *
 * secSeq is a 64-bit per-session counter. The subscriber accepts a frame only if the tag verifies AND
 * secSeq is strictly greater than the last accepted one (replay / reordering rejected). For AES-GMAC the
 * 96-bit IV is salt(4, derived from the session key) || secSeq(8), so an IV is never reused under one key.
 *
 * This mirrors the structure of IEC 62351-6 but is not a byte-exact implementation of its extension encoding. */
#ifndef PQC_GOOSE_SECURE_GOOSE_H
#define PQC_GOOSE_SECURE_GOOSE_H

#include "crypto.h"

enum {
    SEC_NONE = 0,
    SEC_HMAC_SHA256 = 1,
    SEC_AES_GMAC = 2,
    SEC_SIG_ED25519 = 3,
    SEC_SIG_ECDSA_P256 = 4,
    SEC_SIG_MLDSA65 = 5,
    SEC_COUNT
};

/* goose_unprotect() results (negative = rejected) */
enum {
    SECERR_MALFORMED = -1,  /* not a GOOSE frame / no or inconsistent security trailer */
    SECERR_BAD_TAG = -2,    /* MAC or signature does not verify (tampered payload, forged tag) */
    SECERR_REPLAY = -3,     /* valid tag but secSeq not newer than the last accepted frame */
    SECERR_WRONG_KEY = -4,  /* algorithm or key id does not match the established session */
    SECERR_COUNT_ = 5
};
const char* secerr_name(int err);

typedef struct {
    int mode;
    uint8_t key_id;
    mac_ctx_t* mac;
    uint8_t gmac_salt[4];
    uint64_t tx_seq;          /* publisher state */
    uint64_t rx_last_seq;     /* subscriber state */
    int rx_any;
    const sig_alg_t* sig;
    void* sk;   /* publisher */
    void* pub;  /* subscriber */
} goose_sec_t;

const char* sec_name(int mode);
/* key: 32-byte session key from the handshake. Two contexts made from the same key interoperate.
 * For signature modes the key is ignored and a fresh signing key pair is generated. */
goose_sec_t* sec_new(int mode, const uint8_t key[32]);
/* make sub verify frames signed by pub's key (signature modes) */
void sec_share_sig_key(goose_sec_t* pub, goose_sec_t* sub);
void sec_free(goose_sec_t* s);

/* Appends the trailer in place. Returns the new frame length or -1. */
int goose_protect(goose_sec_t* s, uint8_t* frame, int len, int bufsize);
/* Verifies and strips the trailer in place, restoring a plain GOOSE frame for the libiec61850 parser.
 * Returns the plain frame length, or a SECERR_* code. Updates the replay window only on success. */
int goose_unprotect(goose_sec_t* s, uint8_t* frame, int len);

#endif
