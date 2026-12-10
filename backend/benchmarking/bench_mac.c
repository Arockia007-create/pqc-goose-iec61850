/* Per-frame cost of authenticating GOOSE frames built by libiec61850.
 * Publisher side: libiec61850 encode + append tag.  Subscriber side: verify + strip + libiec61850 parse. */
#include "common.h"
#include "crypto.h"
#include "goose_util.h"
#include "secure_goose.h"

static volatile uint32_t last_sq;
static void on_goose(GooseSubscriber sub, void* p)
{
    (void) p;
    last_sq = GooseSubscriber_getSqNum(sub);
}

int main(int argc, char** argv)
{
    const char* ifname = argc > 1 ? argv[1] : "lo";
    int NMAC = argc > 2 ? atoi(argv[2]) : 20000;
    int NSIG = argc > 3 ? atoi(argv[3]) : 2000;
    crypto_init();

    uint8_t key[32];
    rand_bytes(key, 32);
    print_stats_header(stdout);

    for (int ds = 0; ds < DS_COUNT; ds++) {
        for (int mode = 0; mode < SEC_COUNT; mode++) {
            GoosePublisher pub = pub_create(ifname);
            if (!pub) DIE("cannot open %s (need root / CAP_NET_RAW)", ifname);
            LinkedList data = ds_build(ds);
            GooseReceiver rcv = GooseReceiver_create();
            GooseSubscriber sub = GooseSubscriber_create(GOCB_REF, NULL);
            GooseSubscriber_setAppId(sub, GOOSE_APPID);
            GooseSubscriber_setListener(sub, on_goose, NULL);
            GooseReceiver_addSubscriber(rcv, sub);
            goose_sec_t* sec = sec_new(mode, key);

            int N = mode >= SEC_SIG_ED25519 ? NSIG : NMAC;
            uint64_t *tp = malloc(N * 8), *ts = malloc(N * 8), *tm = malloc(N * 8), *tv = malloc(N * 8);
            uint8_t frame[16384];
            int flen = 0, rejected = 0;
            for (int i = -200; i < N; i++) {
                uint64_t t0 = now_ns();
                int plain = GoosePublisher_encode(pub, data, frame, sizeof frame);
                uint64_t t1 = now_ns();
                flen = goose_protect(sec, frame, plain, sizeof frame);
                uint64_t t2 = now_ns();
                if (flen < 0) DIE("protect failed");

                /* tamper check on a copy every 100 frames: a flipped APDU byte must be rejected */
                if (mode != SEC_NONE && i % 100 == 0) {
                    uint8_t bad[16384];
                    memcpy(bad, frame, flen);
                    bad[plain - 3] ^= 0x01;
                    if (goose_unprotect(sec, bad, flen) >= 0) DIE("%s accepted a tampered frame", sec_name(mode));
                    rejected++;
                }

                uint64_t t3 = now_ns();
                int pl = goose_unprotect(sec, frame, flen);
                uint64_t t4 = now_ns();
                if (pl != plain) DIE("%s: verify failed", sec_name(mode));
                GooseReceiver_handleMessage(rcv, frame, pl);
                uint64_t t5 = now_ns();
                if (!GooseSubscriber_isValid(sub)) DIE("parse failed");
                if (i >= 0) { tp[i] = t2 - t0; tm[i] = t2 - t1; tv[i] = t4 - t3; ts[i] = t5 - t3; }
            }
            char nm[128];
            snprintf(nm, sizeof nm, "%s|%s|tag only", ds_names[ds], sec_name(mode));
            print_stats_row(stdout, "frame-tag", nm, flen, compute_stats(tm, N));
            snprintf(nm, sizeof nm, "%s|%s|verify only", ds_names[ds], sec_name(mode));
            print_stats_row(stdout, "frame-verify", nm, flen, compute_stats(tv, N));
            snprintf(nm, sizeof nm, "%s|%s|publisher (encode+tag)", ds_names[ds], sec_name(mode));
            print_stats_row(stdout, "frame-pub", nm, flen, compute_stats(tp, N));
            snprintf(nm, sizeof nm, "%s|%s|subscriber (verify+parse)", ds_names[ds], sec_name(mode));
            print_stats_row(stdout, "frame-sub", nm, flen, compute_stats(ts, N));
            fprintf(stderr, "# %-20s %-22s frame=%5d B  tampered frames rejected: %d  last sqNum %u\n",
                    ds_names[ds], sec_name(mode), flen, rejected, last_sq);
            free(tp); free(ts); free(tm); free(tv);
            sec_free(sec);
            GooseReceiver_destroy(rcv);
            ds_free(data);
            GoosePublisher_destroy(pub);
        }
    }
    return 0;
}
