/* Shared GOOSE setup: data sets of different sizes, publisher and subscriber configuration. */
#ifndef PQC_GOOSE_UTIL_H
#define PQC_GOOSE_UTIL_H

#include <goose_publisher.h>
#include <goose_receiver.h>
#include <goose_subscriber.h>
#include <hal_time.h>
#include <linked_list.h>
#include <mms_value.h>

#define GOOSE_APPID 0x1000
#define GOCB_REF "SIMPLEIOGenericIO/LLN0$GO$gcbTrip"
#define DATASET_REF "SIMPLEIOGenericIO/LLN0$dsTrip"

enum { DS_TRIP, DS_MEDIUM, DS_LARGE, DS_COUNT };
__attribute__((unused)) static const char* ds_names[DS_COUNT] = {"trip (3 values)", "medium (24 values)", "large (120 values)"};

/* trip:   PTRC.Tr.general (BOOLEAN) + quality (BITSTRING 13) + t (UtcTime)  -- a type 1A trip message
 * medium: 8 x (BOOLEAN, quality, UtcTime) -- typical breaker/protection status data set
 * large:  40 x (FLOAT32, quality, UtcTime) -- measurement-style data set, close to the 1500 B MTU */
static inline LinkedList ds_build(int kind)
{
    LinkedList l = LinkedList_create();
    int n = kind == DS_TRIP ? 1 : kind == DS_MEDIUM ? 8 : 40;
    for (int i = 0; i < n; i++) {
        if (kind == DS_LARGE) LinkedList_add(l, MmsValue_newFloat(230.0f + (float) i));
        else LinkedList_add(l, MmsValue_newBoolean(true));
        LinkedList_add(l, MmsValue_newBitString(13));
        LinkedList_add(l, MmsValue_newUtcTimeByMsTime(Hal_getTimeInMs()));
    }
    return l;
}

static inline void ds_free(LinkedList l) { LinkedList_destroyDeep(l, (LinkedListValueDeleteFunction) MmsValue_delete); }

static inline GoosePublisher pub_create(const char* ifname)
{
    CommParameters p = {.vlanPriority = 4, .vlanId = 0, .appId = GOOSE_APPID,
                        .dstAddress = {0x01, 0x0c, 0xcd, 0x01, 0x00, 0x01}};
    GoosePublisher pub = GoosePublisher_create(&p, ifname);
    if (!pub) return NULL;
    GoosePublisher_setGoCbRef(pub, GOCB_REF);
    GoosePublisher_setDataSetRef(pub, DATASET_REF);
    GoosePublisher_setConfRev(pub, 1);
    GoosePublisher_setTimeAllowedToLive(pub, 500);
    return pub;
}

#endif
