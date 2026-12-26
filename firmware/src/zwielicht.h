/* SPDX-License-Identifier: GPL-3.0-only */
/* ZWIELICHT's sound. Everything here runs in the audio interrupt (or is set up for it by the main loop).
 *
 *   UNDERTONES    a key plays one high note, and under it up to four UNDERTONES: that note's frequency divided by a whole
 *                 number, 1 to 16 (overtones are multiplied; these go the other way). Undertones 4, 5 and 6 together
 *                 are always a minor chord. The idea is Friedrich Trautwein's and Oskar Sala's (the Mixtur-Trautonium).
 *   A / B         two sets of four. SEL slides from one to the other (SLIDE) while the notes sound.
 *   MIRROR        while SEL is held, every division becomes a multiplication: the undertones slide up into overtones,
 *                 moved down by octaves so they stay where they were. The minor chord opens into a major one.
 *   A VOICE       five of them, five oscillators each (the four tones and the NOTE itself): four for the keys, one for
 *                 the SEQ, which never starts again: it slides from chord to chord. No tone is ever restarted while it
 *                 sounds; pitches slide, loudnesses fade.
 *   THE ARP       a wave that runs through the tones of every voice, bringing one after another forward (RATE, BLEND,
 *                 DEPTH, ORDER). It plays no notes: the chord sounds on underneath.
 *   THE FORMANTS  as in the Trautonium: two resonances after everything (COLOUR moves them, FORMANT brings them out),
 *                 then a soft low-pass (BRIGHT).
 *   THE SPACE     ENSEMBLE (two slowly moving taps), a reverb and a tempo echo. THE LIMITER last.
 *
 * Every number is an integer (no FPU): pitches in semitones, Q16 where they slide, Q8 where they are read; levels Q15
 * (32768 = 1.0). The control rate is a block of 16 frames; the oscillators run at the full 44.1 kHz. */
#include "zwielicht_tables.h"

static int32_t bend_q12(void);                  /* (MIDI pitch bend: kit_midi.h) */
#define SUB 16u
#define Q15 32767
#define NK 4u                                   /* voices for the keys */
#define NV 5u                                   /* and the SEQ's, the last */
#define V_SEQ 4u
#define TONES 4u
#define NP 5u                                   /* oscillators a voice: the four tones, the NOTE */
#define DIV_MAX 16u
#define ECHO_N 65536u                           /* 1.49 s */
#define LEVEL_Q15 13000                         /* (set by the sound check: a pad at about the others' loudness) */
#define QUARTER_TURN 0x40000000u

#ifdef DINGHY_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t cosq(uint32_t ph) { return sinq(ph + QUARTER_TURN); }
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t softq(int32_t v)          /* tanh-like, Q15 in (+-4.0 = +-131072) -> Q15 out (+-32767) */
{
    v = clampi(v, -131072, 131071) + 131072;
    uint32_t i = (uint32_t)v >> 8, f = (uint32_t)v & 255u;
    int32_t a = soft_tab[i], b = soft_tab[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 8);
}
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }   /* 0..65535 */

static uint32_t pitch_inc(int32_t p)            /* a pitch (Q8 semitones) -> the phase step a 44.1 kHz frame */
{
    p = clampi(p, 0, 135 * 256);
    uint32_t oct = (uint32_t)p / 3072u, r = (uint32_t)p - oct * 3072u, i = r >> 2, f = r & 3u;
    uint32_t a = exp2_q30[i], ratio = a + (((exp2_q30[i + 1u] - a) * f) >> 2);
    return (uint32_t)(((uint64_t)INC_NOTE0 * ratio) >> 30) << oct;
}
static uint32_t pitch_hz_q8(int32_t p)          /* a pitch -> Hz (Q8) */
{
    p = clampi(p, 0, 127 * 256 + 255);
    uint32_t n = (uint32_t)p >> 8, f = (uint32_t)p & 255u;
    return (uint32_t)(((uint64_t)hz_q8[n] * exp2_q30[f >> 2]) >> 30);
}


/* ============================================================================ the main loop's settings (published) */
enum { LT_VIBRATO, LT_COLOUR, LT_BALANCE, LT_VOLUME, LFO_TARGETS };
static const char *const lfo_target_names[LFO_TARGETS] = {"VIBRATO", "COLOUR", "BALANCE", "VOLUME"};
enum { LS_SINE, LS_TRIANGLE, LS_SQUARE, LS_RANDOM, LFO_SHAPES };
static const char *const lfo_shape_names[LFO_SHAPES] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};

/* a set of tones: how far each lies from the note (Q16 semitones), as undertones [0] and mirrored [1]; which are on */
typedef struct { int32_t off[2][TONES]; uint32_t mask; } tones_t;
static tones_t set_ab[2];                       /* A, B */
static volatile uint32_t w_side, w_mirror;      /* which one the keys play; MIRROR held */
static volatile int32_t w_slide_q24 = 1 << 24, w_glide_q24 = 1 << 24, w_seqglide_q24 = 1 << 24;   /* the way a block */
static volatile int32_t w_note_q15, w_balance, w_width_q15, w_drift;   /* balance: -Q15 .. Q15 (+ the low tones) */
/* the wave: WAVE between TRIANGLE, SAW and PULSE. Mixed by the main loop into the copy the audio is not reading */
static int16_t wv_buf[2][WV_LEVELS * WV_LEN] POOL;
static volatile uint32_t wv_ix;
static void wave_build(uint32_t w)              /* 0..100 */
{
    int16_t *d = wv_buf[(wv_ix + 1u) & 1u];
    uint32_t s = w < 50u ? 0u : 1u, n = WV_LEVELS * WV_LEN;
    int32_t f = (int32_t)(w - s * 50u) * 256 / 50;
    const int16_t *a = &shapes[s * n], *b = &shapes[(s + 1u) * n];
    for (uint32_t i = 0; i < n; i++) d[i] = (int16_t)(a[i] + (((b[i] - a[i]) * f) >> 8));
    wv_ix++;
}
/* the formants */
static volatile int32_t w_colour = 50, w_formant_q15 = 16000, w_bright = 300;
/* the loudness */
static volatile int32_t a_step = 8000, a_fall = 16000000, a_sus = 24000, a_rel = 16000000;
static volatile uint32_t latch_on;              /* hold ARP: the notes let go keep sounding */
/* LFO, FX */
static volatile uint32_t lfo_inc, lfo_on_now;
static volatile int32_t lfo_depth_q15, lfo_target, lfo_shape;
static volatile int32_t rev_size_q15 = 16000, rev_mix_q15 = 9000, ens_q15;
static volatile int32_t echo_len = 22050, echo_fb_q15, echo_mix_q15;
static volatile uint32_t fx_bpm = 120;

/* for the screen */
static volatile int32_t p_pitch_pub[NV][NP];    /* each oscillator's pitch now (Q8) */
static volatile int32_t p_lev_pub[NV][NP];      /* and its loudness (Q15) */
static volatile int32_t v_env_pub[NV];
static volatile int32_t newest_pub = -1;        /* the newest voice sounding (a key's before the SEQ's) */
static volatile int32_t out_lev_pub, lim_pub = Q15;
static volatile uint32_t lfo_ph_pub;

/* ======================================================================================= the notes (queue) */
enum { EV_OFF, EV_ON, EV_ALL_OFF, EV_DROP };    /* (DROP: the latched ones end) */
typedef struct { uint8_t type, note; int16_t pitch; } nev_t;   /* pitch Q8 (the scale already in it) */
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void ev_send(uint8_t type, uint8_t note, int32_t pitch)   /* (the main loop) */
{
    if (nq_w - nq_r >= NQ) return;
    nev_t e = {type, note, (int16_t)pitch};
    nq[nq_w % NQ] = e;
    nq_w++;
}

/* ============================================================================================== the voices */
enum { ST_IDLE, ST_ATTACK, ST_DECAY, ST_RELEASE };
typedef struct {
    uint32_t ph[NP];
    int32_t p[NP];                              /* each oscillator's pitch as it slides (Q16) */
    int32_t g[NP];                              /* its loudness as it fades (Q15) */
    int32_t amp[NP];                            /* as the last block left it */
    int32_t pitch;                              /* the note (Q8) */
    int32_t env;
    uint32_t age;
    uint8_t stage, note, gate, held;            /* held: let go while LATCH was on */
} voice_t;
static voice_t vo[NV];
static uint32_t v_age;
static int32_t last_p[NP];                      /* where the last note's oscillators stood (GLIDE starts there) */
static uint8_t last_ok;
static uint32_t arp_pos_q24;                    /* the ARP's wave: where it is, in tones (Q24) */

static const tones_t *tones_of(uint32_t v);
static int32_t tone_target(uint32_t v, uint32_t i)   /* where an oscillator is going (Q16) */
{
    int32_t p = vo[v].pitch << 8;
    if (i >= TONES) return p;
    return p + tones_of(v)->off[w_mirror & 1u][i];
}
static uint32_t any_sounding(void) { for (uint32_t i = 0; i < NV; i++) if (vo[i].stage != ST_IDLE) return 1; return 0; }

static void voice_start(uint32_t k, int32_t pitch, uint32_t from_last)
{
    voice_t *v = &vo[k];
    uint32_t fresh = v->stage == ST_IDLE;
    if (!clk_run && !any_sounding()) arp_pos_q24 = 0;
    v->pitch = clampi(pitch, 24 * 256, 120 * 256);
    for (uint32_t i = 0; i < NP; i++) {
        if (from_last && last_ok) v->p[i] = last_p[i];
        else if (fresh || k != V_SEQ) v->p[i] = tone_target(k, i);
        if (fresh) { v->ph[i] = (uint32_t)i * 0x2B3C4D5Eu; v->g[i] = 0; v->amp[i] = 0; }
    }
    v->gate = 1;
    v->held = 0;
    v->stage = ST_ATTACK;
    v->age = ++v_age;
}
static void voice_on(uint8_t note, int32_t pitch)
{
    uint32_t pick = NK, oldest = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < NK; i++)          /* the same note again: that voice */
        if (vo[i].stage != ST_IDLE && vo[i].note == note) { pick = i; break; }
    if (pick == NK)
        for (uint32_t i = 0; i < NK; i++) if (vo[i].stage == ST_IDLE) { pick = i; break; }
    if (pick == NK)                             /* none free: the oldest let go, else the oldest */
        for (uint32_t pass = 0; pass < 2u && pick == NK; pass++)
            for (uint32_t i = 0; i < NK; i++)
                if ((pass || !vo[i].gate) && vo[i].age < oldest) { oldest = vo[i].age; pick = i; }
    vo[pick].note = note;
    voice_start(pick, pitch, w_glide_q24 < (1 << 24));
    for (uint32_t i = 0; i < NP; i++) last_p[i] = tone_target(pick, i);
    last_ok = 1;
}
static void voice_off(uint8_t note, uint32_t keep)
{
    for (uint32_t i = 0; i < NK; i++) {
        voice_t *v = &vo[i];
        if (!v->gate || v->note != note) continue;
        v->gate = 0;
        if (keep) v->held = 1; else v->stage = ST_RELEASE;
    }
}
static void voices_drop(void)
{
    for (uint32_t i = 0; i < NK; i++) if (vo[i].held) { vo[i].held = 0; if (vo[i].stage != ST_IDLE) vo[i].stage = ST_RELEASE; }
}
static void voices_all_off(void)
{
    for (uint32_t i = 0; i < NK; i++) { vo[i].gate = 0; vo[i].held = 0; if (vo[i].stage != ST_IDLE) vo[i].stage = ST_RELEASE; }
}

/* ============================================================================================== the ARP
 * A wave through the tones: each is loudest when the wave is on it, and falls away to both sides. BLEND: how wide the
 * wave is (narrow: one tone after another; wide: they run into each other). DEPTH: how far the others drop back. */
enum { AO_DOWN, AO_UP, AO_BOTH, ARP_ORDERS };
static const char *const arp_order_names[ARP_ORDERS] = {"DOWN", "UP", "DOWN UP"};
static const uint8_t arp_ticks[] = {96, 72, 48, 36, 24, 16, 12, 8, 6};   /* a tone, in ticks of 24 a quarter */
static const char *const arp_rate_names[] = {"1 BAR", "1/2 D", "1/2", "1/4 D", "1/4", "1/4 T", "1/8", "1/8 T", "1/16"};
#define ARP_RATES (sizeof arp_ticks)
static volatile uint32_t arp_on, arp_rate = 4, arp_order;
static volatile int32_t arp_wide_q8 = 256, arp_depth_q15;
static uint32_t arp_seen_tick, arp_in_tick;

static uint32_t arp_period(uint32_t n, uint32_t order) { return n < 2u ? 1u : order == AO_BOTH ? 2u * n - 2u : n; }
/* how loud the tone of rank r (0 = the highest of n) is with the wave at pos (Q8 tones): Q15 */
static int32_t arp_weight(uint32_t r, uint32_t n, int32_t pos_q8, uint32_t order, int32_t wide_q8)
{
    int32_t per = (int32_t)arp_period(n, order) * 256;
    int32_t at = (int32_t)(order == AO_UP ? n - 1u - r : r) * 256, best = per;
    for (uint32_t k = 0; k < (order == AO_BOTH ? 2u : 1u); k++) {
        int32_t d = pos_q8 - at;
        if (d < 0) d = -d;
        if (d > per - d) d = per - d;
        if (d < best) best = d;
        at = per - at;                          /* (DOWN UP: the way back) */
    }
    if (best >= wide_q8) return 0;
    int32_t c = cosq((uint32_t)best * (QUARTER_TURN / (uint32_t)wide_q8));
    return mul15(c, c);
}
static void arp_move(uint32_t n)                /* (the wave's place: pos_q24 / 2^24 tones, wrapped at 12: 2, 3, 4, 6) */
{
    uint32_t ticks = arp_ticks[arp_rate % ARP_RATES], bpm = fx_bpm ? fx_bpm : 120u;
    uint32_t inc = (1u << 24) / (110250u * ticks / bpm);    /* a frame: 44100 x 60 / 24 / bpm x ticks frames a tone */
    if (clk_run) {                              /* on the clock's ticks, and between them */
        if (clk_tick != arp_seen_tick) { arp_seen_tick = clk_tick; arp_in_tick = 0; } else arp_in_tick += n;
        uint32_t whole = ((clk_tick % (ticks * 12u)) << 13) / ticks << 11, part = arp_in_tick * inc, most = (1u << 24) / ticks;
        arp_pos_q24 = whole + (part < most ? part : most);
    } else {
        arp_pos_q24 += inc * n;
        if (arp_pos_q24 >= 12u << 24) arp_pos_q24 -= 12u << 24;
    }
}

/* ============================================================================================== the SEQ
 * A row of up to eight chords, each as long as it was held: a note, its four undertones, a length in beats. One voice
 * plays them; it never starts again, it slides (GLIDE). */
#define CHORDS 8u
#define BEATS_MAX 32u
typedef struct { uint8_t note, beats, div[TONES]; } chord_t;
static struct { chord_t c[CHORDS]; uint8_t n; } seq;     /* (the main loop writes; the ISR reads) */
static tones_t seq_tones[CHORDS];               /* (worked out by the main loop) */
static volatile uint32_t seq_speed = 1;         /* 0 half, 1 as played, 2 double */
static volatile int32_t seq_at_pub = -1;        /* the chord sounding */
static volatile uint32_t seq_where_pub;         /* the place in the row, in ticks */
static uint32_t seq_now;
static int32_t seq_pitch_of(uint8_t note);      /* (the scale: dinghy.c) */
static const tones_t *tones_of(uint32_t v) { return v == V_SEQ ? &seq_tones[seq_now % CHORDS] : &set_ab[w_side & 1u]; }

static void seq_block(void)
{
    voice_t *v = &vo[V_SEQ];
    uint32_t n = seq.n, total = 0;
    for (uint32_t i = 0; i < n; i++) total += seq.c[i].beats * 24u;
    if (!clk_run || !total) {
        if (v->gate) { v->gate = 0; v->stage = ST_RELEASE; }
        seq_at_pub = -1;
        return;
    }
    uint32_t t = seq_speed == 0 ? clk_tick >> 1 : seq_speed == 2 ? clk_tick << 1 : clk_tick, k = 0;
    t %= total;
    seq_where_pub = t;
    while (k + 1u < n && t >= seq.c[k].beats * 24u) t -= seq.c[k].beats * 24u, k++;
    seq_now = k;
    if (!v->gate) voice_start(V_SEQ, seq_pitch_of(seq.c[k].note), 0);
    v->pitch = clampi(seq_pitch_of(seq.c[k].note), 24 * 256, 120 * 256);
    seq_at_pub = (int32_t)k;
}

/* ============================================================================================== the LFO */
static uint32_t lfo_ph, lfo_rnd = 0x1234567u;
static int32_t lfo_hold, lfo_prev_half;
static int32_t lfo_value(uint32_t ph)           /* -32767 .. 32767 */
{
    switch (lfo_shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM:
        if ((int32_t)(ph >> 31) != lfo_prev_half) { lfo_prev_half = (int32_t)(ph >> 31); lfo_hold = (int32_t)rnd_next(&lfo_rnd) - 32768; }
        return lfo_hold;
    default: return sinq(ph);
    }
}

/* ============================================================================================== the space */
#define RV_C 4u
#define RV_A 4u
static const uint16_t rv_comb_len[RV_C] = {3203, 3407, 2957, 3613};
static const uint16_t rv_ap_len[RV_A] = {556, 441, 579, 337};
static int16_t rv_comb[RV_C][4096] POOL;
static int16_t rv_ap[RV_A][1024] POOL;
static uint32_t rv_w;
static int32_t rv_lp[RV_C];
static int16_t echo_buf[ECHO_N] POOL;
static uint32_t echo_w;
static int32_t echo_lp;

static inline int32_t allpass(uint32_t i, int32_t x)
{
    uint32_t L = rv_ap_len[i];
    int32_t d = rv_ap[i][(rv_w - L) & 1023u];
    int32_t v = x + (d >> 1);
    rv_ap[i][rv_w & 1023u] = (int16_t)clampi(v, -32767, 32767);
    return d - (v >> 1);
}
#define ENS_N 2048u
static int16_t ens_buf[ENS_N] POOL;
static uint32_t ens_w, ens_ph[2];
static inline int32_t ens_tap(uint32_t d_q8)    /* the ensemble's line, d_q8 / 256 samples ago */
{
    uint32_t i = ens_w - (d_q8 >> 8);
    int32_t a = ens_buf[i & (ENS_N - 1u)], b = ens_buf[(i - 1u) & (ENS_N - 1u)];
    return a + (((b - a) * (int32_t)(d_q8 & 255u)) >> 8);
}

/* ================================================================================================ the block */
static const int16_t tone_pan[NP] = {-28000, 14000, -14000, 28000, 0};
static struct { int32_t lo[2], bp[2], dark, lp[2]; } fm[2];      /* the formants' memory, left and right */
static int32_t out_dc[2], lim_env;
static uint32_t drift_ph[NV][NP];
static int32_t dens_now = Q15;

static void zwielicht_block(int32_t *out, uint32_t frames)
{
    while (nq_r != nq_w) {
        nev_t e = nq[nq_r % NQ];
        nq_r++;
        switch (e.type) {
        case EV_ON: voice_on(e.note, e.pitch); break;
        case EV_OFF: voice_off(e.note, latch_on); break;
        case EV_DROP: voices_drop(); break;
        default: voices_all_off(); break;
        }
    }
    if (!latch_on) voices_drop();
    int32_t bend = bend_q12() >> 4;             /* (MIDI pitch bend, Q8) */

    for (uint32_t b = 0; b < frames; b += SUB) {
        uint32_t n = frames - b < SUB ? frames - b : SUB;
        seq_block();
        arp_move(n);

        lfo_ph += lfo_inc * n;
        lfo_ph_pub = lfo_ph;
        int32_t lfo = lfo_on_now ? mul15(lfo_value(lfo_ph), lfo_depth_q15) : 0;
        int32_t l_vib = 0, l_col = 0, l_bal = 0, l_vol = 0;
        switch (lfo_target) {
        case LT_VIBRATO: l_vib = (lfo * 64) >> 15; break;            /* (a quarter of a semitone either way) */
        case LT_COLOUR: l_col = (lfo * 50) >> 7; break;              /* (half the knob either way, Q8) */
        case LT_BALANCE: l_bal = lfo; break;
        default: l_vol = (lfo_depth_q15 - lfo) >> 1; break;          /* (down from full, never up) */
        }

        int32_t mixl[SUB] = {0}, mixr[SUB] = {0};
        const int16_t *wv = wv_buf[wv_ix & 1u];
        int32_t newest = -1, bal = clampi(w_balance + l_bal, -Q15, Q15), width = w_width_q15, dens = 0;
        uint32_t newest_age = 0;
        for (uint32_t k = 0; k < NV; k++) {
            voice_t *v = &vo[k];
            switch (v->stage) {
            case ST_ATTACK: v->env += a_step; if (v->env >= Q15) { v->env = Q15; v->stage = ST_DECAY; } break;
            case ST_DECAY: v->env = a_sus + (int32_t)(((int64_t)(v->env - a_sus) * (a_fall >> 9)) >> 15); break;
            case ST_RELEASE:
                v->env = (int32_t)(((int64_t)v->env * (a_rel >> 9)) >> 15);
                if (v->env < 16) { v->env = 0; v->stage = ST_IDLE; }
                break;
            default: v->env = 0; break;
            }
            v_env_pub[k] = v->env;
            if (v->stage == ST_IDLE && !(v->amp[0] | v->amp[1] | v->amp[2] | v->amp[3] | v->amp[4])) continue;
            if (v->stage != ST_IDLE && (k != V_SEQ || newest < 0) && v->age >= newest_age) { newest_age = v->age; newest = (int32_t)k; }
            dens += v->env;

            /* where each oscillator goes, and how loud: BALANCE and the ARP's wave go by the tones' order, high to low */
            const tones_t *tn = tones_of(k);
            uint32_t mask = tn->mask, on = 0;
            int32_t to[NP], env = l_vol ? mul15(v->env, Q15 - l_vol) : v->env;
            for (uint32_t i = 0; i < NP; i++) to[i] = tone_target(k, i);
            for (uint32_t i = 0; i < TONES; i++) on += mask >> i & 1u;
            int32_t slide = k == V_SEQ ? (w_mirror ? w_slide_q24 : w_seqglide_q24) : w_slide_q24;
            if (k != V_SEQ && w_glide_q24 < slide) slide = w_glide_q24;
            uint32_t aper = arp_period(on, arp_order);
            int32_t apos = (int32_t)((arp_pos_q24 >> 16) % (aper * 256u));
            for (uint32_t i = 0; i < NP; i++) {
                int32_t d = to[i] - v->p[i], st = (int32_t)(((int64_t)d * slide) >> 24);
                if (slide >= 1 << 24 || (d < 80 && d > -80)) v->p[i] = to[i];
                else v->p[i] += st ? st : d > 0 ? 1 : -1;
                int32_t want;
                if (i == TONES) want = w_note_q15;
                else if (!(mask >> i & 1u)) want = 0;
                else {
                    uint32_t r = 0;             /* its rank among those that are on: 0 the highest */
                    for (uint32_t j = 0; j < TONES; j++)
                        if (j != i && (mask >> j & 1u) && (to[j] > to[i] || (to[j] == to[i] && j < i))) r++;
                    int32_t low = on > 1u ? (int32_t)r * Q15 / (int32_t)(on - 1u) : Q15 / 2;   /* 0 high .. Q15 low */
                    want = 26000 - mul15(bal > 0 ? mul15(bal, Q15 - low) : mul15(-bal, low), 24000);
                    if (arp_on) {
                        int32_t w = arp_weight(r, on, apos, arp_order, arp_wide_q8);
                        want = mul15(want, Q15 - arp_depth_q15 + mul15(w, arp_depth_q15) * 3 / 2);
                    }
                }
                v->g[i] += (want - v->g[i]) >> 4;
                if (want - v->g[i] < 16 && v->g[i] - want < 16) v->g[i] = want;
                drift_ph[k][i] += (3000u + (k * NP + i) * 397u) * n;                          /* (0.03 .. 0.13 Hz) */
                int32_t p = (v->p[i] >> 8) + l_vib + bend + ((sinq(drift_ph[k][i]) * w_drift) >> 15);
                p_pitch_pub[k][i] = p;
                int32_t amp = mul15(env, v->g[i]);
                p_lev_pub[k][i] = amp;
                int32_t a0 = v->amp[i], da = (amp - a0) / (int32_t)SUB;
                v->amp[i] = amp;
                if (!a0 && !amp) continue;
                uint32_t inc = pitch_inc(p), ph = v->ph[i];
                int32_t lv = clampi((p - 43 * 256) / 3072 + (p >= 43 * 256), 0, (int32_t)WV_LEVELS - 1);
                const int16_t *w = wv + (uint32_t)lv * WV_LEN;
                int32_t pan = mul15(tone_pan[i], width), gl = (Q15 - pan) >> 1, gr = (Q15 + pan) >> 1;
                for (uint32_t s = 0; s < n; s++) {
                    ph += inc;
                    uint32_t j = ph >> 23;
                    int32_t x0 = w[j], x1 = w[(j + 1u) & (WV_LEN - 1u)];
                    int32_t x = x0 + (((x1 - x0) * (int32_t)(ph >> 15 & 255u)) >> 8);
                    x = (x * (a0 >> 3)) >> 12;  /* (Q15 x Q12) */
                    a0 += da;
                    mixl[s] += (x * (gl >> 2)) >> 13;
                    mixr[s] += (x * (gr >> 2)) >> 13;
                }
                v->ph[i] = ph;
            }
        }
        newest_pub = newest;

        /* ---- one chord fills the room; more of them are taken down together, slowly (a pad, not a pile) */
        int32_t dg = dens <= Q15 ? Q15 : (int32_t)((uint32_t)Q15 * 24576u / (uint32_t)(24576 + ((dens - Q15) >> 2)));
        dens_now += (dg - dens_now) >> 7;

        /* ---- the formants' numbers */
        int32_t col = clampi(w_colour * 256 + l_col, 0, 100 * 256);                     /* Q8 of the knob */
        int32_t c1 = 59 * 256 + col * 24 / 100, c2 = 79 * 256 + col * 21 / 100;         /* 250..1000, 780..2600 Hz */
        int32_t f1 = (int32_t)((pitch_hz_q8(c1) * 597u) >> 15), f2 = (int32_t)((pitch_hz_q8(c2) * 597u) >> 15);
        int32_t fq = w_formant_q15, q1 = 42000 - mul15(fq, 30000), dry = 25000 - mul15(fq, 17000), pk = mul15(fq, 30000);
        int32_t kb = (int32_t)(lp_k[clampi(w_bright, 0, 4 * 136)] >> 1);
        int32_t kd = 6800;                      /* (the dry way: a soft roll-off from 1.6 kHz) */

        int32_t rsize = rev_size_q15, rmix = rev_mix_q15;
        int32_t rfb = 22938 + (int32_t)(((int64_t)rsize * 8900) >> 15);
        int32_t rdamp = 9000 + (int32_t)(((int64_t)(Q15 - rsize) * 12000) >> 15);
        uint32_t rlen[RV_C];
        for (uint32_t c = 0; c < RV_C; c++) rlen[c] = 900u + (uint32_t)(((uint64_t)(rv_comb_len[c] - 900u) * (uint32_t)rsize) >> 15);
        uint32_t elen = (uint32_t)clampi(echo_len, 64, (int32_t)ECHO_N - 4);
        int32_t efb = echo_fb_q15, emix = echo_mix_q15, ens = ens_q15;
        ens_ph[0] += 48000u * n;                /* (0.49 and 0.31 Hz) */
        ens_ph[1] += 30500u * n;
        uint32_t ed[2];
        for (uint32_t c = 0; c < 2u; c++) {
            int32_t m = (c ? cosq(ens_ph[0]) : sinq(ens_ph[0])) + (c ? -sinq(ens_ph[1]) : sinq(ens_ph[1]));   /* +-2 */
            ed[c] = (uint32_t)(620 * 256 + ((m >> 2) * 210 >> 6));     /* 14 ms, +-2.4 */
        }
        static uint32_t ed0[2] = {620u * 256u, 620u * 256u};

        for (uint32_t s = 0; s < n; s++) {
            int32_t o[2], in[2] = {mul15(mixl[s], dens_now), mul15(mixr[s], dens_now)};
            for (uint32_t c = 0; c < 2u; c++) {
                int32_t x = in[c];
                fm[c].dark += mul15(x - fm[c].dark, kd);
                fm[c].lo[0] += mul15(f1, fm[c].bp[0]);
                fm[c].bp[0] += mul15(f1, x - fm[c].lo[0] - mul15(q1, fm[c].bp[0]));
                fm[c].lo[1] += mul15(f2, fm[c].bp[1]);
                fm[c].bp[1] += mul15(f2, x - fm[c].lo[1] - mul15(q1, fm[c].bp[1]));
                int32_t y = mul15(fm[c].dark, dry) + mul15(mul15(q1, fm[c].bp[0]) + (mul15(q1, fm[c].bp[1]) * 3 >> 2), pk) * 2;
                fm[c].lp[0] += mul15(y - fm[c].lp[0], kb);
                fm[c].lp[1] += mul15(fm[c].lp[0] - fm[c].lp[1], kb);
                o[c] = fm[c].lp[1];
            }
            /* the ensemble */
            int32_t dry_m = (o[0] + o[1]) >> 1;
            ens_buf[ens_w & (ENS_N - 1u)] = (int16_t)clampi(dry_m, -32767, 32767);
            if (ens) {
                for (uint32_t c = 0; c < 2u; c++) {
                    int32_t t = ens_tap((uint32_t)((int32_t)ed0[c] + ((int32_t)(ed[c] - ed0[c]) * (int32_t)s) / (int32_t)SUB));
                    o[c] = o[c] - (mul15(o[c], ens) >> 2) + mul15(t, ens);
                }
            }
            ens_w++;
            int32_t snd = (o[0] + o[1]) >> 1;
            /* the reverb */
            int32_t rin = snd >> 2, racc = 0;
            for (uint32_t c = 0; c < RV_C; c++) {
                int32_t d = rv_comb[c][(rv_w - rlen[c]) & 4095u];
                rv_lp[c] += (int32_t)(((int64_t)(d - rv_lp[c]) * (Q15 - rdamp)) >> 15);
                rv_comb[c][rv_w & 4095u] = (int16_t)clampi(rin + mul15(rv_lp[c], rfb), -32767, 32767);
                racc += d;
            }
            racc >>= 1;
            int32_t rl = allpass(1, allpass(0, racc)), rr = allpass(3, allpass(2, racc));
            rv_w++;
            /* the echo */
            int32_t e = echo_buf[(echo_w - elen) & (ECHO_N - 1u)] * 2;
            echo_lp += (e - echo_lp) >> 2;
            e = echo_lp;
            echo_buf[echo_w & (ECHO_N - 1u)] = (int16_t)(softq(snd + mul15(e, efb)) >> 1);
            echo_w++;
            int32_t wet_e = mul15(e, emix), pkv = 0;
            o[0] += mul15(rl, rmix) * 2 + wet_e;
            o[1] += mul15(rr, rmix) * 2 + wet_e;
            for (uint32_t c = 0; c < 2u; c++) {
                o[c] = mul15(o[c], LEVEL_Q15);
                out_dc[c] += o[c] - (out_dc[c] >> 9);
                o[c] -= out_dc[c] >> 9;
                int32_t a = o[c] < 0 ? -o[c] : o[c];
                if (a > pkv) pkv = a;
            }
            if (pkv > lim_env) lim_env += (pkv - lim_env) >> 1; else lim_env -= lim_env >> 12;
            int32_t lg = lim_env > 12000 ? (int32_t)(393216000u / (uint32_t)lim_env) : Q15;
            for (uint32_t c = 0; c < 2u; c++) out[2u * (b + s) + c] += mul15(softq(mul15(o[c], lg) * 2), 16000);
        }
        ed0[0] = ed[0];
        ed0[1] = ed[1];
        static uint32_t win;
        win += n;
        if (win >= 2048u) {
            win = 0;
            out_lev_pub = lim_env;
            lim_pub = lim_env > 12000 ? (int32_t)(393216000u / (uint32_t)lim_env) : Q15;
        }
    }
}
