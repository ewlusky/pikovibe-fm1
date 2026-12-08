/* PIKOVIBE for the FM-1 - the dice core (app/db_dice.h) on the bench: what it promises, counted.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   dicetest        a line a promise ("ok ..." or "FAIL ..."), then how many held; exit 1 when one did not */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/db_dice.h"

static int fails, checks;
static void check(int ok, const char *what, long a, long b)
{
    checks++;
    if (!ok)
        fails++;
    printf("%s %s (%ld, %ld)\n", ok ? "ok  " : "FAIL", what, a, b);
}
static long labs_(long v) { return v < 0 ? -v : v; }

int main(void)
{
    const uint32_t N = 200000u;
    uint32_t i, j, n, lane = dice_lane(0x1234abcdu, 7u), other = dice_lane(0x1234abcdu, 8u);
    long worst;

    /* ---- rolls: the same question has the same answer; another seed, lane, variation or step has another */
    {
        uint32_t same = 0, diff = 0;
        for (i = 0; i < 1000u; i++) {
            same += dice_roll(lane, i, i * 3u) == dice_roll(lane, i, i * 3u);
            diff += dice_roll(lane, i, 5u) != dice_roll(other, i, 5u);
            diff += dice_roll(lane, i, 5u) != dice_roll(lane, i + 1u, 5u);
            diff += dice_roll(lane, 5u, i) != dice_roll(lane, 5u, i + 1u);
            diff += dice_lane(i, 3u) != dice_lane(i + 1u, 3u);
        }
        check(same == 1000u && diff == 4000u, "a roll is the same when asked again, and another for another seed, lane, variation or step", (long)same, (long)diff);
    }
    /* every bit of a roll is a coin; steps in a row do not lean on each other */
    {
        long bit[32] = {0}, pair = 0;
        uint32_t prev = dice_roll(lane, 3u, 0u);
        for (i = 1; i <= N; i++) {
            uint32_t r = dice_roll(lane, 3u, i);
            for (j = 0; j < 32u; j++)
                bit[j] += (r >> j) & 1u;
            pair += ((r >> 31) == (prev >> 31));
            prev = r;
        }
        worst = 0;
        for (j = 0; j < 32u; j++)
            if (labs_(bit[j] - (long)N / 2) > worst)
                worst = labs_(bit[j] - (long)N / 2);
        check(worst < 1400, "each of a roll's 32 bits is set half the time", worst, (long)N / 2);              /* 6 sigma is 1342 */
        check(labs_(pair - (long)N / 2) < 1400, "a step's roll does not follow the step before", pair, (long)N / 2);
    }
    /* ---- chance: never at 0, always at 65536, and as often as asked between */
    {
        static const uint32_t P[5] = {0u, 16384u, 32768u, 49152u, 65536u};
        long got[5] = {0};
        int ok = 1;
        for (j = 0; j < 5u; j++)
            for (i = 0; i < N; i++)
                got[j] += dice_hit(lane, j, i, P[j]);
        for (j = 1; j < 4u; j++)
            ok &= labs_(got[j] - (long)(N / 4u * j)) < 1300;                                                  /* 6 sigma at a half */
        check(got[0] == 0 && got[4] == (long)N, "chance 0 never hits, chance 65536 always", got[0], got[4]);
        check(ok, "a quarter, a half and three quarters hit that often", got[1], got[3]);
    }
    /* two lanes of one seed are strangers */
    {
        long both = 0;
        for (i = 0; i < N; i++)
            both += dice_hit(lane, 0u, i, 32768u) && dice_hit(other, 0u, i, 32768u);
        check(labs_(both - (long)N / 4) < 1200, "two lanes hit together only as often as chance has it", both, (long)N / 4);
    }
    /* a pick is one of n, each as often as the others */
    {
        long cnt[7] = {0};
        int in = 1;
        for (i = 0; i < N; i++) {
            uint32_t p = dice_pick(lane, 9u, i, 7u);
            if (p > 6u)
                in = 0;
            else
                cnt[p]++;
        }
        worst = 0;
        for (j = 0; j < 7u; j++)
            if (labs_(cnt[j] - (long)N / 7) > worst)
                worst = labs_(cnt[j] - (long)N / 7);
        check(in && worst < 950, "a pick of seven is 0..6, each a seventh of the time", worst, (long)N / 7);
        check(dice_pick(lane, 1u, 1u, 1u) == 0u && dice_pick(lane, 1u, 2u, 65536u) < 65536u, "a pick of one is 0; of 65536, under it", 0, 0);
    }
    /* ---- thinning: the ranks are a shuffle, a density keeps exactly its count, and more density only adds */
    {
        int perm = 1, exact = 1, nested = 1, back = 1;
        long first[8] = {0};
        for (n = 1; n <= 32u; n++)
            for (j = 0; j < 200u; j++) {
                uint32_t seen = 0, a = j * 31u + n;
                for (i = 0; i < n; i++) {
                    uint32_t r = dice_rank(lane, a, i, n);
                    if (r >= n || (seen >> r & 1u))
                        perm = 0;
                    seen |= 1u << r;
                }
            }
        for (j = 0; j < 4000u; j++) {
            uint32_t d, was = 0, kept, cnt;
            for (d = 0; d <= 65536u; d += 4096u) {
                kept = 0;
                cnt = 0;
                for (i = 0; i < 8u; i++)
                    if (dice_keep(lane, j, i, 8u, d)) {
                        kept |= 1u << i;
                        cnt++;
                    }
                if (cnt != dice_count(8u, d))
                    exact = 0;
                if (was & ~kept)                                 /* something kept at less is gone at more */
                    nested = 0;
                was = kept;
            }
            kept = 0;                                            /* up to all of it and back down to a half: the same half */
            for (i = 0; i < 8u; i++)
                kept |= (uint32_t)dice_keep(lane, j, i, 8u, 32768u) << i;
            was = 0;
            for (i = 0; i < 8u; i++)
                was |= (uint32_t)(dice_rank(lane, j, i, 8u) < 4u) << i;
            if (kept != was)
                back = 0;
            for (i = 0; i < 8u; i++)
                first[i] += dice_rank(lane, j, i, 8u) == 0u;
        }
        worst = 0;
        for (i = 0; i < 8u; i++)
            if (labs_(first[i] - 500) > worst)
                worst = labs_(first[i] - 500);
        check(perm, "the ranks of n events are a shuffle of 0..n-1, for n 1 to 32", 0, 0);
        check(exact, "a density keeps exactly its count of the eight", 0, 0);
        check(nested, "more density only adds to what less already kept", 0, 0);
        check(back, "turned up and back, the same ones are there", 0, 0);
        check(worst < 130, "each of eight events is the first as often as the others", worst, 500);         /* 6 sigma is 126 */
        check(dice_count(8u, 0u) == 0u && dice_count(8u, 1u) == 1u && dice_count(8u, 16384u) == 2u && dice_count(8u, 32768u) == 4u &&
              dice_count(8u, 49152u) == 6u && dice_count(8u, 65535u) == 8u && dice_count(8u, 65536u) == 8u && dice_count(65535u, 65536u) == 65535u &&
              dice_count(65535u, 65535u) == 65535u && dice_count(0u, 65536u) == 0u,
              "a density's count: none at 0, one at the least, a quarter, a half, three quarters, all", (long)dice_count(8u, 16384u), (long)dice_count(8u, 49152u));
    }
    /* ---- repeating: a variation is held for its cycles */
    check(dice_var(0u, 2u) == 0u && dice_var(1u, 2u) == 0u && dice_var(2u, 2u) == 1u && dice_var(7u, 4u) == 1u && dice_var(8u, 4u) == 2u &&
          dice_var(5u, 1u) == 5u && dice_var(5u, 0u) == 5u, "a variation held two cycles plays 0 0 1 1; held one, or none, each cycle is its own", 0, 0);
    /* ---- wandering: in range, at its marks on the marks, no jumps, the same when asked again, and not stuck */
    {
        uint32_t lo = 65535u, hi = 0u, prev = dice_drift(lane, 0u), v;
        int marks = 1, again = 1;
        long sum = 0;
        worst = 0;
        for (i = 1; i <= 256u * 2000u; i++) {
            v = dice_drift(lane, i);
            if (v < lo)
                lo = v;
            if (v > hi)
                hi = v;
            if (labs_((long)v - (long)prev) > worst)
                worst = labs_((long)v - (long)prev);
            if ((i & 255u) == 0u && v != dice_u16(lane, 0x64726966u, i >> 8))
                marks = 0;
            if ((i & 1023u) == 0u && v != dice_drift(lane, i))
                again = 0;
            sum += (long)v;
            prev = v;
        }
        check(hi <= 65535u && lo < 2000u && hi > 63000u, "the wanderer stays within 0..65535 and uses all of it", (long)lo, (long)hi);
        check(marks && again, "it is at each mark on the mark, and the same when asked again", 0, 0);
        check(worst < 390, "it never jumps: at most a 170th of the range in a 256th of a move", worst, 390);  /* 65535 * 1.5 / 256 = 384 */
        check(labs_(sum / (256L * 2000L) - 32768L) < 1300, "its mean is the middle", sum / (256L * 2000L), 32768);
    }
    /* ---- finds: the newest first, sixteen of them, the same one twice in a row counted once */
    {
        dice_finds_t f;
        uint32_t s = 0;
        int ok = 1;
        memset(&f, 0, sizeof f);
        ok &= !dice_find_get(&f, 0u, &s);
        for (i = 1; i <= 20u; i++) {
            dice_find_put(&f, i * 1000u);
            dice_find_put(&f, i * 1000u);
        }
        ok &= f.n == DICE_FINDS;
        for (i = 0; i < DICE_FINDS; i++)
            ok &= dice_find_get(&f, i, &s) && s == (20u - i) * 1000u;
        ok &= !dice_find_get(&f, DICE_FINDS, &s);
        check(ok, "the finds: the last sixteen, newest first, one put twice in a row kept once", (long)f.n, (long)s);
    }
    printf("dicetest: %d of %d held\n", checks - fails, checks);
    return fails ? 1 : 0;
}
