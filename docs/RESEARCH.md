# Research notes — what makes these devices fun, and what we borrow

## 1. Target hardware: M5Stack StopWatch (C152)

| Item | Value | Design consequence |
|---|---|---|
| SoC | ESP32-S3R8, dual LX7 @ 240 MHz, 16 MB flash, 8 MB PSRAM | One core for audio, one for UI; full-frame canvas in PSRAM |
| Display | 1.75" round AMOLED 466×466, CO5300, QSPI | Round layouts (rings, sectors, arcs); true black = free contrast and low power |
| Touch | CST820B, single touch | One finger plays; second "finger" is a key (FX hold) or the bezel ring |
| Audio | ES8311 codec, MEMS mic, AW8737A 1 W amp | Mono 32 kHz engine; mic and speaker are **not** usable at the same time |
| Keys | KEYA (yellow, G2), KEYB (blue, G1), power key | Yellow = sound, Blue = mode / sample |
| Sensors | BMI270 IMU, RX8130CE RTC, vibration motor (via M5IOE1) | Tilt modulation, haptic feedback on every tap |
| Power | M5PM1 PMIC, 450 mAh | Dark themes by default |

Sources: [M5Stack docs — StopWatch](https://docs.m5stack.com/en/core/StopWatch),
[mic example](https://docs.m5stack.com/en/arduino/stopwatch/mic) (states the mic and speaker cannot run simultaneously),
[CNX Software](https://www.cnx-software.com/2026/05/22/m5stack-stopwatch-esp32-s3-devkit-offers-1-75-inch-touch-amoled-microphone-speaker-and-gpio-expansion/).

## 2. X-Y touch-pad phrase synthesizers

What makes them fun:

* **No wrong notes.** Horizontal position picks a pitch that is snapped to a chosen key and scale, so anyone sounds musical
  immediately. Vertical position is a per-sound timbre control (filter, modulation, effect depth).
* **One gesture = a phrase.** A tempo-synced *gate arpeggiator* chops the held note into rhythmic patterns.
* **Loop + overdub.** A short loop recorder lets you stack layers (bass, then lead, then drums) without stopping.
* **Big program library**, including drum programs where the pad selects grooves rather than notes.
* Many scales (≈30) and a limited note range option make it easy to stay in a song's key.

Our implementation: 16 KAOS programs (each with its own meaning for Y), 16 scales including Japanese
pentatonics, 1–4 octave range, 8 gate-arp patterns, a 4-layer *gesture* loop recorder (records touches, not audio, so it
costs ~1 KB per layer and every layer keeps its own sound), and a DRUMKAOS program where X chooses one of 8 grooves and Y
sweeps a filter.

## 3. Calculator-style pocket samplers / grooveboxes

What makes them fun:

* **Sample anything, instantly.** A built-in mic turns the room into an instrument.
* **One sample, two personalities.** In "melodic" slots a sample is replayed at different pitches across the keys; in
  "drum" slots it is sliced and each key triggers a slice.
* **Live-record sequencing.** Hit pads while the pattern plays and the hits are quantized into a 16-step pattern.
* **Punch-in effects** (loop/stutter, reverse, scratch, filter…) are held down for a moment and released — performance
  rather than editing.
* **Animated segment display** with little characters reacting to the music; a desk-calculator body.

Our implementation: hold the blue key to sample (up to 6 s), the result is immediately playable melodically (SAMPLE
mode: MELODY / GRAIN / REVERSE / STUTTER / SCRUB / LOFI / CHORD / OCTAVE) and as a 16-slice MIC kit in PADS mode. Hold
the yellow key and drag for punch-in FX (FILTER, STUTTER, CRUSH, TAPESTOP, DELAY, REVERSE, PITCH, GATE).

## 4. Segment-LCD handheld games

* The screen is not a pixel grid: every possible figure position is a **pre-drawn LCD segment** that is only on or off.
  Motion is therefore a sequence of discrete poses — the charm is in the "tick-tick" animation.
* Unlit segments remain faintly visible (ghosting), which reveals the whole choreography at a glance.

Our implementation: the `GAMEWATCH` and `SEGMENT` themes draw both lit and ghosted segments, and the `STEPPED` motion
setting quantizes all animation time to ≈8 fps and snaps positions to a coarse grid. `SMOOTH` does the opposite: eased,
interpolated motion with trails at the panel's full frame rate. All characters are original.

## 5. What we consider "fun" for a watch-sized instrument

1. Sound on first touch, in key. 2. Every key press changes something *big* (program/mode), with haptic confirmation.
3. Layering without menus (ring buttons). 4. The room is a sound source (mic). 5. The display reacts to the music
(beat pulse, spectrum, pad flashes, mascots) so it is fun to watch even when someone else is playing.
