/* SPDX-License-Identifier: GPL-3.0-only */
/* ZWIELICHT: an FM-1 firmware on Dinghy, the fourth of the classic series (after SCANLINE, PALME and SOMNOLENT), in its
 * look. An undertone synthesizer after the Mixtur-Trautonium: a key plays one high note and up to four UNDERTONES
 * under it (its frequency divided by 1 .. 16), slowly, as a pad.
 *
 *   HOME  TONE 1 .. 4: the four undertones of the side that plays, A or B
 *   EDIT  two pages (EDIT again):
 *         TONE    WAVE (triangle, saw, pulse and between), COLOUR (the formants), FORMANT (how strong), BRIGHT
 *         MIX     NOTE (the played note itself), BALANCE (the high or the low tones), WIDTH, DRIFT
 *   ENV   ATTACK, DECAY, SUSTAIN, RELEASE
 *   FX    SPACE, REVERB, ENSEMBLE, ECHO
 *   LFO   TARGET, RATE, DEPTH, SHAPE. LFO again: on / off
 *   ARP   RATE, BLEND, DEPTH, ORDER: a wave through the tones, the chord sounding on. ARP again: on / off. Hold: LATCH
 *   SEQ   a row of up to 8 chords, each as long as you held it. CHORD, LENGTH, GLIDE, SPEED. Hold SEQ: clear
 *   GLO   KEY, SCALE, GLIDE, TEMPO (GLO again: CONCERT, MIDI CH, SYNC)
 *   SEL   tap: side A / side B, sliding. Hold: MIRROR, the undertones flip into overtones until you let go
 *   PLAY  the SEQ.  REC  records chords: hold a key as long as the chord should last
 *   SELECT the SLIDE's time.  ALGORITHM a ready-made mixture.  PRESETS the sounds.  SAVE into a USER slot
 *
 * The files: zwielicht.h (the voices, the ARP, the SEQ, the space; the audio interrupt), look.h (the classic series'
 * screen), scale.h (the scales), this file (the sounds, recording, the keys, the pages). platform.c and the kit_*.h are
 * Dinghy's. */
#include <stdint.h>
#define APP_NAME "ZWIELICHT"
#define LK_SIGNAL RGB(138, 122, 255)            /* twilight violet */
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 150u)
#define BACKUP_TAG0 'Z'
#define BACKUP_TAG1 'W'
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "kit_clock.h"
#include "zwielicht.h"
#include "scale.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
static void midi_cc(uint32_t n, uint32_t v);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#define MIDI_CC(n, v) midi_cc(n, v)
#include "kit_midi.h"

static void app_audio(int32_t *out, uint32_t frames)
{
    clock_audio(frames);
    zwielicht_block(out, frames);
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (out[i] * (vol >> 2)) >> 13;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings
 * How you play, not the sound: the key, the scale, the tempo... SAVE keeps them with the MIDI settings. */
#define LONG_MS 700u
#define MIRROR_MS 220u                          /* SEL held this long: MIRROR (a shorter tap: A / B) */
#define SET_VER 1u
static struct {
    uint8_t ver, ch, sync_int, tempo, key, scale, pad0, pad1;
    int8_t octave, concert;                     /* OCT- / OCT+ (the keys); CONCERT: the whole instrument, in cents */
    uint8_t pad[2];
} set = {SET_VER, 0, 0, 120, 0, 0, 0, 0, 0, 0, {0, 0}};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}
static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static const char *const pc_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static void scale_apply(void)
{
    scale_select(set.scale);
    scale_now.transpose = (int8_t)set.key;
}
/* a played note -> the pitch that sounds: the nearest note of the scale, an octave up (the undertones go down from it) */
static int32_t snap_pitch(int32_t note) { return scale_step_pitch(scale_note_step(note)) + 12 * 256 + set.concert * 256 / 100; }
static int8_t xpose;                            /* GLO: the keys moved the key by this (the SEQ follows) */
static int32_t seq_pitch_of(uint8_t note) { return snap_pitch(note + xpose); }
static int32_t lowest_note(void) { return 53 + 12 * set.octave; }   /* F3 (the lowest key), by OCT- / OCT+ */

/* ---------------------------------------------------------------------------------------------- the sound
 * Every setting of a sound is one byte in pat.v[]; the SEQ's chords are kept with it. */
enum {
    PR_A = 0, PR_B = 4,
    PR_WAVE = 8, PR_COLOUR, PR_FORMANT, PR_BRIGHT,
    PR_NOTE, PR_BALANCE, PR_WIDTH, PR_DRIFT,
    PR_ATK, PR_DEC, PR_SUS, PR_REL,
    PR_SPACE, PR_REVERB, PR_ENS, PR_ECHO,
    PR_LFO_TGT, PR_LFO_RATE, PR_LFO_DEPTH, PR_LFO_SHAPE, PR_LFO_ON,
    PR_ARP_RATE, PR_ARP_BLEND, PR_ARP_DEPTH, PR_ARP_ORDER, PR_ARP_ON,
    PR_GLIDE, PR_SLIDE, PR_SIDE,
    PR_SQ_GLIDE, PR_SQ_SPEED,
    NPARAM
};
typedef struct { uint8_t lo, hi, step; } pdef_t;
static pdef_t pdef[NPARAM];
static void pdef_set(uint32_t id, uint32_t n, uint8_t lo, uint8_t hi, uint8_t step)
{
    for (uint32_t k = 0; k < n; k++) { pdef[id + k].lo = lo; pdef[id + k].hi = hi; pdef[id + k].step = step; }
}
static void pdef_init(void)
{
    pdef_set(0, NPARAM, 0, 100, 2);             /* (a percentage, unless said otherwise) */
    pdef_set(PR_A, 8, 0, DIV_MAX, 1);           /* (0: off) */
    pdef_set(PR_LFO_TGT, 1, 0, LFO_TARGETS - 1, 1);
    pdef_set(PR_LFO_SHAPE, 1, 0, LFO_SHAPES - 1, 1);
    pdef_set(PR_LFO_ON, 1, 0, 1, 1);
    pdef_set(PR_ARP_RATE, 1, 0, ARP_RATES - 1, 1);
    pdef_set(PR_ARP_ORDER, 1, 0, ARP_ORDERS - 1, 1);
    pdef_set(PR_ARP_ON, 1, 0, 1, 1);
    pdef_set(PR_SIDE, 1, 0, 1, 1);
    pdef_set(PR_SQ_SPEED, 1, 0, 2, 1);
}
static uint8_t param_discrete(uint8_t id) { return pdef[id].hi - pdef[id].lo < 25u; }

typedef struct { uint8_t v[NPARAM]; uint8_t n; uint8_t pad[48 - NPARAM - 1]; chord_t c[CHORDS]; } patch_t;
static patch_t pat;

/* the mixtures: four undertones with a name (ALGORITHM puts one on the side that plays) */
#define MIXTURES 14u
static const struct { const char *name; uint8_t div[TONES]; } mixtures[MIXTURES] = {
    {"MINOR", {4, 5, 6, 8}}, {"MINOR LOW", {8, 10, 12, 16}}, {"MINOR WIDE", {2, 5, 6, 8}}, {"OPEN", {3, 4, 6, 9}},
    {"FIFTHS", {2, 3, 4, 6}}, {"FOURTHS", {3, 4, 6, 8}}, {"SIXTH", {5, 6, 8, 10}}, {"HOLLOW", {4, 6, 9, 12}},
    {"NINTH", {4, 6, 8, 9}}, {"DARK SEVENTH", {4, 5, 6, 7}}, {"NIGHT", {5, 7, 9, 12}}, {"CLUSTER", {7, 8, 9, 10}},
    {"OCTAVES", {2, 4, 8, 16}}, {"ONE", {4, 0, 0, 0}},
};
static int32_t mixture_of(const uint8_t *d)     /* which one these four are (-1: your own) */
{
    for (uint32_t m = 0; m < MIXTURES; m++) {
        uint32_t same = 0;
        for (uint32_t i = 0; i < TONES; i++) same += mixtures[m].div[i] == d[i];
        if (same == TONES) return (int32_t)m;
    }
    return -1;
}
static const char *mixture_name(const uint8_t *d) { int32_t m = mixture_of(d); return m < 0 ? "YOUR OWN" : mixtures[m].name; }
static void mixture_turn(uint8_t *d, int32_t by)
{
    int32_t m = mixture_of(d);
    m = m < 0 ? (by > 0 ? 0 : (int32_t)MIXTURES - 1) : (m + by + (int32_t)MIXTURES * 32) % (int32_t)MIXTURES;
    for (uint32_t i = 0; i < TONES; i++) d[i] = mixtures[m].div[i];
}

#define FACTORY 8u
#define USERS 8u
static const char *const factory_names[FACTORY] = {
    "DUSK", "TWO LIGHTS", "SLOW WAVES", "GLASS HOUR", "NIGHT TRAIN", "LOW CHOIR", "PIPES", "FIRST STAR"
};
#define SET4(id, a, b, c, d) id, a, id + 1, b, id + 2, c, id + 3, d
static const uint8_t factory_diff[FACTORY][72] = {
    {0xFF},
    {SET4(PR_A, 4, 5, 6, 8), SET4(PR_B, 5, 6, 8, 10), PR_WAVE, 46, PR_COLOUR, 58, PR_ATK, 66, PR_REL, 78, PR_SLIDE, 70,
     PR_ENS, 60, PR_LFO_ON, 1, PR_LFO_TGT, LT_COLOUR, PR_LFO_RATE, 22, PR_LFO_DEPTH, 40, PR_SPACE, 86, PR_REVERB, 54, 0xFF},
    {SET4(PR_A, 3, 4, 6, 9), SET4(PR_B, 4, 5, 6, 8), PR_ARP_ON, 1, PR_ARP_RATE, 4, PR_ARP_BLEND, 70, PR_ARP_DEPTH, 86,
     PR_ARP_ORDER, AO_BOTH, PR_WAVE, 52, PR_COLOUR, 48, PR_ENS, 40, PR_REVERB, 50, PR_SPACE, 84, PR_ECHO, 14, 0xFF},
    {SET4(PR_A, 2, 3, 4, 5), SET4(PR_B, 2, 3, 4, 6), PR_WAVE, 8, PR_COLOUR, 84, PR_FORMANT, 40, PR_BRIGHT, 86, PR_ATK, 30,
     PR_DEC, 70, PR_SUS, 60, PR_REL, 74, PR_NOTE, 24, PR_ENS, 50, PR_SPACE, 92, PR_REVERB, 60, PR_ECHO, 24,
     PR_ARP_BLEND, 60, 0xFF},
    {SET4(PR_A, 6, 8, 12, 16), SET4(PR_B, 5, 7, 9, 12), PR_WAVE, 70, PR_COLOUR, 20, PR_FORMANT, 66, PR_BRIGHT, 48,
     PR_ATK, 50, PR_REL, 66, PR_BALANCE, 60, PR_DRIFT, 50, PR_LFO_ON, 1, PR_LFO_TGT, LT_VOLUME, PR_LFO_RATE, 60,
     PR_LFO_DEPTH, 46, PR_LFO_SHAPE, LS_TRIANGLE, PR_ENS, 30, 0xFF},
    {SET4(PR_A, 8, 10, 12, 16), SET4(PR_B, 6, 8, 12, 15), PR_WAVE, 40, PR_COLOUR, 34, PR_FORMANT, 90, PR_BRIGHT, 56,
     PR_ATK, 62, PR_REL, 72, PR_DRIFT, 60, PR_ENS, 80, PR_LFO_ON, 1, PR_LFO_TGT, LT_VIBRATO, PR_LFO_RATE, 54,
     PR_LFO_DEPTH, 22, PR_SPACE, 90, PR_REVERB, 58, 0xFF},
    {SET4(PR_A, 1, 2, 3, 4), SET4(PR_B, 2, 4, 5, 6), PR_WAVE, 0, PR_FORMANT, 20, PR_BRIGHT, 100, PR_ATK, 14, PR_SUS, 100,
     PR_REL, 40, PR_DRIFT, 10, PR_ENS, 24, PR_WIDTH, 40, PR_SPACE, 96, PR_REVERB, 44, 0xFF},
    {SET4(PR_A, 4, 5, 6, 8), SET4(PR_B, 3, 4, 6, 9), PR_ARP_ON, 1, PR_ARP_RATE, 6, PR_ARP_BLEND, 0, PR_ARP_DEPTH, 100,
     PR_ARP_ORDER, AO_UP, PR_WAVE, 60, PR_COLOUR, 66, PR_FORMANT, 60, PR_BRIGHT, 76, PR_ATK, 20, PR_REL, 58,
     PR_ENS, 20, PR_ECHO, 42, PR_REVERB, 40, 0xFF},
};
/* DUSK comes with a row of chords: press PLAY */
static const chord_t dusk[4] = {{64, 8, {4, 5, 6, 8}}, {67, 8, {3, 4, 6, 9}}, {62, 8, {3, 4, 6, 8}}, {64, 8, {3, 4, 6, 8}}};

static struct { uint32_t magic; patch_t user[USERS]; } store;
#define PRESET_MAGIC 0x31574C5Au                /* "ZLW1" */
#define PRESET_BLOB 0u
static uint8_t preset, last_user = FACTORY;
static uint8_t row_yours;                       /* the SEQ holds chords of yours: a factory sound leaves them alone */
static uint8_t chord_sel;                       /* the chord the SEQ page works on */

static void preset_name(uint8_t p, char *b)
{
    if (p < FACTORY) { put_str(b, factory_names[p]); return; }
    put_str(b, "USER ");
    b[5] = (char)('1' + p - FACTORY);
    b[6] = 0;
}

static int patch_ok(const patch_t *s)           /* a sound read from flash, checked value by value */
{
    for (uint32_t i = 0; i < NPARAM; i++) if (s->v[i] < pdef[i].lo || s->v[i] > pdef[i].hi) return 0;
    if (s->n > CHORDS) return 0;
    for (uint32_t i = 0; i < s->n; i++) {
        if (!s->c[i].beats || s->c[i].beats > BEATS_MAX || s->c[i].note > 127u) return 0;
        for (uint32_t k = 0; k < TONES; k++) if (s->c[i].div[k] > DIV_MAX) return 0;
    }
    return 1;
}

static void defaults_into(patch_t *p)
{
    uint8_t *b = (uint8_t *)p;
    for (uint32_t k = 0; k < sizeof *p; k++) b[k] = 0;
    static const uint8_t d[] = {
        SET4(PR_A, 4, 5, 6, 8), SET4(PR_B, 3, 4, 6, 9), PR_WAVE, 50, PR_COLOUR, 44, PR_FORMANT, 60, PR_BRIGHT, 66,
        PR_NOTE, 0, PR_BALANCE, 50, PR_WIDTH, 60, PR_DRIFT, 30, PR_ATK, 56, PR_DEC, 70, PR_SUS, 90, PR_REL, 70,
        PR_SPACE, 80, PR_REVERB, 46, PR_ENS, 36, PR_ECHO, 0, PR_LFO_TGT, LT_COLOUR, PR_LFO_RATE, 26, PR_LFO_DEPTH, 30,
        PR_LFO_SHAPE, LS_SINE, PR_ARP_RATE, 4, PR_ARP_BLEND, 50, PR_ARP_DEPTH, 80, PR_ARP_ORDER, AO_DOWN,
        PR_SLIDE, 60, PR_SQ_GLIDE, 60, PR_SQ_SPEED, 1,
    };
    for (uint32_t k = 0; k < sizeof d; k += 2) p->v[d[k]] = d[k + 1];
}
static void factory_patch(uint8_t i, patch_t *p)
{
    defaults_into(p);
    const uint8_t *d = factory_diff[i % FACTORY];
    for (uint32_t k = 0; k + 1u < sizeof factory_diff[0] && d[k] != 0xFF; k += 2) if (d[k] < NPARAM) p->v[d[k]] = d[k + 1];
    if (i % FACTORY == 0) { p->n = 4; for (uint32_t k = 0; k < 4u; k++) p->c[k] = dusk[k]; }
}

/* ---- a set of undertones -> how far each lies from the note, and mirrored: every division a multiplication, taken
 * down by the octaves that keep the four where they were (undertones 4 5 6 8 become overtones 4 5 6 8, over 32) */
static void tones_make(const uint8_t *d, tones_t *t)
{
    uint32_t lo = 99, hi = 0, mask = 0;
    for (uint32_t i = 0; i < TONES; i++) if (d[i]) { mask |= 1u << i; if (d[i] < lo) lo = d[i]; if (d[i] > hi) hi = d[i]; }
    int32_t oct = mask ? ((under_q16[lo % (DIV_MAX + 1u)] + under_q16[hi % (DIV_MAX + 1u)]) + 6 * 65536) / (12 * 65536) : 0;
    for (uint32_t i = 0; i < TONES; i++) {
        int32_t u = under_q16[d[i] % (DIV_MAX + 1u)];
        if (d[i]) { t->off[0][i] = -u; t->off[1][i] = u - oct * 12 * 65536; }
    }
    t->mask = mask;
}
static void chords_publish(void) { for (uint32_t i = 0; i < CHORDS; i++) tones_make(seq.c[i].div, &seq_tones[i]); }

static void preset_load(uint8_t p)
{
    if (p >= FACTORY + USERS) p = 0;
    preset = p;
    patch_t next;
    if (p < FACTORY) factory_patch(p, &next);
    else { next = store.user[p - FACTORY]; if (!patch_ok(&next)) factory_patch(p % FACTORY, &next); }
    pat = next;
    if (next.n && (p >= FACTORY || !row_yours)) {   /* its chords (yours stay when a factory sound is loaded) */
        seq.n = 0;
        for (uint32_t i = 0; i < CHORDS; i++) seq.c[i] = next.c[i];
        chords_publish();
        seq.n = next.n;
        row_yours = p >= FACTORY;
        chord_sel = 0;
        xpose = 0;
    }
    if (p >= FACTORY) last_user = p;
}

static void presets_init(void)
{
    if (blob_load(PRESET_BLOB, &store, sizeof store) < 0 || store.magic != PRESET_MAGIC) {
        store.magic = PRESET_MAGIC;
        for (uint32_t i = 0; i < USERS; i++) factory_patch((uint8_t)i, &store.user[i]);
    }
    for (uint32_t i = 0; i < USERS; i++) if (!patch_ok(&store.user[i])) factory_patch((uint8_t)i, &store.user[i]);
}

static void midi_program(uint32_t p) { preset_load((uint8_t)(p % (FACTORY + USERS))); }

static void glo_key(uint8_t note)               /* a key on the GLO page: the new KEY; the SEQ moves with it */
{
    int32_t pc = note % 12, d = (pc - (int32_t)set.key + 18) % 12 - 6;
    set.key = (uint8_t)pc;
    xpose = (int8_t)(xpose + d);
    if (xpose > 12) xpose -= 12;
    if (xpose < -12) xpose += 12;
    scale_apply();
}
static const char *say_glo_key(void)            /* "KEY E  SEQ +4" */
{
    static char m[32];
    char *p = put_str(put_str(m, "KEY "), pc_names[set.key % 12u]);
    if (xpose && seq.n) put_num(put_str(p, "  SEQ "), xpose, 1);
    return m;
}

/* ------------------------------------------------------------------------------------- the derived settings */
static uint32_t blocks_of(uint32_t ms) { uint32_t b = ms * 2756u / 1000u; return b ? b : 1u; }
static uint32_t lfo_mhz(void)                   /* 0.02 .. 10 Hz, in thousandths */
{
    uint32_t e = pat.v[PR_LFO_RATE] * 9u * 768u / 100u, oct = e / 768u;
    return ((20u * (exp2_q30[e % 768u] >> 14)) >> 16) << oct;
}
static uint32_t bpm_now(void) { uint32_t b = (clock_bpm10() + 5u) / 10u; return b < 30u ? 30u : b > 300u ? 300u : b; }
static uint32_t atk_index(void) { return pat.v[PR_ATK] * 90u / 100u; }     /* .. 8.7 s */
static uint32_t dec_index(void) { return 20u + pat.v[PR_DEC] * 80u / 100u; }
static uint32_t rel_index(void) { return 20u + pat.v[PR_REL] * 78u / 100u; }
static uint32_t move_index(uint8_t v) { return 20u + v * 70u / 100u; }     /* GLIDE, SLIDE: 26 ms .. 8.7 s */
static int32_t move_q24(uint8_t v)              /* the way a block, there (98%) in that time */
{
    if (!v) return 1 << 24;
    uint32_t b = blocks_of(time_ms[move_index(v)]);
    return b <= 4u ? 1 << 24 : (int32_t)((4u << 24) / b);
}
static uint8_t *side_div(void) { return &pat.v[pat.v[PR_SIDE] ? PR_B : PR_A]; }

static void sound_publish(void)
{
    static uint8_t wave_was = 255;
    if (pat.v[PR_WAVE] != wave_was) { wave_was = pat.v[PR_WAVE]; wave_build(wave_was); }
    tones_make(&pat.v[PR_A], &set_ab[0]);
    tones_make(&pat.v[PR_B], &set_ab[1]);
    w_side = pat.v[PR_SIDE];
    w_slide_q24 = move_q24(pat.v[PR_SLIDE]);
    w_glide_q24 = move_q24(pat.v[PR_GLIDE]);
    w_seqglide_q24 = move_q24(pat.v[PR_SQ_GLIDE]);
    seq_speed = pat.v[PR_SQ_SPEED];
    w_note_q15 = pat.v[PR_NOTE] * 200;
    w_balance = ((int32_t)pat.v[PR_BALANCE] - 50) * 655;
    w_width_q15 = pat.v[PR_WIDTH] * 327;
    w_drift = pat.v[PR_DRIFT] * 36 / 100;       /* (Q8: up to 14 cents) */
    w_colour = pat.v[PR_COLOUR];
    w_formant_q15 = pat.v[PR_FORMANT] * 327;
    w_bright = 200 + pat.v[PR_BRIGHT] * 330 / 100;   /* quarter semitones: note 50 .. 132 */
    a_step = (int32_t)(32767u / blocks_of(time_ms[atk_index()]));
    if (!a_step) a_step = 1;
    a_fall = (int32_t)fall_q24[dec_index()];
    a_sus = pat.v[PR_SUS] * 327;
    a_rel = (int32_t)fall_q24[rel_index()];
    lfo_inc = lfo_mhz() * 97392u / 1000u;
    lfo_on_now = pat.v[PR_LFO_ON];
    lfo_depth_q15 = pat.v[PR_LFO_DEPTH] * 327;
    lfo_target = pat.v[PR_LFO_TGT];
    lfo_shape = pat.v[PR_LFO_SHAPE];
    rev_size_q15 = pat.v[PR_SPACE] * 327;
    rev_mix_q15 = pat.v[PR_REVERB] * 327;
    ens_q15 = pat.v[PR_ENS] * 300;
    uint32_t bpm = bpm_now(), el = 2646000u / bpm * 3u / 4u;   /* the ECHO: a dotted eighth */
    echo_len = (int32_t)(el > ECHO_N - 8u ? ECHO_N - 8u : el);
    echo_mix_q15 = pat.v[PR_ECHO] * 327;
    echo_fb_q15 = pat.v[PR_ECHO] ? 6000 + pat.v[PR_ECHO] * 180 : 0;
    arp_on = pat.v[PR_ARP_ON];
    arp_rate = pat.v[PR_ARP_RATE];
    arp_order = pat.v[PR_ARP_ORDER];
    arp_wide_q8 = 140 + pat.v[PR_ARP_BLEND] * 420 / 100;       /* 0.55 .. 2.2 tones to each side */
    arp_depth_q15 = pat.v[PR_ARP_DEPTH] * 327;
    fx_bpm = bpm;
}

/* ---------------------------------------------------------------------------------------------- playing */
static const char *message;
static uint32_t message_at;
static void say(const char *text) { message = text; message_at = fm1_ms; }
static char msg[48];
enum { E_TONE, E_MIX, EDIT_PAGES };
static uint8_t sel;                             /* the EDIT page */

static uint8_t down_map[128 / 8];
static uint32_t down_count(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) for (uint8_t b = down_map[i]; b; b &= (uint8_t)(b - 1u)) n++;
    return n;
}
static void down_set(uint8_t on, uint8_t note)
{
    if (on) down_map[note / 8u] |= (uint8_t)(1u << (note % 8u));
    else down_map[note / 8u] &= (uint8_t)~(1u << (note % 8u));
}
static uint8_t last_note = 64;                  /* (HOME names the tones from it) */
static void sound_note(uint8_t on, uint8_t note)   /* LATCH: the first key after all are up starts a new chord */
{
    if (on && latch_on && !down_count()) ev_send(EV_DROP, 0, 0);
    down_set(on, note);
    if (on) last_note = note;
    ev_send(on ? EV_ON : EV_OFF, note, snap_pitch(note));
}
static void all_off(void)
{
    for (uint32_t i = 0; i < sizeof down_map; i++) down_map[i] = 0;
    ev_send(EV_ALL_OFF, 0, 0);
}
static void latch_set(uint8_t on)
{
    latch_on = on;
    say(on ? "LATCH: LET GO, IT SOUNDS ON" : "LATCH OFF");
}

/* ---------------------------------------------------------------------------------------- recording the SEQ
 * REC, then hold a key: the chord lasts as long as the key, to the nearest beat. Going from key to key without a gap,
 * or SEL (the other side's tones) while a key is held, ends one chord and begins the next. */
static uint8_t rec_on, rec_fresh, rec_open;
static struct { uint8_t note; uint8_t div[TONES]; uint32_t t0; } taking;
static uint32_t taking_beats(void)              /* the open chord's length so far, in beats (1 at least) */
{
    uint32_t ms = fm1_ms - taking.t0, q = 60000u / bpm_now(), b = (ms + q / 2u) / q;
    return b < 1u ? 1u : b > BEATS_MAX ? BEATS_MAX : b;
}
static void rec_stop(void) { rec_on = 0; rec_open = 0; }
static void take_end(void)
{
    if (!rec_open) return;
    rec_open = 0;
    chord_t c = {taking.note, (uint8_t)taking_beats(), {0}};
    for (uint32_t i = 0; i < TONES; i++) c.div[i] = taking.div[i];
    if (rec_fresh) { seq.n = 0; rec_fresh = 0; xpose = 0; }
    if (seq.n >= CHORDS) return;
    seq.c[seq.n] = c;
    tones_make(c.div, &seq_tones[seq.n]);
    chord_sel = seq.n;
    seq.n++;
    row_yours = 1;
    if (seq.n == CHORDS) { rec_stop(); say("EIGHT CHORDS: THE ROW IS FULL"); return; }
    char *p = put_str(put_num(put_str(msg, "CHORD "), seq.n, 0), ": ");
    put_str(put_num(p, c.beats, 0), c.beats == 1u ? " BEAT" : " BEATS");
    say(msg);
}
static void take_begin(uint8_t note)
{
    take_end();
    if (!rec_on) return;
    taking.note = note;
    for (uint32_t i = 0; i < TONES; i++) taking.div[i] = side_div()[i];
    taking.t0 = fm1_ms;
    rec_open = 1;
}
static void record_key(uint8_t on, uint8_t note)
{
    if (!rec_on) return;
    if (on) take_begin(note);
    else if (rec_open && taking.note == note) take_end();
}

static void side_flip(void)
{
    pat.v[PR_SIDE] ^= 1u;
    if (rec_open) take_begin(taking.note);
    put_str(put_str(msg, pat.v[PR_SIDE] ? "SIDE B: " : "SIDE A: "), mixture_name(side_div()));
    say(msg);
}

static void play(uint8_t on, uint8_t note)      /* a key */
{
    uint32_t ch_out = midi_out_ch();
    if (on) midi_send(0x90u | ch_out, note, 100u);
    else midi_send(0x80u | ch_out, note, 0);
    sound_note(on, note);
    record_key(on, note);
}

/* ---------------------------------------------------------------------------------------------- MIDI in */
static void live_note(uint32_t on, uint32_t note, uint32_t vel)
{
    (void)vel;
    note &= 127u;
    sound_note((uint8_t)(on != 0), (uint8_t)note);
    record_key((uint8_t)(on != 0), (uint8_t)note);
}
static void live_panic(void) { all_off(); }
static void midi_cc(uint32_t n, uint32_t v)
{
    uint8_t pc = (uint8_t)(v * 100u / 127u);
    if (n == 1u) { pat.v[PR_LFO_DEPTH] = pc; if (v) pat.v[PR_LFO_ON] = 1; }   /* the mod wheel */
    if (n == 70u) pat.v[PR_WAVE] = pc;
    if (n == 71u) pat.v[PR_FORMANT] = pc;
    if (n == 72u) pat.v[PR_REL] = pc;
    if (n == 73u) pat.v[PR_ATK] = pc;
    if (n == 74u) pat.v[PR_BRIGHT] = pc;
    if (n == 75u) pat.v[PR_COLOUR] = pc;
    if (n == 80u) pat.v[PR_SIDE] = v >= 64u;
    if (n == 81u) w_mirror = v >= 64u;
}

/* -------------------------------------------------------------------------------------------- the screen
 * The classic look (look.h): black, a grid of dots, small capitals, thin lines, one violet. ZWIELICHT's pictures: the
 * tones as waves, each as slow as it sounds; the SEQ as four lines sliding from chord to chord. */
#include "look.h"
#include "zwielicht_boot_logo.h"
#define BOOT_LOGO_MS 1800u
#define LK_GREY RGB(168, 168, 162)

enum { P_HOME, P_FX, P_EDIT, P_ENV, P_LFO, P_ARP, P_SEQ, P_GLO };
static uint8_t glo_page2;

#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}
#endif

static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, LK_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, LK_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    lk_footer("V" APP_VER, LK_DIM);
}

static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }
static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}
static void fmt_mhz(char *b, uint32_t mhz)      /* thousandths of a hertz */
{
    char *p;
    if (mhz < 1000u) { p = put_str(b, "0."); *p++ = (char)('0' + mhz / 100u); *p++ = (char)('0' + mhz / 10u % 10u); put_str(p, " HZ"); return; }
    p = put_num(b, (int32_t)(mhz / 1000u), 0);
    *p++ = '.'; *p++ = (char)('0' + mhz % 1000u / 100u);
    put_str(p, " HZ");
}
/* a pitch -> the nearest note's name, "C#4" */
static void fmt_note(char *b, int32_t pitch_q8)
{
    int32_t n = clampi((pitch_q8 + 128) >> 8, 0, 127);
    put_num(put_str(b, pc_names[n % 12]), n / 12 - 1, 0);
}
static int32_t shown_pitch(uint32_t i)          /* HOME: tone i's pitch under the last key (Q8), where it is going */
{
    const tones_t *t = &set_ab[pat.v[PR_SIDE] & 1u];
    return snap_pitch(last_note) + (t->off[w_mirror & 1u][i] >> 8);
}

/* --- values as words */
static void fmt_param(char *b, uint8_t id)
{
    uint8_t v = pat.v[id];
    if (id < PR_WAVE) {                         /* a tone: "/ 5   C4" */
        if (!v) { put_str(b, "OFF"); return; }
        char *p = put_str(put_num(put_str(b, w_mirror ? "X " : "/ "), v, 0), "   ");
        fmt_note(p, shown_pitch(id & 3u));
        return;
    }
    switch (id) {
    case PR_WAVE:
        if (v == 0) put_str(b, "TRIANGLE"); else if (v == 50u) put_str(b, "SAW"); else if (v == 100u) put_str(b, "PULSE");
        else if (v < 50u) put_str(put_num(put_str(b, "TRI > SAW "), v * 2, 0), "%");
        else put_str(put_num(put_str(b, "SAW > PUL "), (v - 50) * 2, 0), "%");
        return;
    case PR_BALANCE:
        if (v == 50u) put_str(b, "EVEN");
        else put_str(put_num(put_str(b, v > 50u ? "LOW +" : "HIGH +"), (v > 50u ? v - 50 : 50 - v) * 2, 0), "%");
        return;
    case PR_FORMANT: case PR_NOTE: case PR_DRIFT: case PR_REVERB: case PR_ENS: case PR_ECHO:
        if (!v) put_str(b, "OFF"); else fmt(b, v, "%");
        return;
    case PR_WIDTH: if (!v) put_str(b, "MONO"); else fmt(b, v, "%"); return;
    case PR_ATK: fmt_ms(b, time_ms[atk_index()]); return;
    case PR_DEC: fmt_ms(b, time_ms[dec_index()]); return;
    case PR_REL: fmt_ms(b, time_ms[rel_index()]); return;
    case PR_LFO_TGT: put_str(b, lfo_target_names[v % LFO_TARGETS]); return;
    case PR_LFO_RATE: fmt_mhz(b, lfo_mhz()); return;
    case PR_LFO_SHAPE: put_str(b, lfo_shape_names[v % LFO_SHAPES]); return;
    case PR_ARP_RATE: put_str(b, arp_rate_names[v % ARP_RATES]); return;
    case PR_ARP_ORDER: put_str(b, arp_order_names[v % ARP_ORDERS]); return;
    case PR_SLIDE: case PR_GLIDE: case PR_SQ_GLIDE: if (!v) put_str(b, "OFF"); else fmt_ms(b, time_ms[move_index(v)]); return;
    case PR_SQ_SPEED: put_str(b, v == 0 ? "HALF" : v == 1u ? "AS PLAYED" : "DOUBLE"); return;
    default: fmt(b, v, "%"); return;
    }
}
static const char *param_label(uint8_t id)
{
    static const char *const names[NPARAM] = {
        "A: TONE 1", "A: TONE 2", "A: TONE 3", "A: TONE 4", "B: TONE 1", "B: TONE 2", "B: TONE 3", "B: TONE 4",
        "WAVE", "COLOUR", "FORMANT", "BRIGHT", "NOTE", "BALANCE", "WIDTH", "DRIFT", "ATTACK", "DECAY", "SUSTAIN",
        "RELEASE", "SPACE", "REVERB", "ENSEMBLE", "ECHO", "TARGET", "RATE", "DEPTH", "SHAPE", "LFO", "RATE", "BLEND",
        "DEPTH", "ORDER", "ARP", "GLIDE", "SLIDE", "SIDE", "GLIDE", "SPEED"
    };
    return id < NPARAM ? names[id] : "";
}
static uint8_t param_off(uint8_t id)            /* a value that does nothing as it stands (drawn dim) */
{
    uint8_t v = pat.v[id];
    if (id < PR_WAVE) return !v;
    switch (id) {
    case PR_FORMANT: case PR_NOTE: case PR_DRIFT: case PR_REVERB: case PR_ENS: case PR_ECHO: case PR_GLIDE: case PR_SQ_GLIDE: return !v;
    case PR_LFO_RATE: case PR_LFO_DEPTH: case PR_LFO_SHAPE: case PR_LFO_TGT: return !pat.v[PR_LFO_ON];
    case PR_ARP_RATE: case PR_ARP_BLEND: case PR_ARP_DEPTH: case PR_ARP_ORDER: return !pat.v[PR_ARP_ON];
    default: return 0;
    }
}
static void param_cell(uint32_t k, uint8_t id, uint8_t hot)
{
    char v[24];
    fmt_param(v, id);
    const pdef_t *d = &pdef[id];
    int32_t bar = param_discrete(id) ? -1 : (pat.v[id] - d->lo) * 256 / (d->hi - d->lo);
    lk_cell(k, param_label(id), v, bar, hot, param_off(id));
}

/* --- HOME: the logo, alive. The note on top, its tones under it, the highest first: each wave as slow as that tone is
 * to the note, taller as it sounds louder, its division and its name on the right. MIRROR: violet, all of them */
#define ROW_W 158
static void wave_row(int32_t y, int32_t amp, int32_t under_q8, uint16_t c)   /* under: semitones below the note (Q8) */
{
    int32_t prev = y;
    /* 26 cycles for the note itself, half as many an octave down */
    uint32_t u = (uint32_t)clampi(under_q8, 0, 60 * 256), o = u / 3072u, rem = u - o * 3072u, ph = 0;
    uint32_t inv = exp2_q30[768u - (rem >> 2)] >> o;            /* 2^(1 - rem), Q30: twice the ratio */
    uint32_t step = (uint32_t)(((uint64_t)(26u * (0xFFFFFFFFu / ROW_W)) * inv) >> 31);
    for (int32_t x = 0; x < ROW_W; x++) {
        int32_t v = y - ((sinq(ph) * amp + 16384) >> 15);
        ph += step;
        if (x) cv_line(x - 1, prev, x, v, c);
        prev = v;
    }
}
static void draw_home_pic(void)
{
    lk_pic_begin();
    int32_t v = newest_pub, base = snap_pitch(last_note), pitch[NP], lev[NP];
    const uint8_t *d = side_div();
    if (v == (int32_t)V_SEQ && seq_at_pub >= 0) d = seq.c[(uint32_t)seq_at_pub % CHORDS].div;
    for (uint32_t i = 0; i < NP; i++) {
        pitch[i] = v >= 0 ? p_pitch_pub[v][i] : i < TONES ? shown_pitch(i) : base;
        lev[i] = v >= 0 ? p_lev_pub[v][i] : 0;
    }
    uint8_t idx[TONES], n = 0;
    for (uint8_t i = 0; i < TONES; i++) if (d[i]) idx[n++] = i;
    for (uint8_t i = 1; i < n; i++) { uint8_t t = idx[i]; int8_t j = (int8_t)i - 1; while (j >= 0 && pitch[idx[j]] < pitch[t]) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = t; }
    char b[12];
    wave_row(9, 5, 0, LK_SIGNAL);
    fmt_note(b, pitch[TONES]);
    lk_label(ROW_W + 6, 4, "NOTE", LK_SIGNAL);
    lk_label_right((int32_t)LK_W, 4, b, LK_SIGNAL);
    for (uint8_t r = 0; r < n; r++) {
        uint32_t i = idx[r];
        int32_t y = 35 + r * 27, l = lev[i];
        uint16_t c = w_mirror ? LK_SIGNAL : lk_blend(LK_DIM, LK_INK, l >> 6);
        wave_row(y, 5 + (l * 7 >> 15), pitch[TONES] - pitch[i], c);
        put_num(put_str(b, w_mirror ? "X" : "/"), d[i], 0);
        lk_label(ROW_W + 6, y - 5, b, w_mirror ? LK_SIGNAL : LK_DIM);
        fmt_note(b, pitch[i]);
        lk_label_right((int32_t)LK_W, y - 5, b, c);
    }
    if (!n) lk_label(0, 60, "ALL FOUR TONES ARE OFF", LK_DIM);
    lk_pic_end();
}

/* --- EDIT TONE: two cycles of the wave on the left; on the right the voice's colour, its harmonics standing under the
 * two formants */
static int32_t bell(int32_t x, int32_t at, int32_t wide)   /* a soft hill, 0..256 */
{
    int32_t d = x - at;
    if (d < 0) d = -d;
    if (d >= wide) return 0;
    int32_t c = cosq((uint32_t)d * (QUARTER_TURN / (uint32_t)wide)) >> 7;
    return c * c >> 8;
}
static void draw_tone_pic(void)
{
    lk_pic_begin();
    int32_t W = 88, mid = 66, prev = mid;
    const int16_t *w = wv_buf[wv_ix & 1u] + 2u * WV_LEN;
    lk_label(0, 0, "WAVE", LK_DIM);
    lk_hline_dotted(0, W - 1, mid, LK_FAINT);
    for (int32_t x = 0; x < W; x++) {
        int32_t y = mid - w[((uint32_t)x * 2u * WV_LEN / (uint32_t)W) % WV_LEN] * 42 / 26000;
        if (x) cv_line(x - 1, prev, x, y, LK_INK);
        prev = y;
    }
    int32_t x0 = 108, S = (int32_t)LK_W - x0, base = 116, fo = pat.v[PR_FORMANT], br = 30 + pat.v[PR_BRIGHT] * S / 90;
    int32_t p1 = 14 + pat.v[PR_COLOUR] * 34 / 100, p2 = 44 + pat.v[PR_COLOUR] * 32 / 100;
    lk_label(x0, 0, "COLOUR", LK_DIM);
    cv_rect(x0, base, S, 1, LK_FAINT);
    for (int32_t x = 0; x < S; x += 3) {
        int32_t h = (100 - fo * 3 / 4) * 60 / 100 * (S * 2 - x) / (S * 2), f = fo * (bell(x, p1, 22) * 84 + bell(x, p2, 18) * 64) / 25600;
        h += f;
        if (x > br) h = h * 14 / (14 + x - br);
        h = clampi(h, 1, 98);
        cv_rect(x0 + x, base - h, 1, h, lk_blend(LK_GREY, LK_SIGNAL, clampi(f * 6, 0, 256)));
    }
    cv_rect(x0 + p1, base + 3, 1, 4, LK_SIGNAL);
    cv_rect(x0 + p2, base + 3, 1, 4, LK_SIGNAL);
    lk_pic_end();
}

/* --- EDIT MIX: the tones where they stand, left to right, as tall as they are loud */
static void draw_mix_pic(void)
{
    lk_pic_begin();
    int32_t base = 104, bal = ((int32_t)pat.v[PR_BALANCE] - 50) * 655, n = 0;
    const uint8_t *d = side_div();
    char b[6];
    cv_rect(0, base, (int32_t)LK_W, 1, LK_FAINT);
    for (uint32_t i = 0; i < TONES; i++) n += d[i] != 0;
    for (uint32_t i = 0; i < NP; i++) {
        int32_t lv = 0, x = 108 + mul15(tone_pan[i], pat.v[PR_WIDTH] * 327) * 104 / 32768;
        if (i < TONES && d[i]) {
            int32_t r = 0;
            for (uint32_t j = 0; j < TONES; j++) if (j != i && d[j] && (d[j] < d[i] || (d[j] == d[i] && j < i))) r++;
            int32_t low = n > 1 ? r * Q15 / (n - 1) : Q15 / 2;
            lv = 26000 - mul15(bal > 0 ? mul15(bal, Q15 - low) : mul15(-bal, low), 24000);
        } else if (i == TONES) lv = pat.v[PR_NOTE] * 200;
        if (!lv) continue;
        if (pat.v[PR_WIDTH] < 24u) x = 28 + (int32_t)i * 40;     /* (nearly MONO: side by side, so they can be seen) */
        int32_t h = lv * 80 / 26000, dr = pat.v[PR_DRIFT] / 14;
        if (dr) cv_rect(x - dr, base - h, 2 * dr + 1, h, LK_FAINT);
        cv_rect(x, base - h, 1, h, i == TONES ? LK_SIGNAL : LK_INK);
        cv_rect(x - 2, base - h - 2, 5, 3, i == TONES ? LK_SIGNAL : LK_INK);
        if (i == TONES) put_str(b, "NOTE"); else put_num(put_str(b, "/"), d[i], 0);
        lk_label(clampi(x - text_w(&LK_TINY, b) / 2, 0, (int32_t)LK_W - 24), base + 5, b, i == TONES ? LK_SIGNAL : LK_DIM);
    }
    lk_label(0, 0, pat.v[PR_WIDTH] < 24u ? "SIDE BY SIDE, SO YOU SEE THEM" : "LEFT", LK_DIM);
    if (pat.v[PR_WIDTH] >= 24u) lk_label_right((int32_t)LK_W, 0, "RIGHT", LK_DIM);
    lk_pic_end();
}

/* --- ENV: the loudness of a chord held for a while and let go; a violet mark where the newest note is */
static void draw_env_pic(void)
{
    lk_pic_begin();
    int32_t W = (int32_t)LK_W, base = 112, H = 96;
    uint32_t total = 16000u, atk = time_ms[atk_index()], held_until = 9000u;
    int64_t a = 0, sus = (int64_t)pat.v[PR_SUS] * (1 << 24) / 100;
    int32_t prev = base;
    uint8_t peaked = 0;
    uint32_t dfall = fall_q24[dec_index()], rfall = fall_q24[rel_index()];
    uint32_t blocks = total * 2756u / 1000u / (uint32_t)W;
    cv_rect(0, base, W, 1, LK_FAINT);
    int32_t hx = (int32_t)(held_until * (uint32_t)W / total);
    for (int32_t y = base - H; y < base; y += 3) cv_pset(hx, y, LK_FAINT);
    for (int32_t x = 0; x < W; x++) {
        uint32_t t = (uint32_t)x * total / (uint32_t)W;
        if (t < atk && t < held_until) a = (int64_t)(t * 1000u / atk) * 16777;
        else for (uint32_t k = 0; k < blocks; k++) {
            if (!peaked && t < held_until) { a = (int64_t)1 << 24; peaked = 1; }
            else if (t < held_until) a = sus + (((a - sus) * dfall) >> 24);
            else a = (a * rfall) >> 24;
        }
        int32_t y = base - (int32_t)((a * H) >> 24);
        if (x) cv_line(x - 1, prev, x, y, LK_INK);
        prev = y;
    }
    if (newest_pub >= 0) cv_rect(0, base - v_env_pub[newest_pub] * H / 32768 - 1, 6, 3, LK_SIGNAL);
    lk_label(0, 0, "LOUDNESS", LK_DIM);
    lk_label(hx + 4, 0, "KEY UP", LK_DIM);
    lk_label_right(W, base + 4, "16 S", LK_FAINT);
    lk_pic_end();
}

/* --- FX: the reverb as a field of hairlines, the ensemble as three lines drifting apart, the echo's repeats */
static void draw_fx_pic(void)
{
    lk_pic_begin();
    int32_t base = 112, W = (int32_t)LK_W;
    cv_rect(0, base, W, 1, LK_FAINT);
    int32_t r = 8 + pat.v[PR_SPACE] * 26 / 100, cx = 34, hmax = 16 + pat.v[PR_REVERB] * 74 / 100;
    uint16_t rc = lk_blend(LK_FAINT, LK_GREY, pat.v[PR_REVERB] * 256 / 100);
    for (int32_t dx = -r; dx <= r && pat.v[PR_REVERB]; dx += 2) {
        int32_t h = hmax - hmax * (dx < 0 ? -dx : dx) / (r + 1);
        if (h > 0) cv_rect(cx + dx, base - h, 1, h, rc);
    }
    int32_t sp = pat.v[PR_ENS] * 9 / 100;
    for (int32_t k = -1; k <= 1; k++) {
        if (k && !sp) continue;
        int32_t prev = 0;
        for (int32_t y = 0; y <= 84; y++) {
            int32_t x = 106 + k * sp * 5 / 3 + ((sinq((uint32_t)y * 38000000u + (uint32_t)k * 900000000u) * sp) >> 15);
            if (y) cv_line(prev, base - y + 1, x, base - y, k ? LK_DIM : LK_INK);
            prev = x;
        }
    }
    int32_t x = 150, h = 84;
    cv_rect(x, base - h, 1, h, LK_INK);
    x += 14;
    h = 8 + 72 * pat.v[PR_ECHO] / 100;
    int32_t fb = 6000 + pat.v[PR_ECHO] * 180;
    for (uint32_t k = 0; k < 8u && x < W && h > 1 && pat.v[PR_ECHO]; k++) { cv_rect(x, base - h, 1, h, LK_SIGNAL); x += 14; h = h * fb >> 15; }
    lk_label(0, 0, "REVERB", LK_DIM);
    lk_label(80, 0, "ENSEMBLE", LK_DIM);
    lk_label(150, 0, "ECHO", LK_DIM);
    lk_pic_end();
}

/* --- LFO: its shape, a dot where it is */
static int32_t lfo_shape_at(uint32_t ph, uint8_t shape)
{
    switch (shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM: { uint32_t s = ((ph >> 29) + 1u) * 2654435761u; return (int32_t)(s >> 16) - 32768; }
    default: return sinq(ph);
    }
}
static void draw_lfo_pic(void)
{
    lk_pic_begin();
    uint8_t shape = pat.v[PR_LFO_SHAPE];
    int32_t mid = (int32_t)LK_PIC_H / 2, depth = pat.v[PR_LFO_ON] ? pat.v[PR_LFO_DEPTH] : 0, prev = mid;
    int32_t amp = depth ? 8 + depth * 46 / 100 : 30;
    uint16_t c = depth ? LK_INK : LK_DIM;
    lk_hline_dotted(0, LK_W - 1, mid, LK_FAINT);
    for (uint32_t x = 0; x < LK_W; x++) {
        int32_t y = mid - lfo_shape_at(x * (0xFFFFFFFFu / LK_W), shape) * amp / 32768;
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    if (pat.v[PR_LFO_ON]) {
        uint32_t ph = lfo_ph_pub;
        int32_t x = (int32_t)((ph >> 16) * LK_W >> 16);
        cv_rect(x - 2, mid - lfo_shape_at(ph, shape) * amp / 32768 - 2, 5, 5, LK_SIGNAL);
    }
    lk_label(0, 0, lfo_target_names[pat.v[PR_LFO_TGT] % LFO_TARGETS], depth ? LK_INK : LK_DIM);
    lk_pic_end();
}

/* --- ARP: a lane for each tone, the highest on top: how it swells and falls back as the wave passes; the line is now */
static uint32_t tones_sorted(uint8_t *idx)      /* the tones that are on, high to low */
{
    const uint8_t *d = side_div();
    uint32_t n = 0;
    for (uint8_t i = 0; i < TONES; i++) if (d[i]) idx[n++] = i;
    for (uint32_t i = 1; i < n; i++) { uint8_t t = idx[i]; int32_t j = (int32_t)i - 1; while (j >= 0 && d[idx[j]] > d[t]) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = t; }
    return n;
}
static void draw_arp_pic(void)
{
    lk_pic_begin();
    uint8_t idx[TONES], on = pat.v[PR_ARP_ON];
    uint32_t n = tones_sorted(idx), order = pat.v[PR_ARP_ORDER], per = arp_period(n, order);
    int32_t x0 = 28, W = (int32_t)LK_W - x0, lh = 32, H = lh - 10;
    int32_t wide = 140 + pat.v[PR_ARP_BLEND] * 420 / 100, dep = pat.v[PR_ARP_DEPTH] * 327;
    int32_t now = (int32_t)((arp_pos_q24 >> 16) % (per * 256u)), nx = x0 + now * W / (int32_t)(per * 256u);
    char b[6];
    for (uint32_t r = 0; r < n; r++) {
        int32_t base = (int32_t)(r + 1u) * lh - 4, prev = 0;
        cv_rect(x0, base, W, 1, LK_FAINT);
        for (int32_t x = 0; x < W; x++) {
            int32_t w = arp_weight(r, n, x * (int32_t)(per * 256u) / W, order, wide), l = Q15 - dep + mul15(w, dep);
            int32_t y = base - ((l * H) >> 15);
            if (x) cv_line(x0 + x - 1, prev, x0 + x, y, on ? LK_INK : LK_DIM);
            prev = y;
        }
        int32_t l = Q15 - dep + mul15(arp_weight(r, n, now, order, wide), dep);
        put_num(put_str(b, "/"), side_div()[idx[r]], 0);
        lk_label(0, base - 10, b, on ? lk_blend(LK_DIM, LK_SIGNAL, l >> 7) : LK_DIM);
        if (on) cv_rect(nx - 2, base - ((l * H) >> 15) - 1, 5, 3, LK_SIGNAL);
    }
    if (on) for (int32_t y = 0; y < (int32_t)n * lh; y += 3) cv_pset(nx, y, LK_SIGNAL);
    lk_pic_end();
}

/* --- SEQ: the row. Each chord a stretch as wide as it is long, its tones four lines at their pitch, sliding into the
 * next chord's; the chord sounding (or chosen, while stopped) violet */
static int32_t chord_tone(const chord_t *c, uint32_t i) { return seq_pitch_of(c->note) - (under_q16[c->div[i] % (DIV_MAX + 1u)] >> 8); }
static void draw_seq_pic(void)
{
    lk_pic_begin();
    chord_t c[CHORDS + 1u];
    uint32_t n = rec_on && rec_fresh ? 0 : seq.n, total = 0;
    for (uint32_t i = 0; i < n; i++) c[i] = seq.c[i];
    uint8_t open = rec_open && n < CHORDS;
    if (open) { c[n].note = taking.note; c[n].beats = (uint8_t)taking_beats(); for (uint32_t i = 0; i < TONES; i++) c[n].div[i] = taking.div[i]; n++; }
    if (!n) {
        lk_label(0, 50, rec_on ? "HOLD A KEY" : "REC, THEN HOLD KEYS", rec_on ? LK_SIGNAL : LK_DIM);
        lk_label(0, 64, "EACH CHORD LASTS AS LONG AS IT", LK_DIM);
        lk_label(0, 76, "IS HELD, UP TO EIGHT OF THEM", LK_DIM);
        lk_pic_end();
        return;
    }
    int32_t lo = 1 << 20, hi = -(1 << 20), top = 16, H = 90, W = (int32_t)LK_W;
    for (uint32_t i = 0; i < n; i++) {
        total += c[i].beats;
        for (uint32_t k = 0; k < TONES; k++) if (c[i].div[k]) { int32_t p = chord_tone(&c[i], k); if (p < lo) lo = p; if (p > hi) hi = p; }
    }
    if (hi - lo < 1536) { hi += 768; lo -= 768; }
    int32_t cur = open ? (int32_t)n - 1 : clk_run ? seq_at_pub : (int32_t)chord_sel;
    uint32_t at = 0;
    int32_t py[TONES] = {0};
    uint8_t pon[TONES] = {0};
    char b[8];
    for (uint32_t i = 0; i < n; i++) {
        int32_t x0 = (int32_t)(at * (uint32_t)W / total), x1 = (int32_t)((at + c[i].beats) * (uint32_t)W / total);
        uint16_t col = (int32_t)i == cur ? LK_SIGNAL : LK_INK;
        int32_t gl = clampi((x1 - x0) / 4, 2, 8);
        if (i) for (int32_t y = 0; y < (int32_t)LK_PIC_H; y += 4) cv_pset(x0, y, LK_DIM);
        for (uint32_t k = 0; k < TONES; k++) {
            if (!c[i].div[k]) { pon[k] = 0; continue; }
            int32_t y = top + H - (chord_tone(&c[i], k) - lo) * H / (hi - lo);
            if (i && pon[k]) cv_line(x0, py[k], x0 + gl, y, LK_DIM);
            cv_rect(x0 + (i && pon[k] ? gl : 2), y, x1 - x0 - (i && pon[k] ? gl : 2), (int32_t)i == cur ? 2 : 1, col);
            py[k] = y;
            pon[k] = 1;
        }
        fmt_note(b, seq_pitch_of(c[i].note));
        if (x1 - x0 >= 20) lk_label(x0 + 3, 0, b, col);
        put_num(b, c[i].beats, 0);
        if (x1 - x0 >= 14) lk_label(x0 + 3, (int32_t)LK_PIC_H - 11, b, LK_DIM);
        at += c[i].beats;
    }
    if (clk_run && seq_at_pub >= 0 && !open) cv_rect((int32_t)(seq_where_pub * (uint32_t)W / (total * 24u)), 12, 1, H + 10, LK_SIGNAL);
    lk_pic_end();
}
static void draw_seq_cells(void)
{
    char v[24];
    uint32_t n = seq.n, k = chord_sel < n ? chord_sel : 0;
    if (n) put_num(put_str(put_num(v, (int32_t)k + 1, 0), " / "), (int32_t)n, 0);
    lk_cell(0, "CHORD", n ? v : "NONE", -1, 0, !n);
    fmt(v, seq.c[k].beats, seq.c[k].beats == 1u ? " BEAT" : " BEATS");
    lk_cell(1, "LENGTH", n ? v : "-", n ? seq.c[k].beats * 256 / (int32_t)BEATS_MAX : -1, 0, !n);
    param_cell(2, PR_SQ_GLIDE, 0);
    param_cell(3, PR_SQ_SPEED, 0);
}

/* --- GLO: the twelve notes in a row from the key, the key violet, the scale's notes white */
static void draw_glo_pic(void)
{
    lk_pic_begin();
    cv_text(0, 6, &LK_BIG, pc_names[set.key % 12u], LK_SIGNAL, LK_BG);
    lk_label(48, 10, scales[scale_now.scale].name, LK_INK);
    lk_label(48, 22, "ITS UNDERTONES STAY PURE", LK_DIM);
    int32_t cw = (int32_t)LK_W / 12, y = 64, h = 40;
    for (uint32_t i = 0; i < 12u; i++) {
        uint32_t pc = (set.key + i) % 12u;
        int32_t x = (int32_t)i * cw;
        uint8_t in = scale_contains((uint8_t)pc) != 0, root = i == 0;
        uint16_t c = root ? LK_SIGNAL : in ? LK_INK : LK_FAINT;
        if (in || root) cv_rect(x + 2, y, cw - 4, h, c);
        else { cv_rect(x + 2, y, cw - 4, 1, c); cv_rect(x + 2, y + h - 1, cw - 4, 1, c); cv_rect(x + 2, y, 1, h, c); cv_rect(x + cw - 3, y, 1, h, c); }
        lk_label(x + 2, y + h + 4, pc_names[pc], root ? LK_SIGNAL : in ? LK_INK : LK_DIM);
    }
    lk_pic_end();
}

static void draw_glo_cells(void)
{
    char v[24];
    if (glo_page2) {
        put_str(put_num(v, set.concert, 1), " CENTS");
        lk_cell(0, "CONCERT", set.concert ? v : "A = 440", (set.concert + 50) * 256 / 100, set.concert != 0, 0);
        if (set.ch) fmt(v, set.ch, "");
        lk_cell(1, "MIDI CH", set.ch ? v : "OMNI", -1, 0, 0);
        lk_cell(2, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", -1, 0, 0);
        lcd_fill(LK_X + LK_CELL_W, LK_CELL_Y + LK_CELL_H + 2u, LK_W - LK_CELL_W, LK_CELL_H, LK_BG);
        return;
    }
    lk_cell(0, "KEY", pc_names[set.key % 12u], -1, 0, 0);
    lk_cell(1, "SCALE", scales[scale_now.scale].name, -1, 0, 0);
    param_cell(2, PR_GLIDE, 0);
    fmt(v, (int32_t)bpm_now(), clk_ext() ? " MIDI" : " BPM");
    lk_cell(3, "TEMPO", v, (int32_t)(set.tempo - 40u) * 256 / 200, 0, 0);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}

static void param_turn(uint8_t id, int32_t d)
{
    if (!d || id >= NPARAM) return;
    pat.v[id] = (uint8_t)step_clamp(pat.v[id], d * pdef[id].step, pdef[id].lo, pdef[id].hi);
    if (id == PR_LFO_DEPTH && d > 0) pat.v[PR_LFO_ON] = 1;
}
static int8_t knob_param(uint8_t page, uint32_t k)   /* the setting a knob turns on a page (-1: not a sound's) */
{
    switch (page) {
    case P_HOME: return (int8_t)((pat.v[PR_SIDE] ? PR_B : PR_A) + k);
    case P_FX: return (int8_t)(PR_SPACE + k);
    case P_EDIT: return (int8_t)((sel == E_TONE ? PR_WAVE : PR_NOTE) + k);
    case P_ENV: return (int8_t)(PR_ATK + k);
    case P_LFO: return (int8_t)(PR_LFO_TGT + k);
    case P_ARP: return (int8_t)(PR_ARP_RATE + k);
    case P_SEQ: return k == 2u ? (int8_t)PR_SQ_GLIDE : k == 3u ? (int8_t)PR_SQ_SPEED : -1;
    case P_GLO: return !glo_page2 && k == 2u ? (int8_t)PR_GLIDE : -1;
    default: return -1;
    }
}
static void edit_page(uint8_t page, const int32_t s[4])
{
    for (uint32_t k = 0; k < 4u; k++) {
        if (!s[k]) continue;
        int8_t id = knob_param(page, k);
        if (id >= 0) { param_turn((uint8_t)id, s[k]); continue; }
        if (page == P_SEQ && seq.n) {
            if (chord_sel >= seq.n) chord_sel = 0;
            if (k == 0) chord_sel = (uint8_t)step_clamp(chord_sel, s[k], 0, seq.n - 1);
            if (k == 1) { seq.c[chord_sel].beats = (uint8_t)step_clamp(seq.c[chord_sel].beats, s[k], 1, BEATS_MAX); row_yours = 1; }
        } else if (page == P_GLO && glo_page2) {
            if (k == 0) set.concert = (int8_t)step_clamp(set.concert, s[k], -50, 50);
            if (k == 1) { set.ch = (uint8_t)step_clamp(set.ch, s[k], 0, 16); midi_ch = set.ch; }
            if (k == 2) { set.sync_int = s[k] > 0; clock_set_sync(set.sync_int); }
        } else if (page == P_GLO) {
            if (k == 0) set.key = (uint8_t)((set.key + 120 + s[k]) % 12);
            if (k == 1) set.scale = (uint8_t)(((int32_t)set.scale + (int32_t)SCALE_COUNT * 4 + s[k]) % (int32_t)SCALE_COUNT);
            if (k == 3) { set.tempo = (uint8_t)step_clamp(set.tempo, s[k], 40, 240); clk_tempo = set.tempo; }
            scale_apply();
        }
    }
}

static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_FX: return P_FX;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}

/* the header: each page its number, its name; violet while something is being made */
static uint32_t page_number(uint8_t page)
{
    switch (page) {
    case P_HOME: return 1;
    case P_EDIT: return 2u + sel;
    case P_ENV: return 4;
    case P_FX: return 5;
    case P_LFO: return 6;
    case P_ARP: return 7;
    case P_SEQ: return 8;
    default: return glo_page2 ? 10u : 9u;
    }
}
static const char *page_name(uint8_t page)
{
    switch (page) {
    case P_HOME: return w_mirror ? "MIRROR" : pat.v[PR_SIDE] ? "SIDE B" : "SIDE A";
    case P_EDIT: return sel == E_TONE ? "TONE" : "MIX";
    case P_ENV: return "ENV";
    case P_FX: return "SPACE";
    case P_LFO: return pat.v[PR_LFO_ON] ? "LFO ON" : "LFO OFF";
    case P_ARP: return pat.v[PR_ARP_ON] ? "ARP ON" : "ARP OFF";
    case P_SEQ: return rec_on ? "SEQ REC" : clk_run ? "SEQ PLAY" : "SEQ";
    default: return glo_page2 ? "GLOBAL 2" : "GLOBAL";
    }
}
static uint8_t page_hot(uint8_t page) { return (page == P_SEQ && rec_on) || (page == P_HOME && w_mirror); }

static void draw_hint(uint8_t page)
{
    static char b[40];
    if (latch_on && (page == P_HOME || page == P_ARP)) { lk_footer("LATCH  HOLD ARP: LET GO", LK_SIGNAL); return; }
    switch (page) {
    case P_HOME: {
        char n[24];
        preset_name(preset, n);
        put_str(put_str(put_str(b, n), ": "), mixture_name(side_div()));
        lk_footer(b, LK_DIM);
        return;
    }
    case P_EDIT: lk_footer(sel == E_TONE ? "EDIT: MIX" : "EDIT: TONE", LK_DIM); return;
    case P_ENV: lk_footer("A CHORD, HELD AND LET GO", LK_DIM); return;
    case P_FX: lk_footer("THE ECHO: A DOTTED EIGHTH", LK_DIM); return;
    case P_LFO: lk_footer("LFO AGAIN: ON / OFF", LK_DIM); return;
    case P_ARP: lk_footer("ARP: ON / OFF   HOLD ARP: LATCH", LK_DIM); return;
    case P_SEQ:
        if (rec_on) lk_footer(rec_open ? "LET GO: THE CHORD ENDS" : "REC: DONE", LK_SIGNAL);
        else if (seq.n) { put_str(put_str(b, "TONES: "), mixture_name(seq.c[chord_sel < seq.n ? chord_sel : 0].div)); lk_footer(b, LK_DIM); }
        else lk_footer("REC: RECORD CHORDS", LK_DIM);
        return;
    default: lk_footer(glo_page2 ? "GLO: KEY AND SCALE" : "KEYS: THE KEY   GLO: PAGE 2", LK_DIM); return;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t page_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(sel); MIX(set.key); MIX(set.scale); MIX(set.concert); MIX(set.octave); MIX(w_mirror); MIX(glo_page2);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    int32_t v = newest_pub;
    switch (page) {
    case P_HOME:
        MIX(v); MIX(last_note); MIX(seq_at_pub);
        if (v >= 0) for (uint32_t i = 0; i < NP; i++) { MIX(p_pitch_pub[v][i] >> 5); MIX(p_lev_pub[v][i] >> 11); }
        break;
    case P_EDIT: MIX(wv_ix); break;
    case P_ENV: MIX(v < 0 ? -1 : v_env_pub[v] >> 9); break;
    case P_LFO: MIX(lfo_ph_pub >> 25); break;
    case P_ARP: if (pat.v[PR_ARP_ON]) MIX(arp_pos_q24 >> 20); break;
    case P_SEQ:
        MIX(seq.n); MIX(seq_at_pub); MIX(rec_on); MIX(rec_open); MIX(rec_fresh); MIX(chord_sel); MIX(xpose); MIX(clk_run);
        if (clk_run) MIX(seq_where_pub >> 2);
        if (rec_open) MIX(taking_beats());
        for (uint32_t i = 0; i < seq.n; i++) { MIX(seq.c[i].note); MIX(seq.c[i].beats); for (uint32_t k = 0; k < TONES; k++) MIX(seq.c[i].div[k]); }
        break;
    default: break;
    }
    return h;
}
static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(glo_page2); MIX(sel); MIX(set.key); MIX(set.concert); MIX(set.scale); MIX(w_mirror);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    if (page == P_HOME) MIX(last_note);
    if (page == P_SEQ) { MIX(seq.n); MIX(chord_sel); MIX(seq.c[chord_sel % CHORDS].beats); }
    if (page == P_GLO) { MIX(set.tempo); MIX(set.ch); MIX(set.sync_int); MIX(bpm_now()); MIX(clk_ext()); }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t whole)
{
    switch (page) {
    case P_HOME: draw_home_pic(); break;
    case P_FX: draw_fx_pic(); break;
    case P_EDIT: if (sel == E_TONE) draw_tone_pic(); else draw_mix_pic(); break;
    case P_ENV: draw_env_pic(); break;
    case P_LFO: draw_lfo_pic(); break;
    case P_ARP: draw_arp_pic(); break;
    case P_SEQ: draw_seq_pic(); break;
    default: draw_glo_pic(); break;
    }
    if (!whole) return;
    if (page == P_SEQ) { draw_seq_cells(); return; }
    if (page == P_GLO) { draw_glo_cells(); return; }
    for (uint32_t k = 0; k < 4u; k++) param_cell(k, (uint8_t)knob_param(page, k), page == P_HOME && w_mirror);
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

/* ----------------------------------------------------------------------------------------------- the loop */
#define NBTN 18u
static void app_main(void)
{
    uint32_t held_since[NBTN] = {0};
    uint32_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u;
    static uint8_t key_note[27];                /* (the note each key plays: OCT may move while it is down) */
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    pdef_init();
    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set.ver = SET_VER; set.ch = 0; set.sync_int = 0; set.tempo = 120; set.key = 0; set.scale = 0;
        set.octave = 0; set.concert = 0;
    }
    if (set.ch > 16u) set.ch = 0;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 120;
    if (set.key > 11u) set.key = 0;
    if (set.scale >= SCALE_COUNT) set.scale = 0;
    if (set.octave < -2 || set.octave > 2) set.octave = 0;
    if (set.concert < -50 || set.concert > 50) set.concert = 0;
    set.sync_int &= 1u;
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    scale_apply();
    presets_init();
    preset_load(0);
    sound_publish();

    draw_boot_logo();
    uint32_t boot_started = fm1_ms;
    for (;;) {
        if (mirror_poll()) drawn_page = 0xFF;
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* ---- buttons: pages on press; holds; taps on release */
        for (uint32_t i = 0; i < NBTN; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= ~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= bit; else was_on_page &= ~bit;
                    page = to;
                }
                if (i == BTN_OCT_DOWN || i == BTN_OCT_UP) {
                    set.octave = (int8_t)step_clamp(set.octave, i == BTN_OCT_UP ? 1 : -1, -2, 2);
                    char *p = put_str(msg, "KEYS: OCTAVE ");
                    if (set.octave) put_num(p, set.octave, 1); else put_str(p, "0");
                    say(msg);
                }
            }
            if ((held_b & bit) && !(long_done & bit) && !(b & bit)) {
                uint32_t held = now - held_since[i];
                if (i == BTN_SEL && held >= MIRROR_MS) { long_done |= bit; w_mirror = 1; }
                if (i == BTN_SEQ && held >= LONG_MS && page == P_SEQ) { long_done |= bit; rec_stop(); seq.n = 0; chord_sel = 0; row_yours = 1; say("THE ROW IS CLEARED"); }
                if (i == BTN_ARP && held >= LONG_MS) { long_done |= bit; latch_set(!latch_on); }
            }
            if ((rel & bit) && (long_done & bit) && i == BTN_SEL) w_mirror = 0;
            if ((rel & bit) && !(long_done & bit)) {
                if (i == BTN_SEL) side_flip();
                if (i == BTN_EDIT && (was_on_page & bit)) sel = (uint8_t)((sel + 1u) % EDIT_PAGES);
                if (i == BTN_GLO && (was_on_page & bit)) glo_page2 = !glo_page2;
                if (i == BTN_LFO && (was_on_page & bit)) { pat.v[PR_LFO_ON] = !pat.v[PR_LFO_ON]; say(pat.v[PR_LFO_ON] ? "LFO ON" : "LFO OFF"); }
                if (i == BTN_ARP && (was_on_page & bit)) { pat.v[PR_ARP_ON] = !pat.v[PR_ARP_ON]; say(pat.v[PR_ARP_ON] ? "ARP ON" : "ARP OFF"); }
                if (i == BTN_PLAY) {
                    if (rec_on) { take_end(); rec_stop(); }
                    if (!clk_run && !seq.n) say("NO CHORDS YET: REC FIRST");
                    clock_toggle();
                }
                if (i == BTN_REC) {
                    if (rec_on) { take_end(); rec_stop(); say(rec_fresh ? "NOTHING RECORDED" : "RECORDED: PRESS PLAY"); }
                    else {
                        if (clk_run) clock_stop();
                        rec_on = rec_fresh = 1;
                        rec_open = 0;
                        page = P_SEQ;
                        say("REC: HOLD KEYS, ONE BY ONE");
                    }
                }
            }
        }
        if (b & (1u << BTN_SAVE)) {             /* SAVE: the sound and its chords into a USER slot, and the settings */
            uint8_t slot = preset >= FACTORY ? preset : last_user;
            pat.n = seq.n;
            for (uint32_t i = 0; i < CHORDS; i++) pat.c[i] = seq.c[i];
            store.user[slot - FACTORY] = pat;
            store.magic = PRESET_MAGIC;
            all_off();
            int ok = blob_save(PRESET_BLOB, &store, sizeof store) >= 0;
            settings_save(&set, sizeof set);
            preset = last_user = slot;
            char *p = put_str(msg, ok ? "SAVED TO " : "COULD NOT SAVE ");
            preset_name(slot, p);
            say(msg);
        }

        /* ---- encoders: SELECT the SLIDE; ALGORITHM a mixture (on the SEQ page: the chosen chord's); PRESETS a sound */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) {
            char v[16];
            param_turn(PR_SLIDE, e);
            fmt_param(v, PR_SLIDE);
            put_str(put_str(msg, "SLIDE A / B, MIRROR: "), v);
            say(msg);
        }
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            uint8_t *d = page == P_SEQ && seq.n && !rec_on ? seq.c[chord_sel < seq.n ? chord_sel : 0].div : side_div();
            mixture_turn(d, e);
            if (d != side_div()) { row_yours = 1; chords_publish(); }
            put_str(put_str(msg, "TONES: "), mixture_name(d));
            say(msg);
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e) {
            all_off();
            if (rec_on) rec_stop();
            preset_load((uint8_t)step_clamp(preset, e, 0, FACTORY + USERS - 1));
            preset_name(preset, msg);
            say(msg);
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) edit_page(page, steps);

        /* ---- the keys (GLO: the key) */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys, up = prev_keys & ~keys;
        prev_keys = keys;
        for (uint32_t k = 0; k < 27u; k++) {
            if ((up >> k & 1u) && key_note[k]) { play(0, key_note[k]); key_note[k] = 0; }
            if (down >> k & 1u) {
                uint8_t note = (uint8_t)(lowest_note() + (int32_t)k);
                if (page == P_GLO) { glo_key(note); say(say_glo_key()); }
                else { key_note[k] = note; play(1, note); }
            }
        }

        midi_poll(0);
        sound_publish();
        if (rec_open && fm1_ms - taking.t0 > (BEATS_MAX + 1u) * 60000u / bpm_now()) take_end();   /* (32 beats: the longest) */
        if (message && now - message_at > 1500u) message = 0;

        /* ---- LEDs: the keys held lit, the scale's notes glow (CHROMATIC: the key). SEL: glows on side B, lit in MIRROR */
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t n = lowest_note() + (int32_t)k, pc = (n + 1200) % 12;
            fm1_led_key(KEY_LED(k), keys >> k & 1u);
            fm1_led_key_glow(KEY_LED(k), scale_now.scale ? scale_contains((uint8_t)pc) : pc == set.key % 12u);
        }
        static uint32_t beat_seen, beat_t;
        if (clk_ui_beat != beat_seen) { beat_seen = clk_ui_beat; beat_t = now; }
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key_glow(BTN_FX, pat.v[PR_REVERB] || pat.v[PR_ECHO] || pat.v[PR_ENS]);
        fm1_led_key(BTN_SEL, w_mirror);
        fm1_led_key_glow(BTN_SEL, pat.v[PR_SIDE]);
        fm1_led_key(BTN_OCT_UP, set.octave > 0);
        fm1_led_key(BTN_OCT_DOWN, set.octave < 0);
        fm1_led_key(BTN_PLAY, clk_run && now - beat_t > 90u);
        fm1_led_key(BTN_REC, rec_on && (now / 300u) % 2u == 0);
        fm1_led_key(BTN_HOME, page == P_HOME || lim_pub < 26000);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key_glow(BTN_SEQ, seq.n != 0);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV);
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, pat.v[PR_LFO_ON] && pat.v[PR_LFO_DEPTH]);
        fm1_led_key(BTN_ARP, page == P_ARP || (latch_on && (now / 400u) % 2u == 0));
        fm1_led_key_glow(BTN_ARP, pat.v[PR_ARP_ON]);
        fm1_led_key(BTN_GLO, page == P_GLO);
        fm1_led_key(BTN_SAVE, message && message == msg && now - message_at < 1500u && preset >= FACTORY);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (whole) {
            lk_frame();
            drawn_page = page;
            drawn_footer = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        uint32_t ts = page_number(page) * 2654435761u ^ (uint32_t)page_hot(page) << 30;
        for (const char *c = page_name(page); *c; c++) ts = (ts ^ (uint8_t)*c) * 16777619u;
        if (ts != title_state) {
            lk_header(page_number(page), page_name(page), page_hot(page));
            title_state = ts;
        }
        uint32_t ps = page_state(page), rs = row_state(page);
        if (whole || ps != drawn_state || rs != drawn_rows) {
            draw_page(page, whole || rs != drawn_rows);
            drawn_state = ps;
            drawn_rows = rs;
        }
        uint32_t fs = 2166136261u;
        const uint32_t parts[] = {(uint32_t)(uintptr_t)message, message_at, page, sel, glo_page2, latch_on, rec_on, rec_open, seq.n,
                                  chord_sel, preset, pat.v[PR_SIDE], (uint32_t)mixture_of(side_div()), (uint32_t)mixture_of(seq.c[chord_sel % CHORDS].div)};
        for (uint32_t i = 0; i < sizeof parts / sizeof parts[0]; i++) fs = (fs ^ parts[i]) * 16777619u;
        if (fs != drawn_footer) {
            if (message) lk_footer(message, LK_INK); else draw_hint(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { lk_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
