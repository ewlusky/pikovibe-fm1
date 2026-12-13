/* PIKOVIBE for the FM-1 - the speaker's voice (app/spk_voice.h) on the bench: what it promises, counted.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 *   spk_test        a line a promise ("ok ..." or "FAIL ..."), then how many held; exit 1 when one did not */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../app/spk_voice.h"

#define SR 44117.647f
static int fails, checks;
static void check(int ok, const char *what, double a, double b)
{
    checks++;
    if (!ok)
        fails++;
    printf("%s %s (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
}

static float buf[1 << 19];                 /* 11.9 s */

/* the gain in dB of a sine at f, amplitude amp, after t seconds (measured over the last half) */
static double gain_db(float f, float amp, float trim)
{
    spk_voice_t v;
    int n = (int)(0.6f * SR), i;
    double si = 0.0, so = 0.0;
    spk_voice_init(&v);
    v.trim_t = trim;
    for (i = 0; i < n; i++)
        buf[i] = amp * sinf(6.2831853f * f * (float)i / SR);
    spk_voice_block(&v, buf, n);
    for (i = n / 2; i < n; i++) {
        float x = amp * sinf(6.2831853f * f * (float)(i - SV_LOOK) / SR);
        si += (double)x * (double)x;
        so += (double)buf[i] * (double)buf[i];
    }
    return 10.0 * log10(so / si);
}

static float rnd(unsigned *s)
{
    *s = *s * 1664525u + 1013904223u;
    return (float)(*s >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

/* drums, far too loud: kicks at 60 Hz and noise hits, n samples into buf; -> the loudest sample after the voice (99 when
 * one is NaN) */
static float drums(spk_voice_t *v, int n)
{
    unsigned seed = 12345u;
    float top = 0.0f;
    int i;
    for (i = 0; i < n; i++) {
        float t = (float)(i % 11025) / SR, e = expf(-t * 30.0f);
        buf[i] = 0.9f * e * sinf(6.2831853f * 60.0f * t) + 1.2f * expf(-t * 80.0f) * rnd(&seed) * ((i / 11025) & 1 ? 1.0f : 0.3f);
    }
    spk_voice_block(v, buf, n);
    for (i = 0; i < n; i++) {
        float a = fabsf(buf[i]);
        if (!(a == a))
            top = 99.0f;
        else if (a > top)
            top = a;
    }
    return top;
}

int main(void)
{
    static const float F[] = { 100, 200, 300, 400, 590, 1000, 4000, 12000 };
    static const double WANT[] = { -27.55, -3.99, 4.90, 5.38, 1.99, 6.13, 6.97, 7.00 };   /* the design, +7 dB in */
    int i, k, n;
    double worst = 0.0;
    float top = 0.0f;
    spk_voice_t v;

    /* the curve: the high-pass, the bump's cut and the makeup, as designed (quiet: the limiter leaves it alone) */
    for (k = 0; k < 8; k++) {
        double g = gain_db(F[k], 0.02f, 1.0f), e = fabs(g - WANT[k]);
        if (e > worst)
            worst = e;
        printf("     %5.0f Hz: %+6.2f dB (designed %+6.2f)\n", (double)F[k], g, WANT[k]);
    }
    check(worst < 0.25, "the response is the designed one at 100 Hz to 12 kHz, within 0.25 dB (worst miss, -)", worst, 0.0);
    {
        double g = gain_db(1000.0f, 0.02f, 2.0f) - gain_db(1000.0f, 0.02f, 1.0f);
        check(fabs(g - 6.02) < 0.1, "a trim of 2 adds 6 dB once it has glided (dB, want)", g, 6.02);
    }

    /* the caller's ceiling (MASTER short of the top): the same drums pass far over SV_CEIL, never over it */
    spk_voice_init(&v);
    v.ceiling = 8.0f * SV_CEIL;
    top = drums(&v, (int)(6.0f * SR));
    check(top <= v.ceiling * 1.000001f && top > 1.5f * SV_CEIL, "a ceiling of the caller's, 8 times SV_CEIL: the drums pass far over SV_CEIL and never over it (max, ceiling)", (double)top, (double)v.ceiling);

    /* the drums under SV_CEIL: no sample goes over the ceiling, none is NaN */
    spk_voice_init(&v);
    top = drums(&v, (int)(6.0f * SR));
    check(top <= SV_CEIL * 1.000001f && top > 0.8f * SV_CEIL, "drums 9 dB over: the loudest sample is at the ceiling, never over (max, ceiling)", (double)top, (double)SV_CEIL);

    /* and the gain comes back: 0.5 s after the loud part, a quiet 1 kHz is at its full gain again */
    for (i = 0; i < (int)(0.6f * SR); i++)
        buf[i] = 0.02f * sinf(6.2831853f * 1000.0f * (float)i / SR);
    spk_voice_block(&v, buf, (int)(0.6f * SR));
    {
        double so = 0.0, si = 0.0;
        for (i = (int)(0.5f * SR); i < (int)(0.6f * SR); i++) {
            float x = 0.02f * sinf(6.2831853f * 1000.0f * (float)(i - SV_LOOK) / SR);
            so += (double)buf[i] * (double)buf[i];
            si += (double)x * (double)x;
        }
        check(fabs(10.0 * log10(so / si) - 6.13) < 0.2, "the limiter lets go: 0.5 s after the drums, 1 kHz is back at +6.13 dB (dB, want)", 10.0 * log10(so / si), 6.13);
    }

    /* an impulse comes out SV_LOOK samples late, and nothing before it */
    spk_voice_init(&v);
    for (i = 0; i < 4096; i++)
        buf[i] = i == 0 ? 0.5f : 0.0f;
    spk_voice_block(&v, buf, 4096);
    {
        int at = 0;
        float early = 0.0f, big = 0.0f;
        for (i = 0; i < 4096; i++) {
            if (i < SV_LOOK && fabsf(buf[i]) > early)
                early = fabsf(buf[i]);
            if (fabsf(buf[i]) > big) {
                big = fabsf(buf[i]);
                at = i;
            }
        }
        check(early < 1e-9f && at >= SV_LOOK && at < SV_LOOK + 8, "an impulse comes out 64 samples late (where, before it)", (double)at, (double)early);
    }

    /* ten seconds of silence: the filters' state stays clear of denormal numbers, the output stays silent */
    spk_voice_init(&v);
    n = (int)(10.0f * SR);
    for (i = 0; i < n; i++)
        buf[i] = i < 200 ? 0.3f : 0.0f;
    spk_voice_block(&v, buf, n);
    {
        int sub = 0;
        float loud = 0.0f;
        for (k = 0; k < 3; k++)
            for (i = 0; i < 2; i++)
                sub += fpclassify(v.z[k][i]) == FP_SUBNORMAL;
        for (i = n - 44100; i < n; i++)
            if (fabsf(buf[i]) > loud)
                loud = fabsf(buf[i]);
        check(sub == 0 && loud < 1e-10f, "after ten seconds of silence: no denormal state, the output silent (denormals, loudest)", (double)sub, (double)loud);
    }

    printf("%d of %d promises held\n", checks - fails, checks);
    return fails ? 1 : 0;
}
