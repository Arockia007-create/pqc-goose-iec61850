/* Experiment E: security tests of the control plane (handshake) and data plane (per-frame protection).
 * Frames are real libiec61850 GOOSE frames; accepted frames go through the libiec61850 parser.
 * Prints one CSV line per test: suite,test,expected,observed,pass. Exit code 0 only if every test passes. */
#include "common.h"
#include "crypto.h"
#include "goose_util.h"
#include "handshake.h"
#include "secure_goose.h"

static int fails, total;
static int parsed;
static void on_goose(GooseSubscriber s, void* p) { (void) s; (void) p; parsed++; }

static void report(const char* suite, const char* test, const char* expected, const char* observed)
{
    int pass = !strcmp(expected, observed);
    total++;
    if (!pass) fails++;
    printf("%s,%s,%s,%s,%s\n", suite, test, expected, observed, pass ? "PASS" : "FAIL");
}

static void handshake_suite(int kid, int sid, const char* label)
{
    hs_identity_t A, B;
    hs_result_t r;
    handshake_identity_new(sig_get(sid), &A);
    handshake_identity_new(sig_get(sid), &B);
    static const char* faults[] = {"valid handshake", "tampered responder signature", "tampered KEM ciphertext / ECDH share",
                                   "impostor responder (unprovisioned key)", "tampered initiator signature"};
    for (int f = 0; f <= 4; f++) {
        handshake_fault = f;
        int ok = handshake_run(kex_get(kid), &A, &B, &r);
        report(label, faults[f], f == 0 ? "session established" : "session rejected",
               ok ? "session established" : "session rejected");
    }
    handshake_fault = 0;
    handshake_identity_free(&A);
    handshake_identity_free(&B);
}

static void frame_suite(int mode)
{
    uint8_t key[32], key2[32];
    hs_identity_t A, B;
    hs_result_t r;
    handshake_identity_new(sig_get(SIG_MLDSA65), &A);
    handshake_identity_new(sig_get(SIG_MLDSA65), &B);
    if (!handshake_run(kex_get(KEX_MLKEM768), &A, &B, &r)) DIE("handshake");
    memcpy(key, r.key, 32);
    rand_bytes(key2, 32);

    goose_sec_t* pub = sec_new(mode, key);
    goose_sec_t* sub = sec_new(mode, key);
    sec_share_sig_key(pub, sub);
    goose_sec_t* other = sec_new(mode, key2);     /* a different session, same key id */
    goose_sec_t* stale = sec_new(mode, key2);     /* a different session, other key id */
    stale->key_id = 9;

    GoosePublisher gp = pub_create("lo");
    if (!gp) DIE("cannot open lo (needs root / CAP_NET_RAW)");
    LinkedList data = ds_build(DS_TRIP);
    GooseReceiver rcv = GooseReceiver_create();
    GooseSubscriber gs = GooseSubscriber_create(GOCB_REF, NULL);
    GooseSubscriber_setAppId(gs, GOOSE_APPID);
    GooseSubscriber_setListener(gs, on_goose, NULL);
    GooseReceiver_addSubscriber(rcv, gs);
    const char* suite = sec_name(mode);
    uint8_t f[16384], c[16384];
    int len, res;
    char obs[64];

#define OBS(res) (snprintf(obs, sizeof obs, "%s", (res) >= 0 ? "accepted" : secerr_name(res)), obs)

    /* 1. valid frames are accepted and parsed */
    int acc = 0, n = 1000;
    parsed = 0;
    for (int i = 0; i < n; i++) {
        len = goose_protect(pub, f, GoosePublisher_encode(gp, data, f, sizeof f), sizeof f);
        res = goose_unprotect(sub, f, len);
        if (res > 0) { acc++; GooseReceiver_handleMessage(rcv, f, res); }
    }
    snprintf(obs, sizeof obs, "%d/%d accepted; %d parsed", acc, n, parsed);
    char exp[64];
    snprintf(exp, sizeof exp, "%d/%d accepted; %d parsed", n, n, n);
    report(suite, "valid frames", exp, obs);

    /* build one fresh legitimate frame to attack */
    int plain = GoosePublisher_encode(gp, data, f, sizeof f);
    len = goose_protect(pub, f, plain, sizeof f);

    /* 2. modified payload: flip the trip boolean value inside the APDU */
    memcpy(c, f, len); c[plain - 3] ^= 0x01;
    report(suite, "modified payload (APDU bit flip)", "bad_tag", OBS(goose_unprotect(sub, c, len)));
    /* 3. modified header field (APPID) */
    memcpy(c, f, len); c[19] ^= 0x01;
    report(suite, "modified GOOSE header (APPID)", "bad_tag", OBS(goose_unprotect(sub, c, len)));
    /* 4. invalid MAC / signature: corrupt the tag itself */
    memcpy(c, f, len); c[len - 1] ^= 0x80;
    if (mode == SEC_SIG_ECDSA_P256) c[len - (int) pub->sig->max_sig_len + 10] ^= 0x80; /* trailing bytes are padding */
    report(suite, "invalid tag", "bad_tag", OBS(goose_unprotect(sub, c, len)));
    /* 5. forged security sequence number (attacker tries to jump the replay window) */
    memcpy(c, f, len); c[plain + 11] ^= 0x40;
    report(suite, "forged sequence number", "bad_tag", OBS(goose_unprotect(sub, c, len)));
    /* 6. the genuine frame is accepted */
    memcpy(c, f, len);
    report(suite, "genuine frame after attacks", "accepted", OBS(goose_unprotect(sub, c, len)));
    /* 7. replay of the same frame */
    memcpy(c, f, len);
    report(suite, "replay of accepted frame", "replay", OBS(goose_unprotect(sub, c, len)));
    /* 8. replay of an older frame (reordering / delayed replay) */
    int olen = goose_protect(pub, c, GoosePublisher_encode(gp, data, c, sizeof c), sizeof c);
    uint8_t newer[16384];
    int nlen = goose_protect(pub, newer, GoosePublisher_encode(gp, data, newer, sizeof newer), sizeof newer);
    goose_unprotect(sub, newer, nlen);
    report(suite, "replay of older frame", "replay", OBS(goose_unprotect(sub, c, olen)));
    /* 9. frame protected under another session key (same key id) */
    len = goose_protect(other, c, GoosePublisher_encode(gp, data, c, sizeof c), sizeof c);
    report(suite, "frame from other session (same key id)", "bad_tag", OBS(goose_unprotect(sub, c, len)));
    /* 10. frame with an unknown / stale key id */
    len = goose_protect(stale, c, GoosePublisher_encode(gp, data, c, sizeof c), sizeof c);
    report(suite, "frame with stale key id", "wrong_session", OBS(goose_unprotect(sub, c, len)));
    /* 11. unauthenticated plain GOOSE frame */
    len = GoosePublisher_encode(gp, data, c, sizeof c);
    report(suite, "unauthenticated frame (no trailer)", "malformed", OBS(goose_unprotect(sub, c, len)));
    /* 12. truncated frame */
    len = goose_protect(pub, c, GoosePublisher_encode(gp, data, c, sizeof c), sizeof c);
    report(suite, "truncated frame", "malformed", OBS(goose_unprotect(sub, c, len - 5)));

    sec_free(pub); sec_free(sub); sec_free(other); sec_free(stale);
    GooseReceiver_destroy(rcv);
    ds_free(data);
    GoosePublisher_destroy(gp);
    handshake_identity_free(&A);
    handshake_identity_free(&B);
}

int main(void)
{
    crypto_init();
    printf("suite,test,expected,observed,pass\n");
    handshake_suite(KEX_MLKEM768, SIG_MLDSA65, "handshake ML-KEM-768+ML-DSA-65");
    handshake_suite(KEX_P256, SIG_ECDSA_P256, "handshake ECDH-P256+ECDSA-P256");
    handshake_suite(KEX_X25519, SIG_ED25519, "handshake X25519+Ed25519");
    handshake_suite(KEX_HYBRID_X25519_MLKEM768, SIG_HYBRID_ED25519_MLDSA65, "handshake hybrid");
    for (int m = SEC_HMAC_SHA256; m < SEC_COUNT; m++) frame_suite(m);
    fprintf(stderr, "# %d/%d security tests passed\n", total - fails, total);
    return fails ? 1 : 0;
}
