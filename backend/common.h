/* Shared helpers: timing, statistics, CSV output. */
#ifndef PQC_GOOSE_COMMON_H
#define PQC_GOOSE_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static inline uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000ull + (uint64_t) ts.tv_nsec;
}

typedef struct {
    double min_us, mean_us, median_us, p95_us, p99_us, p999_us, max_us, stddev_us;
    int n;
} stats_t;

static int cmp_u64(const void* a, const void* b)
{
    uint64_t x = *(const uint64_t*) a, y = *(const uint64_t*) b;
    return (x > y) - (x < y);
}

/* Sorts v in place. Percentiles use nearest-rank. */
static inline stats_t compute_stats(uint64_t* v, int n)
{
    stats_t s;
    memset(&s, 0, sizeof(s));
    if (n <= 0) return s;
    qsort(v, (size_t) n, sizeof(uint64_t), cmp_u64);
    double sum = 0;
    for (int i = 0; i < n; i++) sum += (double) v[i];
    s.n = n;
    s.min_us = v[0] / 1e3;
    s.max_us = v[n - 1] / 1e3;
    s.mean_us = sum / n / 1e3;
    s.median_us = v[n / 2] / 1e3;
    int i99 = (int) (0.99 * n); if (i99 >= n) i99 = n - 1;
    int i999 = (int) (0.999 * n); if (i999 >= n) i999 = n - 1;
    int i95 = (int) (0.95 * n); if (i95 >= n) i95 = n - 1;
    s.p95_us = v[i95] / 1e3;
    s.p99_us = v[i99] / 1e3;
    double var = 0;
    for (int i = 0; i < n; i++) { double d = v[i] / 1e3 - s.mean_us; var += d * d; }
    s.stddev_us = n > 1 ? __builtin_sqrt(var / (n - 1)) : 0;
    s.p999_us = v[i999] / 1e3;
    return s;
}

static inline void print_stats_header(FILE* f)
{
    fprintf(f, "group,name,n,bytes,min_us,median_us,mean_us,p95_us,p99_us,p999_us,max_us,stddev_us\n");
}

static inline void print_stats_row(FILE* f, const char* group, const char* name, long bytes, stats_t s)
{
    fprintf(f, "%s,%s,%d,%ld,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", group, name, s.n, bytes,
            s.min_us, s.median_us, s.mean_us, s.p95_us, s.p99_us, s.p999_us, s.max_us, s.stddev_us);
}

#define DIE(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); exit(1); } while (0)

#endif
