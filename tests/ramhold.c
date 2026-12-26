// SPDX-License-Identifier: GPL-2.0-or-later
// Find the memory pages that make mistakes and keep them, so that no other program gets them (tools/ramhold).
// ramhold THREADS GIGABYTES SECONDS: tests, gives the good pages back, says "holding N pages", and waits to be ended.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define PAGE 4096
#define WORDS (PAGE / 8)
static size_t pages; static time_t end; static long errors, rounds, flips[64];
static uint64_t mix(uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; return x ^ x >> 33; }
struct part { uint64_t id; uint64_t *m; uint8_t *bad; };
static void *test(void *a)
{
    struct part *p = a;
    for (uint64_t r = 0; time(0) < end; r++) {
        uint64_t k = mix(p->id * 1000 + r);
        for (size_t i = 0; i < pages * WORDS; i++) p->m[i] = mix(i + k);
        for (int turn = 0; turn < 2; turn++)
            for (size_t g = 0; g < pages; g++) {
                int wrong = 0;
                for (size_t i = g * WORDS; i < (g + 1) * WORDS; i++) {
                    uint64_t w = turn ? ~mix(i + k) : mix(i + k), got = p->m[i];
                    if (got != w) { wrong = 1; __sync_fetch_and_add(&errors, 1); __sync_fetch_and_add(&flips[__builtin_ctzll(got ^ w)], 1); }
                    if (!turn) p->m[i] = ~w;
                }
                if (wrong && p->bad[g] < 255) p->bad[g]++;
            }
        __sync_fetch_and_add(&rounds, 1);
    }
    return 0;
}
int main(int c, char **v)
{
    if (c != 4) return 2;
    int n = atoi(v[1]); pthread_t t[64]; struct part p[64];
    if (n < 1 || n > 64) return 2;
    pages = (size_t)(atof(v[2]) * (1 << 30)) / PAGE / n; end = time(0) + atoi(v[3]);
    for (int i = 0; i < n; i++) {
        p[i].id = i; p[i].bad = calloc(pages, 1);
        p[i].m = mmap(0, pages * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p[i].m == MAP_FAILED || !p[i].bad) { perror("mmap"); return 2; }
        madvise(p[i].m, pages * PAGE, MADV_NOHUGEPAGE);
        pthread_create(&t[i], 0, test, &p[i]);
    }
    long held = 0, again = 0, loose = 0;
    for (int i = 0; i < n; i++) {
        pthread_join(t[i], 0);
        for (size_t g = 0; g < pages; g++) {
            char *at = (char *)p[i].m + g * PAGE;
            if (p[i].bad[g]) { held++; again += p[i].bad[g] > 1; loose += mlock(at, PAGE) != 0; }
            else { size_t from = g; while (g + 1 < pages && !p[i].bad[g + 1]) g++; munmap((char *)p[i].m + from * PAGE, (g - from + 1) * PAGE); }
        }
    }
    printf("%ld rounds, %ld errors in %ld pages, %ld of them wrong more than once; bits:", rounds, errors, held, again);
    for (int b = 0; b < 64; b++) if (flips[b]) printf(" %d(%ld)", b, flips[b]);
    printf("\nholding %ld pages, %ld not locked\n", held, loose); fflush(stdout);
    for (;;) pause();
}
