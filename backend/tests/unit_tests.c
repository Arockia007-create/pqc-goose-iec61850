/* Unit tests that need no network privileges: known-answer tests for the cryptographic building blocks.
 *   - HKDF-SHA256 against RFC 5869 test cases 1 and 3
 *   - HMAC-SHA256 against RFC 4231 test case 2
 *   - AES-128-GMAC against the GCM specification test case 1
 *   - KEM / signature round trips and rejection of modified messages, for every algorithm
 *   - frame protection round trip and replay rejection, for every protection mode
 * Exit code 0 only if every check passes. */
#include "common.h"
#include "crypto.h"
#include "handshake.h"
#include "secure_goose.h"

static int fails, total;

static void check(const char* name, int ok)
{
    total++;
    if (!ok) fails++;
    printf("%-60s %s\n", name, ok ? "PASS" : "FAIL");
}

static void hex(const char* s, uint8_t* o)
{
    for (size_t i = 0; i < strlen(s) / 2; i++) sscanf(s + 2 * i, "%2hhx", &o[i]);
}

int main(void)
{
    crypto_init();
    uint8_t ikm[22], salt[13], out[42], exp[64], tag[16];
    char n[128];

    /* ---- HKDF-SHA256, RFC 5869 ---- */
    memset(ikm, 0x0b, 22);
    hex("000102030405060708090a0b0c", salt);
    char info[11] = {(char) 0xf0, (char) 0xf1, (char) 0xf2, (char) 0xf3, (char) 0xf4, (char) 0xf5,
                     (char) 0xf6, (char) 0xf7, (char) 0xf8, (char) 0xf9, 0};
    hex("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865", exp);
    check("HKDF-SHA256 RFC 5869 case 1 (salt + info)", hkdf_sha256(ikm, 22, salt, 13, info, out, 42) && !memcmp(out, exp, 42));
    hex("8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8", exp);
    check("HKDF-SHA256 RFC 5869 case 3 (no salt, no info)", hkdf_sha256(ikm, 22, NULL, 0, "", out, 42) && !memcmp(out, exp, 42));

    /* ---- HMAC-SHA256, RFC 4231 case 2 ---- */
    const char* d = "what do ya want for nothing?";
    mac_ctx_t* h = mac_new(MAC_HMAC_SHA256_128, (const uint8_t*) "Jefe", 4);
    hex("5bdcc146bf60754e6a042426089575c7", exp);
    check("HMAC-SHA256 RFC 4231 case 2 (first 128 bits)", mac_compute(h, NULL, (const uint8_t*) d, strlen(d), tag) && !memcmp(tag, exp, 16));
    check("HMAC-SHA256 verify accepts the correct tag", mac_verify(h, NULL, (const uint8_t*) d, strlen(d), tag));
    tag[0] ^= 1;
    check("HMAC-SHA256 verify rejects a modified tag", !mac_verify(h, NULL, (const uint8_t*) d, strlen(d), tag));
    mac_free(h);

    /* ---- AES-128-GMAC, GCM specification test case 1 (K = 0, IV = 0, no data) ---- */
    uint8_t k0[16] = {0}, iv0[12] = {0};
    mac_ctx_t* g = mac_new(MAC_AES128_GMAC, k0, 16);
    hex("58e2fccefa7e3061367f1d57a4e7455a", exp);
    check("AES-128-GMAC GCM spec test case 1", mac_compute(g, iv0, NULL, 0, tag) && !memcmp(tag, exp, 16));
    mac_free(g);

    /* ---- KEM round trips ---- */
    for (int i = 0; i < KEX_COUNT; i++) {
        const kex_alg_t* k = kex_get(i);
        uint8_t *pk = malloc(k->pk_len), *ct = malloc(k->ct_len), s1[64], s2[64];
        void* sk = k->keygen(k, pk);
        int ok = k->encaps(k, pk, ct, s1) && k->decaps(k, sk, ct, s2) && !memcmp(s1, s2, k->ss_len);
        snprintf(n, sizeof n, "%s: both sides derive the same secret", k->name);
        check(n, ok);
        k->free_sk(sk);
        free(pk);
        free(ct);
    }

    /* ---- signature round trips ---- */
    for (int i = 0; i < SIG_COUNT; i++) {
        const sig_alg_t* s = sig_get(i);
        uint8_t *pk = malloc(s->pk_len), *sg = malloc(s->max_sig_len), m[32] = {1, 2, 3};
        size_t sl = 0;
        void* sk = s->keygen(s, pk);
        void* pub = s->load_pub(s, pk);
        int ok = s->sign(s, sk, m, 32, sg, &sl) && s->verify(s, pub, m, 32, sg, sl);
        m[5] ^= 1;
        int rej = !s->verify(s, pub, m, 32, sg, sl);
        snprintf(n, sizeof n, "%s: verifies, rejects a modified message", s->name);
        check(n, ok && rej);
        s->free_key(sk);
        s->free_key(pub);
        free(pk);
        free(sg);
    }

    /* ---- frame protection on a minimal GOOSE-shaped frame ---- */
    /* dst, src, EtherType 0x88B8, APPID 0x1000, Length 12, Reserved1, Reserved2, 4-byte APDU */
    static const uint8_t base[26] = {0x01, 0x0c, 0xcd, 0x01, 0x00, 0x01, 2, 2, 2, 2, 2, 2, 0x88, 0xb8,
                                     0x10, 0x00, 0x00, 12, 0, 0, 0, 0, 0x61, 0x02, 0x80, 0x00};
    for (int mode = SEC_HMAC_SHA256; mode < SEC_COUNT; mode++) {
        uint8_t key[32] = {7}, f[8192], c[8192];
        goose_sec_t* p = sec_new(mode, key);
        goose_sec_t* r = sec_new(mode, key);
        sec_share_sig_key(p, r);
        memcpy(f, base, sizeof base);
        int len = goose_protect(p, f, (int) sizeof base, (int) sizeof f);
        memcpy(c, f, len);
        int ok = len > 0 && goose_unprotect(r, c, len) == (int) sizeof base && !memcmp(c, base, sizeof base);
        memcpy(c, f, len);
        int replay = goose_unprotect(r, c, len) == SECERR_REPLAY;
        snprintf(n, sizeof n, "%s: round trip, replay rejected", sec_name(mode));
        check(n, ok && replay);
        sec_free(p);
        sec_free(r);
    }

    printf("# %d/%d unit tests passed\n", total - fails, total);
    return fails ? 1 : 0;
}
