#include "auto_tempo.h"
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

enum { HISTORY = 400, HOP = AUDIO_RATE / 100, ANALYSIS_STEP = 25,
       FIRST_LAG = 39, LAST_LAG = 63, LAGS = LAST_LAG - FIRST_LAG + 1,
       CLOCK_WRAP = HISTORY * 1000000u };
_Static_assert(sizeof(unsigned) == sizeof(float), "The ring stores float bits");
#ifdef STM32F746xx
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "The IRQ requires lock-free words");
#endif

/* Single IRQ producer. The clock wraps at an exact multiple of the ring length. */
static atomic_uint energy_ring[HISTORY], published;
static unsigned samples, write_slot;
static float z1, z2, bass_energy, wide_energy;

/* Foreground only. Use the same workspace for the ordered snapshot and flux. */
static float flux[HISTORY], score[LAGS], tracked, candidate;
static unsigned last_scan, available, votes, supported;

void auto_tempo_reset_tracking(void)
{
    last_scan = atomic_load_explicit(&published, memory_order_acquire);
    available = votes = supported = 0;
    tracked = candidate = 0;
}

void auto_tempo_init(void)
{
    atomic_init(&published, 0);
    samples = write_slot = 0;
    z1 = z2 = bass_energy = wide_energy = 0;
    auto_tempo_reset_tracking();
}

static void publish_energy(void)
{
    /* Reject treble-only transients. Both powers refer to the same 480 frames. */
    float e = bass_energy > 0.003f * wide_energy ? bass_energy / HOP : 0;
    unsigned bits;
    memcpy(&bits, &e, sizeof bits);
    atomic_store_explicit(&energy_ring[write_slot], bits, memory_order_relaxed);
    if (++write_slot == HISTORY) write_slot = 0;
    unsigned next = atomic_load_explicit(&published, memory_order_relaxed) + 1;
    atomic_store_explicit(&published, next == CLOCK_WRAP ? 0 : next, memory_order_release);
    bass_energy = wide_energy = 0;
    samples = 0;
}

void auto_tempo_input(const int16_t *input)
{
    /* Protect the previously supported polarity-inverted source. Normal stereo
       uses the mid channel. Switch to left only for near-total mid cancellation. */
    int mid = 0, side = 0;
    for (unsigned i = 0; i < BLOCK_WORDS; i += 16) {
        mid += abs(input[i] + input[i + 1]);
        side += abs(input[i] - input[i + 1]);
    }
    float right_weight = side > 32 * mid ? 0.0f : 0.5f;
    float left_weight = 1.0f - right_weight;
    unsigned left = BLOCK_FRAMES;
    while (left) {
        unsigned n = HOP - samples;
        if (n > left) n = left;
        for (unsigned i = 0; i < n; ++i, input += 2) {
            float x = left_weight * input[0] + right_weight * input[1];
            /* Butterworth biquad, 150 Hz at 48 kHz, transposed direct form II. */
            float b = 0.00009506003f * x;
            float y = b + z1;
            z1 = z2 + (2.0f * b + 1.97223373f * y);
            z2 = b - 0.97261397f * y;
            bass_energy += y * y;
            wide_energy += x * x;
        }
        samples += n;
        left -= n;
        if (samples == HOP) publish_energy();
    }
}

/* Average the spacing of matched onset crests across several beats. This
   refines a 10 ms bin, especially at an endpoint of the correlation search. */
static float refine_period(float lag)
{
    int last = HISTORY - 4;
    int first = last - (int)lroundf(lag);
    int anchor = first;
    for (int i = first + 1; i <= last; ++i)
        if (flux[i] > flux[anchor]) anchor = i;
    if (flux[anchor] < 0.5f) return lag;
    float sum_n = 0, sum_t = 0, sum_nt = 0, sum_nn = 0;
    int matches = 0;
    for (int beat = 0; ; ++beat) {
        int predicted = anchor - (int)lroundf(beat * lag);
        if (predicted < 26) break;
        int peak = predicted;
        for (int i = predicted - 3; i <= predicted + 3 && i <= last; ++i)
            if (flux[i] > flux[peak]) peak = i;
        if (flux[peak] < 0.35f) continue;
        float weight = 0, moment = 0;
        for (int offset = -2; offset <= 2; ++offset) {
            weight += flux[peak + offset];
            moment += offset * flux[peak + offset];
        }
        float t = peak + moment / weight;
        sum_n += beat; sum_nn += beat * beat;
        sum_t += t; sum_nt += beat * t;
        ++matches;
    }
    if (matches < 4) return lag;
    float refined = (sum_n * sum_t - matches * sum_nt) / (matches * sum_nn - sum_n * sum_n);
    return fabsf(refined - lag) <= 1.25f ? refined : lag;
}

static float estimate(void)
{
    float local = flux[0], recent_peak = 0;
    for (unsigned i = 0; i < HISTORY; ++i) {
        float energy = flux[i];
        float rise = (energy - 1.35f * local) / (local + 256.0f);
        flux[i] = i < 20 ? 0 : fminf(8, fmaxf(0, rise));
        local += 0.08f * (energy - local);
        if (i >= HISTORY - 75 && flux[i] > recent_peak) recent_peak = flux[i];
    }
    if (recent_peak < 0.5f) return 0;

    /* All lags see the same number of pairs. Keep the preference small enough
       that genuine tempos at either end still win. */
    float best = 0, mean = 0;
    unsigned peak = 0;
    for (unsigned k = 0; k < LAGS; ++k) {
        unsigned lag = FIRST_LAG + k;
        float xy = 0, xx = 0, yy = 0;
        for (unsigned i = LAST_LAG; i < HISTORY; ++i) {
            float x = flux[i], y = flux[i - lag];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        float corr = xy / sqrtf(xx * yy + 1e-8f);
        mean += corr;
        float bpm = 6000.0f / lag;
        float outside = fmaxf(0, fmaxf(110 - bpm, bpm - 145));
        score[k] = corr;
        float weighted = corr * (1 - 0.001f * outside);
        if (weighted > best) { best = weighted; peak = k; }
    }
    float height = score[peak];
    float confidence = (height - mean / LAGS) / fmaxf(height, 1e-6f);
    if (confidence < 0.38f || height < 0.33f) return 0;
    if (height < 0.47f && confidence < 0.62f) return 0;

    /* Fit three in-range bins, including a one-sided fit at each boundary. */
    unsigned center = peak == 0 ? 1 : (peak == LAGS - 1 ? LAGS - 2 : peak);
    float a = score[center - 1], b = score[center], c = score[center + 1];
    float curvature = 2 * (2 * b - a - c);
    float lag = (float)(FIRST_LAG + peak);
    if (curvature > 1e-5f) {
        float vertex = FIRST_LAG + center + (c - a) / curvature;
        lag += fmaxf(-0.5f, fminf(0.5f, vertex - lag));
    }
    lag = refine_period(lag);
    if (lag < 6000.0f / 155 - 0.25f || lag > 6000.0f / 95 + 0.25f) return 0;
    return fminf(155, fmaxf(95, 6000.0f / lag));
}

unsigned auto_tempo_poll(void)
{
    unsigned end = atomic_load_explicit(&published, memory_order_acquire);
    unsigned elapsed = end >= last_scan ? end - last_scan : CLOCK_WRAP - last_scan + end;
    if (elapsed < ANALYSIS_STEP) return supported;
    if (available < HISTORY) {
        available += elapsed < HISTORY - available ? elapsed : HISTORY - available;
        if (available < HISTORY) { last_scan = end; return 0; }
    }
    unsigned slot = end % HISTORY;
    for (unsigned i = 0; i < HISTORY; ++i) {
        unsigned bits = atomic_load_explicit(&energy_ring[slot], memory_order_relaxed);
        memcpy(&flux[i], &bits, sizeof bits);
        if (++slot == HISTORY) slot = 0;
    }
    /* A preempting publication during the snapshot makes it disposable. */
    atomic_thread_fence(memory_order_acquire);
    if (atomic_load_explicit(&published, memory_order_acquire) != end) return supported;
    last_scan = end;
    float bpm = estimate();
    if (!bpm) { votes = supported = 0; return 0; }
    if (!votes || fabsf(bpm - candidate) > 1.5f) {
        candidate = bpm;
        votes = 1;
        supported = 0;
        return 0;
    }
    candidate += 0.5f * (bpm - candidate);
    if (votes < 3) ++votes;
    if (votes < 3) return 0;
    tracked = tracked ? tracked + 0.25f * (candidate - tracked) : candidate;
    supported = (unsigned)lroundf(tracked * 10) * 10;
    return supported;
}
