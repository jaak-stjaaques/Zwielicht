# ZWIELICHT operator manual

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen: a fast violet wave on top and under it the same wave in grey, five times, each slower than the last; ZWIELICHT, UNDERTONE SYNTHESIZER"></p>

Play a note on almost any instrument and you hear tones **above** it too, at 2, 3, 4 times its speed: the overtones.
ZWIELICHT does the opposite. A key plays one high note, and **under** it sound its **undertones**: the same wave, 2, 3, 4,
5... times **slower**. That is the boot screen: the violet wave is your note, the grey ones are its undertones.

- One key, **a whole chord**. Undertones 4, 5 and 6 together are always a **minor** chord, which is where the dark,
  twilight sound comes from. The four knobs choose the four undertones.
- **Tap SELECT**: the sound slides to a second chord, **side B**. Tap again: back to **A**.
- **Hold SELECT**: **MIRROR**. The undertones turn into overtones, minor opens into major. Let go: it sinks back.
- The **SEQ** is a row of chords, each **as long as you held it**, gliding into one another.
- The **ARP** plays no notes. It is a **wave moving through the chord**, bringing one tone after another forward.

```
 a key ─► the NOTE ──┬─ divided by TONE 1 ─┐
 (or the SEQ)        ├─ divided by TONE 2 ─┤ the ARP's wave   ┌─ COLOUR, FORMANT ─► BRIGHT ─► ENV
                     ├─ divided by TONE 3 ─┤ BALANCE, WIDTH ──┘                               │
                     └─ divided by TONE 4 ─┘                  ENSEMBLE + REVERB + ECHO ◄──────┘─► LIMITER ─► out
```

The idea is from Berlin: Friedrich Trautwein's Trautonium (1930) and the Mixtur‑Trautonium that Oskar Sala built from it
and played all his life.

## The first minute

1. Switch it on, hold a key, and wait: **DUSK** takes its time.
2. While you hold it, **tap SELECT**. The chord slides to side B. Tap again.
3. Now **hold SELECT**, and let go.
4. Turn the four knobs on HOME. Each click is another undertone, and its name is beside it.
5. Press **PLAY**: DUSK comes with four chords. Press **ARP** twice while it plays.
6. **PRESETS** browses the 8 sounds.

## The buttons

| Button | What it does |
| --- | --- |
| **HOME** | The four undertones of the side that plays, A or B. |
| **SEL** | **Tap: A / B**, sliding. **Hold: MIRROR**, until you let go. |
| **EDIT** | Two pages (EDIT again): **TONE** and **MIX**. |
| **ENV** | ATTACK, DECAY, SUSTAIN, RELEASE. |
| **FX** | SPACE, REVERB, ENSEMBLE, ECHO. |
| **LFO** | TARGET, RATE, DEPTH, SHAPE. LFO again: on / off. |
| **ARP** | RATE, BLEND, DEPTH, ORDER. ARP again: on / off. **Hold ARP: LATCH**, on any page. |
| **SEQ** | CHORD, LENGTH, GLIDE, SPEED. Hold SEQ: clear the row. |
| **REC** | Records chords: hold keys, one after another. REC again: done. |
| **PLAY** | Starts and stops the SEQ. |
| **GLO** | KEY, SCALE, GLIDE, TEMPO. GLO again: CONCERT, MIDI CH, SYNC. On GLO, the keys choose the KEY. |
| **OCT− / OCT+** | The keys' octave, −2 .. +2. |
| **SAVE** | The sound and its row of chords into a USER slot (the one you are on, or the last one you used). |

| Encoder | |
| --- | --- |
| **SELECT** | **SLIDE**: how long A / B and MIRROR take, from OFF (at once) to almost 9 seconds. On any page. |
| **ALGORITHM** | A ready-made [mixture](#the-mixtures) for the side that plays (on the SEQ page: for the chosen chord) |
| **PRESETS** | The sounds: 8 factory, 8 USER |

## HOME: the undertones

<p align="center">
  <img src="screenshots/home.png" width="320" alt="HOME, side A: the note E5 as a fast violet wave; under it /4 E3, /5 C3, /6 A2, /8 E2 as slower and slower white waves; A: TONE 1 / 4 E3, TONE 2 / 5 C3, TONE 3 / 6 A2, TONE 4 / 8 E2; DUSK: MINOR">
  <img src="screenshots/sideb.png" width="320" alt="HOME, side B: under the note E5 the waves /3 A3, /4 E3, /6 A2, /9 D2; DUSK: OPEN">
</p>

The violet wave on top is the **note** your key plays (it sounds an octave above the key). Under it, the **four tones**,
the highest first, each drawn as slow as it really is against the note, with its division and its name. A tone grows
taller as it gets louder. While something slides, the waves stretch and shrink with it.

- **TONE 1 .. 4**: the note divided by 1 to 16, or **OFF**. All four on the same number is a unison; `/ 2`, `/ 4`, `/ 8`
  are octaves.
- The header says which side you are on, **SIDE A** or **SIDE B**; the knobs turn the tones of that side.
- The footer names the sound and the mixture (**YOUR OWN** when it is none of the ready-made ones).

The NOTE itself is silent at first; you bring it in on [EDIT MIX](#edit-mix).

## SELECT: A / B and MIRROR

<p align="center"><img src="screenshots/mirror.png" width="320" alt="HOME in MIRROR: all waves violet; under the note E5, X8 E3, X6 B2, X5 G#2, X4 E2; the four values violet"></p>

**Tap SEL**: the four tones slide to the other side's. Hold a key with one hand and tap with the other, and one key gives
you a chord change. The SEL light glows on side B.

**Hold SEL: MIRROR**. Every division becomes a multiplication, and the whole picture turns violet: undertones 4, 5, 6, 8
become **over**tones 4, 5, 6, 8, moved down by octaves so they stay where they were. The outer tones hardly move, the
inner ones do, and minor becomes major. It works on everything that sounds, the SEQ too. Let go, and it sinks back.

The **SELECT** knob sets how long all this takes: **SLIDE**.

## EDIT TONE

<p align="center"><img src="screenshots/tone.png" width="320" alt="EDIT TONE: two cycles of a saw wave on the left; on the right a row of thin lines standing under two hills, violet where the formants are; WAVE SAW, COLOUR 44%, FORMANT 60%, BRIGHT 66%"></p>

- **WAVE**: from a soft **TRIANGLE** over a full **SAW** to a hollow **PULSE**, and everything between.
- **COLOUR**: two resonances that give the sound its vowel, the violet hills in the picture. Turned up, they move up:
  from a dark *oo* to an open *ah*.
- **FORMANT**: how strongly they stand out. OFF: the plain wave.
- **BRIGHT**: how much of the top comes through.

## EDIT MIX

<p align="center"><img src="screenshots/mix.png" width="320" alt="EDIT MIX: the tones /4, /6, NOTE, /5, /8 as thin columns standing from left to right, NOTE violet and shorter; NOTE 40%, BALANCE EVEN, WIDTH 60%, DRIFT 30%"></p>

The tones where they stand between left and right, as tall as they are loud.

- **NOTE**: how much of the played note itself you hear, above its undertones.
- **BALANCE**: more of the **LOW** tones, or of the **HIGH** ones.
- **WIDTH**: how far apart the tones stand, down to **MONO**.
- **DRIFT**: each tone wanders slowly around its pitch, by up to 14 cents. OFF: perfectly pure and still.

## ENV

<p align="center"><img src="screenshots/env.png" width="320" alt="ENV: a line rising, falling a little to the sustain level, held, then falling after KEY UP; ATTACK 316 MS, DECAY 2.7 S, SUSTAIN 90%, RELEASE 2.3 S"></p>

A chord's loudness, held and let go. **ATTACK** goes up to almost 9 seconds, **RELEASE** to many more. The violet mark on
the left is where the newest chord is now.

## FX: the space

<p align="center"><img src="screenshots/fx.png" width="320" alt="FX: the reverb as a triangle of fine lines, the ensemble as three lines drifting apart, the echo as a white line and violet repeats; SPACE 80%, REVERB 46%, ENSEMBLE 36%, ECHO 30%"></p>

- **SPACE**: the size of the room. **REVERB**: how much of it you hear.
- **ENSEMBLE**: the sound against two copies of itself that drift slowly: wider, softer, like many players.
- **ECHO**: a dotted eighth at the tempo; how loud, and how many repeats.

## LFO

<p align="center"><img src="screenshots/lfo.png" width="320" alt="LFO ON: COLOUR; a slow sine wave with a violet point where it is now; TARGET COLOUR, RATE 0.10 HZ, DEPTH 30%, SHAPE SINE"></p>

- **TARGET**: **VIBRATO**, **COLOUR** (the vowel moves), **BALANCE** (the low and the high tones take turns) or
  **VOLUME** (tremolo).
- **RATE**, **DEPTH**, **SHAPE** (SINE, TRIANGLE, SQUARE, RANDOM). The mod wheel sets the DEPTH too.

## ARP: a wave through the chord

<p align="center"><img src="screenshots/arp.png" width="320" alt="ARP ON: four lanes /4, /5, /6, /8, a tone each, each swelling and falling back in turn; a dotted violet line where the wave is now; RATE 1/4, BLEND 50%, DEPTH 80%, ORDER DOWN"></p>

Other arpeggiators chop a chord into notes. This one leaves the chord sounding and moves **through** it: each tone comes
forward as the wave passes, then steps back. The picture has a lane for each tone; the violet line is now.

- **RATE**: how long the wave stays on a tone, from **1 BAR** to **1/16** (D: dotted, T: triplet). In time with the SEQ.
- **BLEND**: low, one tone after another, like separate notes. High, they flow into each other.
- **DEPTH**: how far the others step back. 100%: only the wave is heard. 0%: a plain pad.
- **ORDER**: **DOWN** (from the highest tone), **UP**, or **DOWN UP**.
- **Hold ARP: LATCH**. Let go of the keys and the chord stays, with or without the ARP, so both hands are free. The next key
  starts a new chord. Hold ARP again to let it go.

## SEQ: a row of held chords

<p align="center">
  <img src="screenshots/rec.png" width="320" alt="SEQ REC: four chords, the last one violet and still growing while its key is held; CHORD 3: 2 BEATS">
  <img src="screenshots/seq.png" width="320" alt="SEQ PLAY: four chords E5, G5, G5, D5 of 4, 4, 2 and 3 beats, their tones as lines sliding into the next chord's, the one sounding violet; CHORD 4 / 4, LENGTH 3 BEATS, GLIDE 856 MS, SPEED AS PLAYED">
</p>

There are no steps. Each chord is as long as you hold it.

1. Press **REC**.
2. **Hold a key** for as long as the chord should last, then the next one, up to **eight**. Lengths snap to the nearest beat.
   The time between keys does not count.
3. Going from key to key without a gap works too. So does **SEL while you hold a key**: the same note goes on with the
   other side's tones, as a new chord.
4. **REC** again, then **PLAY**.

Each chord remembers its **note and its four undertones**, so turning the tones between two keys gives every chord its own
colour. The four lines in the picture are the four tones: one voice plays the whole row and never starts again, it only
slides. You can play over it, with A / B, MIRROR and the ARP.

- **CHORD**: chooses one (while stopped it is violet). **ALGORITHM** gives it another mixture.
- **LENGTH**: its length, 1 to 32 beats.
- **GLIDE**: how long the tones take to slide into the next chord.
- **SPEED**: HALF, AS PLAYED, DOUBLE.
- **Hold SEQ**: clear the row.

A new REC replaces the row with its first chord. Factory sounds leave your chords alone; **SAVE** keeps them with the
sound, and a USER sound brings its own back.

## GLO: key, scale and the instrument

<p align="center">
  <img src="screenshots/glo.png" width="320" alt="GLOBAL: a large violet C, CHROMATIC, ITS UNDERTONES STAY PURE; a row of twelve squares, C violet, the others white; KEY C, SCALE CHROMATIC, GLIDE OFF, TEMPO 120 BPM">
  <img src="screenshots/glo2.png" width="320" alt="GLOBAL 2: CONCERT A = 440, MIDI CH OMNI, SYNC AUTO">
</p>

- **KEY**: the home note. **On the GLO pages the keyboard chooses the KEY**, and the SEQ moves with it.
- **SCALE**: 48 scales. The **note** you play sounds as the nearest one of the scale; its **undertones** are never moved,
  they stay pure. **CHROMATIC**, as it starts, leaves every key as it is.
- **GLIDE**: a new chord slides in from the last one.
- **TEMPO**: 40 to 240, for the SEQ, the ARP and the ECHO.
- **GLOBAL 2** (GLO again): **CONCERT** (the whole instrument ±50 cents), **MIDI CH**, **SYNC** (AUTO: a MIDI clock leads;
  INTERNAL: ZWIELICHT's own tempo).

## The mixtures

| Mixture | Divided by | |
| --- | --- | --- |
| **MINOR** | 4 5 6 8 | the undertone chord itself |
| **MINOR LOW** | 8 10 12 16 | the same, an octave down |
| **MINOR WIDE** | 2 5 6 8 | the same, with one tone high above |
| **OPEN** | 3 4 6 9 | fourths and fifths, calm and wide |
| **FIFTHS** | 2 3 4 6 | clear, like an organ |
| **FOURTHS** | 3 4 6 8 | clear, a little suspended |
| **SIXTH** | 5 6 8 10 | minor turned round, warmer |
| **HOLLOW** | 4 6 9 12 | stacked, empty in the middle |
| **NINTH** | 4 6 8 9 | a dark friction at the bottom |
| **DARK SEVENTH** | 4 5 6 7 | the undertones in a row: uneasy |
| **NIGHT** | 5 7 9 12 | off the piano's grid |
| **CLUSTER** | 7 8 9 10 | close together, beating |
| **OCTAVES** | 2 4 8 16 | one note, four octaves deep |
| **ONE** | 4 | a single tone, to start from |

## The sounds

| | |
| --- | --- |
| **DUSK** | The plain sound: MINOR on A, OPEN on B. With four chords in the SEQ. Where to start. |
| **TWO LIGHTS** | A slow pad for A / B: a long SLIDE, the vowel moving. |
| **SLOW WAVES** | The ARP rolling down and up through an open chord. |
| **GLASS HOUR** | Triangles, high and clear, the NOTE itself on top, a big room. |
| **NIGHT TRAIN** | Deep pulses, dark, throbbing with the LFO. |
| **LOW CHOIR** | A strong formant and a wide ensemble: voices, far down. |
| **PIPES** | 1 2 3 4, quick, plain and steady: an organ in a church. |
| **FIRST STAR** | The ARP at its sharpest, upwards, with an echo. |

## Safe for your ears

The output goes through a DC blocker, a peak limiter and a soft ceiling. The sound check (`tests/sound_check.py`) plays the
worst case (four keys and the SEQ, every tone, the formants, the room, the echo and the LFO all the way up): the peak stays
under the ceiling, and it falls silent afterwards.

## MIDI

Notes in (on MIDI CH) play ZWIELICHT; the keys go out. Pitch bend, **CC 1** (the mod wheel: the LFO's depth), **CC 7** (the
volume), program change (the sound), all notes off. **CC 70**: WAVE. **CC 71**: FORMANT. **CC 72**: RELEASE. **CC 73**:
ATTACK. **CC 74**: BRIGHT. **CC 75**: COLOUR. **CC 80**: side A / B. **CC 81**: MIRROR. Clock in: the tempo and the
transport (SYNC AUTO).
