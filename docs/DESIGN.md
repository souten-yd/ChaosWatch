# ChaosWatch CW-01 — Design

A pocket touch synthesizer / drum machine / micro-sampler for the
**M5Stack StopWatch (C152)**: ESP32-S3R8, 1.75" round 466×466 AMOLED (CO5300, QSPI),
CST820B touch, ES8311 codec + MEMS mic + 1 W speaker, BMI270 IMU, vibration motor,
two keys (KEYA yellow / KEYB blue), 450 mAh battery.

## 1. Concept

| Inspiration | What we take | What we change for a round watch |
|---|---|---|
| X-Y touch-pad phrase synth | X = pitch quantized to a scale, Y = timbre; gate arpeggiator; gesture loop with overdub | The whole round face is the pad; the bezel ring holds 4 soft buttons |
| Calculator-style pocket sampler / groovebox | Built-in mic sampling, 16 pads, 16-step live-record sequencer, punch-in FX, "melodic vs. drum" use of one sample | Pads are arranged as 2 rings × 8 sectors; FX is "hold yellow key + drag" |
| Segment-LCD handhelds | Pre-drawn segments that are only ON/OFF, ghosted unlit segments, frame-stepped animation | Rendered on AMOLED with true black, color, and an optional *STEPPED* motion mode |

Hardware facts that drive the design:

* **Mic and speaker cannot run at the same time** (codec is used half-duplex by M5Unified). Sampling
  therefore mutes output for the recording window — like pressing REC on a pocket sampler.
* AMOLED: true black costs no power → dark themes are cheap; full-screen white is expensive.
* 8 MB PSRAM → a full 466×466 RGB565 frame buffer (434 KB) + up to ~8 s of 24 kHz sample memory.
* Single-touch panel → no multi-touch chords; second "finger" is the yellow key (FX) or the ring buttons.

## 2. Controls

| Input | Action |
|---|---|
| Touch face (r < 205 px) | Play: KAOS / SAMPLE = XY pad, PADS = 16 pads |
| Ring buttons (r ≥ 205 px, 12/3/6/9 o'clock) | Mode dependent soft keys (see below) |
| **Yellow tap** | Next program / kit → big timbre change |
| **Yellow hold** | Punch-in FX: while held, dragging on the face controls the FX (X/Y) |
| **Blue tap** | Next mode: KAOS → PADS → SAMPLE |
| **Blue hold** | Sample from the mic until release (max 6 s) |
| **Yellow + Blue** | Settings menu (theme, motion, scale, key, octaves, BPM, FX type, tilt, volume) |
| Tilt (IMU, optional) | Extra filter / vibrato modulation |

Ring buttons per mode:

| Mode | 12 o'clock | 3 o'clock | 6 o'clock | 9 o'clock |
|---|---|---|---|---|
| KAOS | LOOP (rec → overdub) | ARP | HOLD | CLEAR loop |
| PADS | PLAY/STOP | REC (live record) | CLEAR pattern | FILL (note repeat) |
| SAMPLE | LOOP | ARP | HOLD | CLEAR loop |

## 3. Software architecture

```
lib/chaoscore/src/        (portable C++, builds on device AND host)
  gfx/Gfx.h               drawing interface (M5GFX semantics)
  engine/Engine.*         audio engine, lock-free command queue, render()
  app/App.*               controller: keys/touch/IMU -> engine, builds UiModel
  app/UiModel.h           snapshot the UI draws
  app/Platform.h          services the App needs from the HAL
  ui/Ui.h, ui/*.cpp       renderer + themes + hit-tests (layout)
src/                      device-only (Arduino / M5Unified)
  main.cpp, hal/*         display canvas, audio streaming task, mic, keys, IMU, haptics
host/                     simulator: SoftGfx rasterizer, PNG/GIF screenshots, WAV renders
```

Tasks on the device:

* **Audio task** (core 0, high prio): `engine.render(buf, 256)` → `M5.Speaker.playRaw()` with 3
  rotating buffers, refilling whenever fewer than 2 are queued. 32 kHz mono int16.
* **UI task** (core 1): read touch/keys/IMU → `App` → `renderUi()` into a PSRAM `M5Canvas` →
  `pushSprite`. Target 40–60 fps; *STEPPED* motion quantizes animation time to ~8 fps on purpose.

## 4. Audio engine

* KAOS programs (16): leads, basses, pads, FM bells, acid, wobble, chip, supersaw, formant, pluck,
  noise sweep, ring-mod, bit-glitch, drum-loop KAOS (X selects pattern, Y filter), and MIC (the
  recorded sample played melodically).
* PADS kits: synthesized drums (808-ish, 909-ish, chip, metal) + MIC kit (the recorded sample
  sliced into 16 pieces).
* SAMPLE programs: melodic repitch, granular (Y = grain position), reverse, stutter, etc.
* Scales: chromatic, major, minor, pentatonics, blues, dorian, phrygian, lydian, mixolydian, harmonic
  minor, whole-tone, japanese (in-sen, hirajoshi, ryukyu), arabic, etc.; key C..B; 1–4 octaves.
* Gate arpeggiator synced to BPM; gesture loop recorder (1 bar ×4 layers overdub).
* Punch-in FX: filter sweep, stutter/retrigger, bit-crush, tape-stop, delay, reverse-grain, pitch.

## 5. Display

Themes (menu → THEME): `SEGMENT`, `CALC`, `GAMEWATCH`, `NEON`, `BLUEPRINT`.
Motion (menu → MOTION): `SMOOTH` (interpolated, trails, easing at full frame rate) or
`STEPPED` (deliberately choppy, segment-LCD style).
All pictograms and mascots are original drawings made from primitives — no third-party logos or
characters are reproduced.

## Presets and defaults (PARTY)

- `App::presetVars / pushToEngine / applyPreset` own the preset logic; saved blob is `Settings` (magic 0xC0DE0103, appends `preset`, `seedLoop`); the V1 blob (0xC0DE0102) is still read.
- `Engine::seedPartyLoop()` fills loop layers 0 (DRUMKAOS gesture, house groove) and 1 (SQRBASS riff in scale degrees) so it follows key/scale. `Engine::setSpace()` scales the tempo-delay feedback/return (0.5 = classic).
- `engine/DefaultSample.*` synthesizes the 4 s default sample at boot (no flash data). `Engine::defaultSample()` exposes it for the waveform overview.
- Destructive menu items use a two-tap confirmation (`App::menuAction`, 3 s). `Platform::canReturnToLauncher/returnToLauncher` back the LAUNCHER row.


## Play modes (PIANO / GUITAR / GRID)

Table driven: `App.cpp` `kModes[]` has one row per mode (name, engine performer mode, bezel labels, handlers for
touch / bezel / yellow tap / leave / per-frame update). The blue key walks the rows whose bit is set in `modeMask_`
(KAOS, PADS, SAMPLE are always on). The three new modes run on engine mode 0 and never touch the KAOS performer,
except GRID recording, which uses it as the XY instrument (yellow tap in GRID = KAOS program).

* Screens: `ui/PlayViews.cpp` draws all three for the five themes; a theme only supplies a `PlayPal` and its own bezel.
  Hit-tests are in `UiLayout.cpp` (`pianoKeyAt`, `guitarChordAt`, `guitarStringAt`, `gridCellAt`, `gridSceneAt`) and use the
  same constants as the drawing. Everything inside r < 205 px; corners checked against the round face.
* PIANO: `KeyVoice` x10 (shared pool, oldest-released stealing). E.PIANO = ratio-1 FM + decaying index + a 14x tine partial,
  GRAND = 6 slightly inharmonic partials with per-partial decay + hammer noise, ORGAN = 6 drawbars + key click + rotary tremolo.
  STAB (saw x3) and BELL (FM) are the GRID chord / melody timbres. Chord button: `Engine::chordNotes` (scale degrees +2/+4/+6).
* GUITAR: 6 `GtrString` (512-float delay lines, internal RAM). Loop = 2-point average + first-order all-pass for the fractional
  delay, loop gain from the wanted -60 dB time (STEEL 2.6 s, NYLON 1.7 s, ELEC 3.6 s, palm mute 0.28 s, dead mute 0.05 s).
  Chord shapes: `engine/Chords.h` (open voicings + movable E / A shapes). Screen: left half = the 8 chords stacked top to bottom
  (`guitarChordRow`, chosen by the finger's height, sticky), right half = strings. A stroke triggers every string the finger crosses
  between two touch samples, staggered by the SPEED setting. `App::onTouches` takes 2 fingers (a finger belongs to the half it started in).
* GRID: 5 x 4 `Clip`s. A clip is either note events over one bar (scale degrees, so they follow key / scale; DRUMS and SAMPLE use
  pad / slice numbers) or a recorded gesture (`x[192] y[192] down[24]` = the same data as a loop layer, 4 slots, played by its own
  `Performer`). All state changes are quantized to the bar line (`gridBoundary`). Recording uses the live performer for exactly
  one bar and the clip starts on the following bar. While any cell plays, the KAOS loop layers are paused.
* Persistence: `Settings3` (V2 + 12 bytes) in the `cfg` key; `Platform::saveBlob/loadBlob("grid")` for the clips
  (`'CWG'`, version, 20-bit mask of PARTY cells that were cleared, then the recorded clips, 411 bytes each, max 1652 bytes).

## Touch panel, latency, touch sound
* The StopWatch has either a CST820 (M5GFX `Touch_CST816S`: 1 point; a second finger makes the driver return 0 points) or a CST9217
  (`Touch_CST9217`, `max_touch_points = 2`); M5GFX picks the driver at boot by probing the I2C address. `InputHal::pollTouch` forwards up
  to 2 fingers; GUITAR works with both (the left choice is held, so a 1-point panel plays "choose, lift, strum").
* The "pi" on touch was the haptic motor: `M5.Power.setVibration` drives the motor with a 2 kHz PWM, which is audible. All haptics now go
  through `App::buzz()` and are off unless Settings -> TAP SND is ON (V3 tail byte `tapSound`, 0 in older blobs).
* Note latency chain: touch sample -> `App::onTouches` -> `Engine::keyOn` (command queue, applied at the next block start) -> block render ->
  speaker queue (2 blocks) -> I2S DMA ring. Changes: `kBlock` 256 -> 128 (4 ms), DMA ring 8 -> 4 buffers (16 ms), the touch panel is read every
  4 ms while the UI task waits for the next frame and once more after the render (before the panel transfer), no haptic I2C writes on a key press.
  `host/latency.cpp` prints the engine side (first audible sample < 0.1 ms: the attack was never the problem).

## v0.3 の追加（音源 36・サンプルの組 20・テーマ 10・HELP・無音起動・描画の軽量化・ピアノの当たり）

設計と測定は [LIBRARY.md](LIBRARY.md)。要点:
- 音源は `Programs.h` の表の末尾追加（番号の互換）。SAMPLE モードは `kSampleSynthProg`（15）を使う。
- サンプルの組は 2 枚のバッファの片方で合成して差し替える（`Engine::setSamplePreset`、UI タスク側）。
- `renderPlay` は画面を塗らない（呼ぶ側のテーマが塗る）。`Gfx::drawRoundRect` で枠を輪郭だけにした。
- 実機: タイル差分の送り・描画中のタッチ読み取り・DMA 6 本（`src/hal/`）。実機の確認が要る。


## STEP / HARP / KALIMBA（新しい演奏モード 3 種）

- **STEP**: 16 区画 × 6 行（1 行 27px・7 音音階は 1 2 3 5 6 8 度・ドラムは 6 パッド。設定は V6 以前の 8 行を 6 行に写して読む）の円形シーケンサ。エンジンは 12 tick = 16 分音符で `stepPat[16]` を走査（C_STEPSET / C_STEPPLAY / C_STEPLEN / C_STEPNOTE）。音は現在の KAOS プログラム。手は 1 ステップごとに動くので変わるタイルは細い針と縁の点だけ。
- **HARP**: 12 弦。`GtrString::exciteHarp`（Karplus-Strong・T60 3.6 秒 / SUS 9 秒）。スワイプは前フレームとの x 区間をまたいだ弦を順に弾く。CHORD は I→IV→V→vi を順に、黄で全音階と切替。内部 RAM を約 24KB 使う（実機で確認）。
- **KALIMBA**: 最低音が最長で中央、高音は右左交互。KT_KALIMBA（非整数倍音 1:6.27:17.55 とわずかな揺れ）と KT_MARIMBA。
- 当たり判定は piano_hit と同じ考え（`host/plays_hit.cpp`）。設定は V5 に版上げし V4 以前も読む。タイルの統計は `host/tile_demo.cpp` が場面ごとに出す。

### STEP / HARP / KALIMBA の演出（`lib/chaoscore/src/ui/PlayLive.cpp`）

面の配置は全テーマ共通のまま、**演出の素材をテーマごとに変える**。

| テーマ | 粒（`mote`） | 輪（`ripple`） | HARP のグリッサンドの軌跡 | KALIMBA の和音の花（`bloom`） |
|---|---|---|---|---|
| SEGMENT | 液晶の棒（消える前にゴーストになる） | 8 本の棒の輪 | 虹色の棒の階段 | 16 セグメントの星（ゴースト付き） |
| CALC | ソケットに入った LED | 二重の円 | 紙テープと印字、弦ごとの LED | 丸いキーの花 |
| GAMEWATCH | 粗い格子に乗る黒い駒（3 か所を飛び移る・90ms 刻み） | 黒い二重円 | 電線と、弦にとまって羽ばたく鳥（PIPI） | つぼみ→半開き→満開の 3 コマ |
| NEON | 光の筋と白い頭 | 光る三重の輪 | 虹の光の帯 | 回る 6 本の管の輪 |
| BLUEPRINT | 測量の十字と作図線 | 破線の円と中心の印 | 測定点を結ぶ線と寸法線（px の数値） | コンパスの作図（直径の注記） |
| VAPOR | 回りながら飛ぶ三角 | 二重のひし形 | 夕焼けの 3 本の帯 | 縞の入った太陽と光線 |
| TERMINAL | 8px の格子に乗る文字（ちらつく） | 選択枠 | 点線と、弦から降る文字の雨 | 1 行ずつ出るアスキーアート |
| PAPER | 鉛筆の短い線と朱のにじみ（飛ばずに順に落ちる） | 閉じきらない鉛筆の円 | 色鉛筆の二度書き | 鉛筆の輪 5 つと朱の印 |
| AURORA | やわらかい光の玉（揺れながら昇る） | にじむ輪 | 光のカーテン | 光のコロナ |
| CANDY | ハイライトと影の付いた飴（重力で落ちる） | 行きすぎて戻る太い輪 | 首飾り（弦ごとに弾む飴） | 棒付きの飴の花 |

- **STEP**: 置いた音は小さく出て行きすぎて収まる（`easeBack`）＋輪と粒。針が通った音は外向きに爆ぜる（拍の頭は大きい）。ハブは拍で縁が光る。**見せ場は 1 周の頭**: ステップの数だけの粒の輪がハブから縁へ広がる。
- **HARP**: 弦の全長は動かさない（毎フレーム全長を描き直すことになる）。代わりに、指の位置から両端へ**こぶが走り**、弾いた所に二重像・輪・粒が出る。強さ（グリッサンドの速さ）で大きくなる。**見せ場はグリッサンド**: 170ms 以内に続けて弾いた弦を軌跡でつなぐ（2 本指の和音もつながり、色は 2 本の中間）。
- **KALIMBA**: 鍵は 2 フレーム沈み、先端が 2 回跳ねる（先端の小さい「ふた」だけを重ね描きする）。先から音符や粒が飛ぶ（先端に近いほど強い＝多く・遠く）。TRIAD / 7TH で鳴った他の鍵も光る。**見せ場は和音**: 同時に鳴った鍵の色でできた花が咲く。
- **重さの決まり**: 演出は 0.25〜0.95 秒・触った所の周りだけ。鳴らしていない面には何も足していない（待機のタイル数は前と同じ）。動く物は静止画の上に小さい描画呼び出しとして重ねる（長い呼び出しの引数を変えると、その呼び出しが触れる全タイルが描き直しになる）。段階で足りる値（弦の光・軌跡の太さ）は量子化する。背景が自分で動くテーマ（TERMINAL・AURORA）は粒を 2/3 に減らし、グリッサンド中のこぶと粒を出さない。PAPER の演出は線を揺らさない（PAPER は縁の線を 1 秒に 4 回描き直し、そのフレームだけ 230〜260 タイル変わる。演出も同じフレームで揺れると、そこが一番重いフレームになる）。
- **絵は UiModel の純関数のまま**: 演出は出来事の時刻（`stepHitMs`・`stepLapMs`・`stepEditMs`・`harpHitMs`・`kalHitMs`）と強さ（`harpVel`・`kalVel`）・位置（`harpHitY`）から描く。App がこれらを入れる（音のエンジン・操作・保存は変えていない）。
- **測り方**: `host/plays_fx stats`（ctest `plays_fx_budget`）が、実際の App を動かして場面（待機・再生・触る・なぞる・和音）× テーマごとの「1 フレームに変わるタイル数」の平均と最大を出し、平均 120・最大 300（待機の最大がそれより重い PAPER は待機＋110）を超えたら失敗する。プレビューは `python3 host/tools/plays_fx_previews.py <plays_fx> <outdir> [テーマ…]`（静止画・一覧・GIF）。
