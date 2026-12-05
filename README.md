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
| **PIANO mode** | 2 octaves of keys (white + black, scale hints, lights up when touched) on the round face. Single touch, so the CHORD button turns a key into a triad / 7th built from the current scale. E.PIANO / GRAND / ORGAN (yellow tap), octave on the bezel, sustain pedal |
| **GUITAR mode** | 6 Karplus-Strong strings (E A D G B E). Two hands like a real guitar: the LEFT half is the chord band (the 8 chords of the key stacked top to bottom; slide the finger up / down to pick one, it stays selected after you lift), the RIGHT half is the strings (drag across to strum, down / up by direction, speed = loudness; tap a string for a single note; the strip next to the divider = dead mute). 2-point panels play both at once. PM = palm mute, MUTE damps, CAPO, STEEL / NYLON / ELEC |
| **GRID mode** | Clip launcher: 5 tracks (DRUMS BASS CHORD MELODY SAMPLE) x 4 scenes. A tap starts a clip at the next bar line and stops the others of its row; the column head launches a whole scene. The PARTY scenes are pre-loaded; REC records one bar of XY gesture into an empty cell; AUTO walks the scenes |
| **Punch-in FX** | Hold the yellow key and drag: FILTER, STUTTER, CRUSH, TAPESTOP, DELAY, REVERSE, PITCH, GATE |
| **Tilt** | Optional IMU control of filter + vibrato |
| **Display** | Themes SEGMENT / CALC / GAMEWATCH / NEON / BLUEPRINT × motion SMOOTH / STEPPED, animated original mascots, beat-reactive visuals |

## Controls

| Input | Action |
|---|---|
| Touch the face | Play (XY pad or drum pads) |
| Bezel ring 12/3/6/9 o'clock | KAOS & SAMPLE: LOOP / ARP / HOLD / CLEAR — PADS: PLAY / REC / CLEAR / FILL — PIANO: OCT+ / CHORD / SUS / OCT- — GUITAR: MUTE / PM / CAPO / SPEED — GRID: REC / STOP / CLEAR / AUTO |
| Piano: touch a key | Play it (slide to glissando). CHORD = OFF -> TRIAD -> 7TH |
| Guitar: left half / right half | Left: slide up / down to pick the chord (held after release). Right: strum (down or up by direction), tap a string = single note, strum next to the divider = dead mute |
| Grid: tap a cell / column head | Queue the clip / launch the scene at the next bar. REC (then an empty cell) records one bar; CLEAR (then a clip) empties it |
| Yellow tap | Next program / kit (PIANO: timbre, GUITAR: tone, GRID: the instrument used to record clips) |
| Yellow hold + drag | Punch-in FX |
| Blue tap | Next mode (KAOS → PADS → SAMPLE → PIANO → GUITAR → GRID; modes can be switched off in Settings) |
| Blue hold | Record from the mic until released |
| Yellow + Blue | Settings: THEME, MOTION, SCALE, KEY, OCTAVE, BPM, FX, TILT, VOLUME, TAP SND (haptic buzz on touch, it sounds like a beep: OFF by default), PIANO / GUITAR / GRID (on/off: which modes the blue key visits), PRESET, DEL SMPL, DEL LOOP, GRID RST, RESET, LAUNCHER (launcher build only). Yellow tap = next row, blue tap = change / run |

## 初期プリセット PARTY とクリアの方法

何も入れず・何も触らずに起動しても楽しいよう、初回起動は **PARTY** です。

- D メジャー・124 BPM・NEON 表示・KAOS は SUPRSAW でアルペジオ入・パッドは HOUSE キット・ディレイ強め。
- ループの 1〜2 層目に「4 つ打ち＋バックビートのドラム」と「跳ねるベースのリフ」が入っていて鳴り続けます（上に自分のループを 2 層まで重ねられます）。
- サンプルを録っていないときの SAMPLE モード / MIC キットは、起動時に合成する「既定のサンプル」（4 秒・16 のスライス: ボーカル風チョップ・和音スタブ・ブラスヒット・FX）を使います。Flash は増えません（RAM/PSRAM に 128KB）。第三者の音源は一切使っていません。
- 設定メニュー（黄＋青）に: **PRESET**（PARTY / EMPTY＝従来の何も無い状態）・**DEL SMPL**（録ったサンプルを消して既定に戻す）・**DEL LOOP**（ループとパッドのパターンを消す。次の起動でも戻らない）・**RESET**（すべて PARTY の初期値へ）・**LAUNCHER**（ランチャー版のみ）。消す操作は 3 秒以内にもう一度タップ（値が SURE? になる）。
- 以前の版で保存した設定はそのまま読めます（自分の設定を保ち、PARTY のループだけ加わります）。
- `ctest` の `party_preset` が初期状態・メニュー・保存の互換を検査し、`party_demo` が試聴用の WAV を書き出します。

## 演奏モード（PIANO / GUITAR / GRID）

- PARTY のキー・スケール・BPM・FX・ディレイをそのまま共有します（PARTY のループは鳴り続けるので、その上で弾けます）。パンチイン FX（黄ホールド＋ドラッグ）も全モードで使えます。
- **PIANO**: 下段が基準オクターブ、上段がその 1 つ上。鍵盤の点はスケール内の音、大きい点が主音。パネルは単点タッチなので、和音は CHORD ボタン（スケールから作る 3 和音 / 4 和音）。
- **GUITAR**: 音源は Karplus-Strong（弦ごと 1 本・分数遅延のオールパスで音程を合わせ、ピッキング位置のくし形フィルタ・ボディの共鳴・ELEC はドライブ＋キャビネット）。左半分のコードの帯の色は長調 / 短調 / セブンス、表記は短調が「B-」。弦の右端の数字がそのコードのフレット（X は弾かない弦）。
- **GRID**: セルの色と図柄がトラック（DRUMS・BASS・CHORD・MELODY・SAMPLE）。点灯＝再生中、枠が点滅＝次の小節の頭で開始、塗りが点滅＝次の小節で停止、白い点は録音したクリップ。同じ行は常に 1 つだけ鳴ります。GRID が鳴っている間は KAOS のループ層を一時停止し、全停止（STOP）で戻ります。
- 設定は V2 の末尾追加（V3、36 バイト）。格子の中身（録音したクリップと消した PARTY セル）は別の NVS キー `grid`（最大 1652 バイト）に保存します。PARTY の場面は毎回コードから作るので保存しません。
- ホストの `ctest` の `play_modes` が各モードの基本動作・弦の音程・小節頭の量子化・録音と保存・CPU 時間を検査し、`play_demo` が試聴用の WAV と全テーマの画面（`host/tools/play_previews.py` で PNG）を書き出します。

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
