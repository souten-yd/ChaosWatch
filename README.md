# ChaosWatch CW-01

**A pocket touch-synth, drum machine and micro-sampler for the M5Stack StopWatch.**

Touch the round AMOLED face to play notes that are always in key, tap the bezel to loop and arpeggiate,
switch the face into 16 drum pads, or hold a key to sample the room through the built-in mic and play it back
melodically, granularly or sliced across the pads. Five display themes — from colorful segment-LCD to
desk-calculator to retro handheld LCD — each with silky-smooth or deliberately choppy motion.

![All themes](docs/media/contact_sheet.png)

<img src="docs/media/anim_segment_smooth.gif" width="300"> <img src="docs/media/anim_gamewatch_stepped.gif" width="300">

> Inspired by X-Y touch-pad phrase synthesizers, calculator-style pocket samplers and 1980s segment-LCD
> handhelds. All sounds are synthesized, all graphics are original — no third-party samples, logos or characters.

## Features

| | |
|---|---|
| **KAOS mode** | X = pitch quantized to scale (16 scales, any key, 1–4 octaves), Y = timbre. 16 programs: SAWLEAD, ACID, SQRBASS, FMBELL, SUPRSAW, WOBBLE, CHIP, PLUCK, VOX, PWMPAD, RINGMOD, GLITCH, NOISE, ORGAN, DRUMKAOS (X picks a groove), MICSYNTH |
| **Gate arpeggiator** | 8 tempo-synced patterns, one per program family |
| **Gesture loop** | 1-bar loop recorder with 4 overdub layers; each layer keeps its own sound and keeps playing across modes |
| **PADS mode** | 16 pads, 5 kits (ANALOG, HOUSE, CHIP, METAL, MIC = your sample sliced ×16), 16-step sequencer with quantized live record, FILL note-repeat |
| **SAMPLE mode** | Hold the blue key to sample up to 6 s. Play it as MELODY, GRAIN, REVERSE, STUTTER, SCRUB, LOFI, CHORD or OCTAVE |
| **Punch-in FX** | Hold the yellow key and drag: FILTER, STUTTER, CRUSH, TAPESTOP, DELAY, REVERSE, PITCH, GATE |
| **Tilt** | Optional IMU control of filter + vibrato |
| **Display** | Themes SEGMENT / CALC / GAMEWATCH / NEON / BLUEPRINT × motion SMOOTH / STEPPED, animated original mascots, beat-reactive visuals |

## Controls

| Input | Action |
|---|---|
| Touch the face | Play (XY pad or drum pads) |
| Bezel ring 12/3/6/9 o'clock | KAOS & SAMPLE: LOOP / ARP / HOLD / CLEAR — PADS: PLAY / REC / CLEAR / FILL |
| Yellow tap | Next program / kit |
| Yellow hold + drag | Punch-in FX |
| Blue tap | Next mode (KAOS → PADS → SAMPLE) |
| Blue hold | Record from the mic until released |
| Yellow + Blue | Settings: THEME, MOTION, SCALE, KEY, OCTAVE, BPM, FX, TILT, VOLUME, PRESET, DEL SMPL, DEL LOOP, RESET, LAUNCHER (launcher build only). Yellow tap = next row, blue tap = change / run |

## 初期プリセット PARTY とクリアの方法

何も入れず・何も触らずに起動しても楽しいよう、初回起動は **PARTY** です。

- D メジャー・124 BPM・NEON 表示・KAOS は SUPRSAW でアルペジオ入・パッドは HOUSE キット・ディレイ強め。
- ループの 1〜2 層目に「4 つ打ち＋バックビートのドラム」と「跳ねるベースのリフ」が入っていて鳴り続けます（上に自分のループを 2 層まで重ねられます）。
- サンプルを録っていないときの SAMPLE モード / MIC キットは、起動時に合成する「既定のサンプル」（4 秒・16 のスライス: ボーカル風チョップ・和音スタブ・ブラスヒット・FX）を使います。Flash は増えません（RAM/PSRAM に 128KB）。第三者の音源は一切使っていません。
- 設定メニュー（黄＋青）に: **PRESET**（PARTY / EMPTY＝従来の何も無い状態）・**DEL SMPL**（録ったサンプルを消して既定に戻す）・**DEL LOOP**（ループとパッドのパターンを消す。次の起動でも戻らない）・**RESET**（すべて PARTY の初期値へ）・**LAUNCHER**（ランチャー版のみ）。消す操作は 3 秒以内にもう一度タップ（値が SURE? になる）。
- 以前の版で保存した設定はそのまま読めます（自分の設定を保ち、PARTY のループだけ加わります）。
- `ctest` の `party_preset` が初期状態・メニュー・保存の互換を検査し、`party_demo` が試聴用の WAV を書き出します。

## Build & flash

See [docs/HARDWARE.md](docs/HARDWARE.md) for details.

```bash
pio run -e m5stack-stopwatch -t upload      # PlatformIO
```

### ランチャーから入れる（ControlDeck StopWatch ランチャー）

時計に最小ランチャー（設計: souten-yd/ControlDeckWatchCompanion の `docs/launcher-design.md`）が入っている場合、ChaosWatch はランチャーのアプリ面（4MB）へ入れて起動できます。

- env `m5stack-stopwatch-launcher`（区画表 `partitions/launcher_16MB.csv`・`-DCW_LAUNCHER=1`）でビルドします。単体で書き込む従来の `m5stack-stopwatch` は変わりません。
- **この env から `-t upload` しないでください**（`boot_app0` を 0xe000 へ書き nvs を壊します）。
- 起動の最初に `launcher::begin("chaoswatch", 版)`、30 秒動くと `launcher::confirm()` を呼びます。電源キーのリセットでランチャーへ戻ります。
- `v*` のタグを打つと CI が GitHub Release へ `chaoswatch-launcher.bin` と `manifest.json`（`id`・`version`・`size`・`sha256`）を出します。ControlDeck がこれを取り込みます。

## Host simulator

The audio engine, controller and UI are portable C++ and run on a PC. The simulator renders the exact
device UI to PNG/MP4 and the audio to WAV.

```bash
cmake -S host -B build-host && cmake --build build-host -j
ctest --test-dir build-host --output-on-failure
cd host && ../build-host/app_sim --out out/demo.mp4          # full tour with sound
../build-host/app_sim --theme 3 --motion 0 --script short --out out/neon.mp4
```

## Repository layout

```
lib/chaoscore/src/   portable core: engine/ (DSP), app/ (controller), ui/ (renderer + themes), gfx/Gfx.h
src/                 device glue for M5Unified: display canvas, audio task, mic, keys, IMU, haptics
host/                simulator, engine tests, screenshot tools
docs/                RESEARCH.md, DESIGN.md, HARDWARE.md
```

## License

MIT
