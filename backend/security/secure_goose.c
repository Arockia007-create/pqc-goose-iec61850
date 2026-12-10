#include "secure_goose.h"
#include "common.h"

#define TRAILER_HDR 12 /* alg, keyId, tagLen(2), secSeq(8) */

static const char* names[SEC_COUNT] = {"none", "HMAC-SHA256-128", "AES-128-GMAC", "Ed25519-per-frame",
                                       "ECDSA-P256-per-frame", "ML-DSA-65-per-frame"};
const char* sec_name(int mode) { return names[mode]; }

const char* secerr_name(int err)
{
    switch (err) {
    case SECERR_MALFORMED: return "malformed";
    case SECERR_BAD_TAG: return "bad_tag";
    case SECERR_REPLAY: return "replay";
    case SECERR_WRONG_KEY: return "wrong_session";
    default: return "ok";
    }
}

goose_sec_t* sec_new(int mode, const uint8_t key[32])
{
    goose_sec_t* s = calloc(1, sizeof(*s));
    s->mode = mode;
    s->key_id = 1;
    if (mode == SEC_HMAC_SHA256 || mode == SEC_AES_GMAC) {
        /* separate keys for the MAC and the GMAC IV salt, both derived from the session key */
        uint8_t k[36];
        if (!hkdf_sha256(key, 32, NULL, 0, "GOOSE frame MAC", k, sizeof k)) DIE("frame-key derivation (HKDF-SHA256) failed");
        s->mac = mode == SEC_HMAC_SHA256 ? mac_new(MAC_HMAC_SHA256_128, k, 32) : mac_new(MAC_AES128_GMAC, k, 16);
        memcpy(s->gmac_salt, k + 32, 4);
    }
    if (mode >= SEC_SIG_ED25519) {
        int id = mode == SEC_SIG_ED25519 ? SIG_ED25519 : mode == SEC_SIG_ECDSA_P256 ? SIG_ECDSA_P256 : SIG_MLDSA65;
        s->sig = sig_get(id);
        uint8_t* pk = malloc(s->sig->pk_len);
        s->sk = s->sig->keygen(s->sig, pk);
        s->pub = s->sig->load_pub(s->sig, pk);
        free(pk);
    }
    return s;
}

void sec_share_sig_key(goose_sec_t* pub, goose_sec_t* sub)
{
    if (!pub->sig) return;
    sub->sig->free_key(sub->pub);
    sub->sig->free_key(sub->sk);
    sub->sk = NULL;
    sub->pub = pub->pub; /* borrowed */
    pub->pub = NULL;
}

void sec_free(goose_sec_t* s)
{
    if (!s) return;
    mac_free(s->mac);
    if (s->sig) {
        if (s->sk) s->sig->free_key(s->sk);
        if (s->pub) s->sig->free_key(s->pub);
    }
    free(s);
}

/* offset of the GOOSE APPID field (just after the EtherType), or -1 */
static int goose_hdr(const uint8_t* f, int len)
{
    int off = 12;
    if (len < 14) return -1;
    if (f[12] == 0x81 && f[13] == 0x00) off += 4;
    if (len < off + 10 || f[off] != 0x88 || f[off + 1] != 0xB8) return -1;
    return off + 2;
}

/* Copies frame[0..end) without the optional 4-byte 802.1Q tag into out. */
static size_t auth_input(const uint8_t* f, size_t end, uint8_t* out)
{
    if (f[12] == 0x81 && f[13] == 0x00) {
        memcpy(out, f, 12);
        memcpy(out + 12, f + 16, end - 16);
        return end - 4;
    }
    memcpy(out, f, end);
    return end;
}

static void put64(uint8_t* p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t) (v >> (56 - 8 * i)); }
static uint64_t get64(const uint8_t* p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v; }

int goose_protect(goose_sec_t* s, uint8_t* f, int len, int bufsize)
{
    if (s->mode == SEC_NONE) return len;
    int h = goose_hdr(f, len);
    if (h < 0) return -1;
    int apduEnd = h + ((f[h + 2] << 8) | f[h + 3]); /* Length counts from APPID */
    if (apduEnd != len) return -1;

    /* tagLen is fixed to the maximum signature size and the tag zero-padded (ECDSA DER signatures vary in
     * length), so the authenticated bytes never depend on the signature that follows them. */
    size_t tl = s->mac ? 16 : s->sig->max_sig_len;
    size_t trailer = TRAILER_HDR + tl;
    if ((size_t) len + trailer > (size_t) bufsize) return -1;

    uint64_t seq = ++s->tx_seq;
    uint8_t* p = f + len;
    p[0] = (uint8_t) s->mode;
    p[1] = s->key_id;
    p[2] = (uint8_t) (tl >> 8);
    p[3] = (uint8_t) tl;
    put64(p + 4, seq);
    uint8_t* tag = p + TRAILER_HDR;

    size_t total = (size_t) (apduEnd - h) + trailer;
    f[h + 2] = (uint8_t) (total >> 8);
    f[h + 3] = (uint8_t) total;
    f[h + 4] = (uint8_t) (trailer >> 8);
    f[h + 5] = (uint8_t) trailer;

    size_t authLen = (size_t) (tag - f);
    uint8_t ai[16384];
    size_t al = auth_input(f, authLen, ai);
    if (s->mac) {
        uint8_t iv[12];
        memcpy(iv, s->gmac_salt, 4);
        put64(iv + 4, seq);
        if (!mac_compute(s->mac, iv, ai, al, tag)) return -1;
    } else {
        size_t sl = 0;
        memset(tag, 0, tl);
        if (!s->sig->sign(s->sig, s->sk, ai, al, tag, &sl)) return -1;
    }
    return (int) (authLen + tl);
}

int goose_unprotect(goose_sec_t* s, uint8_t* f, int len)
{
    if (s->mode == SEC_NONE) return len;
    int h = goose_hdr(f, len);
    if (h < 0) return SECERR_MALFORMED;
    int total = (f[h + 2] << 8) | f[h + 3];
    int trailer = (f[h + 4] << 8) | f[h + 5];
    if (h + total > len || trailer < TRAILER_HDR || trailer > total - 8) return SECERR_MALFORMED;
    int apduEnd = h + total - trailer;
    uint8_t* p = f + apduEnd;
    if (p[0] != s->mode || p[1] != s->key_id) return SECERR_WRONG_KEY;
    size_t tl = ((size_t) p[2] << 8) | p[3];
    if (TRAILER_HDR + tl != (size_t) trailer) return SECERR_MALFORMED;
    uint64_t seq = get64(p + 4);
    uint8_t* tag = p + TRAILER_HDR;
    size_t authLen = (size_t) (tag - f);
    uint8_t ai[16384];
    size_t al = auth_input(f, authLen, ai);

    int ok;
    if (s->mac) {
        if (tl != 16) return SECERR_MALFORMED;
        uint8_t iv[12];
        memcpy(iv, s->gmac_salt, 4);
        put64(iv + 4, seq);
        ok = mac_verify(s->mac, iv, ai, al, tag);
    } else {
        size_t sl = tl; /* strip zero padding of DER ECDSA signatures: DER length is in byte 1 */
        if (s->mode == SEC_SIG_ECDSA_P256 && (size_t) tag[1] + 2 <= tl) sl = (size_t) tag[1] + 2;
        ok = s->sig->verify(s->sig, s->pub, ai, al, tag, sl);
    }
    if (!ok) return SECERR_BAD_TAG;
    /* replay check only after the tag verified, so an attacker cannot push the window forward */
    if (s->rx_any && seq <= s->rx_last_seq) return SECERR_REPLAY;
    s->rx_any = 1;
    s->rx_last_seq = seq;

    /* restore a plain GOOSE frame for the standard parser */
    int plain = total - trailer;
    f[h + 2] = (uint8_t) (plain >> 8);
    f[h + 3] = (uint8_t) plain;
    f[h + 4] = 0;
    f[h + 5] = 0;
    return apduEnd;
}
