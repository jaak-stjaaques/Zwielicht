# ZWIELICHT

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="ZWIELICHT boot screen: a fast violet wave on top and under it the same wave in grey, five times, each slower than the last; ZWIELICHT, UNDERTONE SYNTHESIZER">
  <img src="docs/screenshots/home.png" width="320" alt="HOME, side A: the note E5 as a fast violet wave, under it its undertones /4 E3, /5 C3, /6 A2 and /8 E2 as slower and slower white waves; the four tones on the four knobs">
</p>
<p align="center">
  <img src="docs/screenshots/arp.png" width="320" alt="ARP ON: four lanes, one a tone, each swelling and falling back in turn, a dotted violet line where the wave is now; RATE 1/4, BLEND 50%, DEPTH 80%, ORDER DOWN">
  <img src="docs/screenshots/seq.png" width="320" alt="SEQ PLAY: four chords in a row, each as wide as it is long, their four tones as lines sliding into the next chord's, the one sounding violet; CHORD 4 / 4, LENGTH 3 BEATS, GLIDE 856 MS, SPEED AS PLAYED">
</p>

> [!WARNING]
> Not yet tested on a real FM-1. Use at your own risk.

ZWIELICHT (German for *twilight*) is an **undertone synthesizer** for the **M‑VAVE FM‑1**, after Oskar Sala's
**Mixtur‑Trautonium**, made for long, slow, dark pads. Most sounds are built from tones **above** a note. This one builds
them **below** it: a key plays one high note, and under it up to four **undertones**, the same note divided by 2, 3, 4, 5
and so on up to 16. One finger, a whole chord, always pure.

- **Four tones, four knobs**: turn one and it steps through the divisions. You find chords without knowing any theory.
  Undertones 4, 5 and 6 together are always a minor chord. **14 mixtures** to start from (ALGORITHM).
- **A / B** (tap SELECT): two sets of undertones, and the sound **slides** from one to the other while you hold a key.
- **MIRROR** (hold SELECT): the undertones flip into **overtones**. The dark minor chord opens into a major one, and
  sinks back when you let go.
- **SEQ, a row of held chords**: press REC and hold keys. Each of up to eight chords lasts **as long as you held it**, and
  they glide into one another; nothing ever starts again.
- **ARP, a wave through the chord**: it brings one tone after another forward while the chord sounds on underneath, from
  separate notes to slow, overlapping swells.
- **The voice**: a wave from triangle over saw to pulse, two **formants** as in the Trautonium, a soft top; the tones apart
  in the stereo picture, drifting a little; an ensemble, a big reverb, an echo, an LFO.
- Four keys at once and the SEQ under them, **LATCH** (hold ARP), 48 scales, 8 sounds and 8 USER slots, each with its own
  row of chords.
- **Dinghy inside**: MIDI clock sync, MIDI in and out, USB audio, FM‑1 Mirror, the backup page.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.0.1** builds as `zwielicht_0.0.1.fwsc` (on the `build` branch; a tagged release: `zwielicht-0.0.1.fwsc`).
The host tests and the sound check pass.

## Build

ZWIELICHT builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with Pillow,
the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh` (macOS:
through Docker). `sh tests/run_host.sh` runs ZWIELICHT on your computer: the screens as PNG, the sound as WAV;
`python3 tests/sound_check.py` checks the undertones, A / B, MIRROR, the ARP, LATCH, the SEQ, that nothing clicks, every
sound, the worst case and the silence after. Every push to `main` builds the package on GitHub and leaves it on the
`build` branch. A release is a pull request that raises the version and adds to the changelog: merging it tags it and
publishes the release.

## Credits

ZWIELICHT is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI,
mirror and backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work. Its look, scales, reverb, echo and limiter come from
[SCANLINE](https://github.com/jaak-stjaaques/Scanline), [PALME](https://github.com/jaak-stjaaques/Palme) and
[SOMNOLENT](https://github.com/jaak-stjaaques/Somnolent), the classic series before it. The screen type is
[Inter](https://github.com/rsms/inter). The Trautonium is Friedrich Trautwein's (1930), the Mixtur‑Trautonium Oskar
Sala's; ZWIELICHT copies none of their circuits or recordings.

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices
and list the separately licensed assets.
