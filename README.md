# ChaosWatch CW-01

**A pocket touch-synth, drum machine and micro-sampler for the M5Stack StopWatch.**

Touch the round AMOLED face to play notes that are always in key, tap the bezel to loop and arpeggiate,
switch the face into 16 drum pads, or hold a key to sample the room through the built-in mic and play it back
melodically, granularly or sliced across the pads. Ten display themes — from colorful segment-LCD to
desk-calculator, retro handheld LCD, sunset gradients, a green CRT, paper and ink, aurora and pastel candy — each with silky-smooth or deliberately choppy motion.

![All themes](docs/media/contact_sheet.png)

<img src="docs/media/anim_segment_smooth.gif" width="300"> <img src="docs/media/anim_gamewatch_stepped.gif" width="300">

> Inspired by X-Y touch-pad phrase synthesizers, calculator-style pocket samplers and 1980s segment-LCD
> handhelds. All sounds are synthesized, all graphics are original — no third-party samples, logos or characters.

## Features

| | |
|---|---|
| **KAOS mode** | X = pitch quantized to scale (16 scales, any key, 1–4 octaves), Y = timbre. 36 programs: SAWLEAD, ACID, SQRBASS, FMBELL, SUPRSAW, WOBBLE, CHIP, PLUCK, VOX, PWMPAD, RINGMOD, GLITCH, NOISE, ORGAN, DRUMKAOS (X picks a groove), MICSYNTH, plus 20 added with the sound library (table below) |
| **Gate arpeggiator** | 8 tempo-synced patterns, one per program family |
| **Gesture loop** | 1-bar loop recorder with 4 overdub layers; each layer keeps its own sound and keeps playing across modes |
| **PADS mode** | 16 pads, 5 kits (ANALOG, HOUSE, CHIP, METAL, MIC = your sample sliced ×16), 16-step sequencer with quantized live record, FILL note-repeat |
| **SAMPLE mode** | Hold the blue key to sample up to 6 s. Play it as MELODY, GRAIN, REVERSE, STUTTER, SCRUB, LOFI, CHORD or OCTAVE |
| **PIANO mode** | 2 octaves of keys (white + black, scale hints, lights up when touched) on the round face. Single touch, so the CHORD button turns a key into a triad / 7th built from the current scale. E.PIANO / GRAND / ORGAN (yellow tap), octave on the bezel, sustain pedal |
| **GUITAR mode** | 6 Karplus-Strong strings (E A D G B E). Two hands like a real guitar: the LEFT half is the chord band (the 8 chords of the key stacked top to bottom; slide the finger up / down to pick one, it stays selected after you lift), the RIGHT half is the strings (drag across to strum, down / up by direction, speed = loudness; tap a string for a single note; the strip next to the divider = dead mute). 2-point panels play both at once. PM = palm mute, MUTE damps, CAPO, STEEL / NYLON / ELEC |
| **GRID mode** | Clip launcher: 5 tracks (DRUMS BASS CHORD MELODY SAMPLE) x 4 scenes. A tap starts a clip at the next bar line and stops the others of its row; the column head launches a whole scene. The PARTY scenes are pre-loaded; REC records one bar of XY gesture into an empty cell; AUTO walks the scenes |
| **STEP mode** | Circular step sequencer: 16 sectors clockwise from 12 o'clock = 16 steps, distance from the centre = pitch (6 scale rows of 27 px, inner = low; a 7-note scale gives root 2nd 3rd 5th 6th octave). Tap places a note, tap again erases it (one note per step; slide the finger to fix the row). A thin hand sweeps with the BPM, one 16th per step. The voice is the current KAOS program (yellow = next sound). Bezel: PLAY/STOP, CLEAR, LEN (16/8), RANDOM. The pattern is saved |
| **HARP mode** | 12 vertical strings (scale notes, low on the left) cut by the round face. A tap plucks one string, a swipe crosses strings in order (glissando); 2 fingers. Karplus-Strong, bright, long decay. Bezel: OCT+, CHORD (I / IV / V / vi chord harp; yellow = chord harp / full scale), SUS, OCT- |
| **KALIMBA mode** | 11 tines grow upward from a base line; the lowest and longest is in the middle, higher notes alternate right / left. Tap plays, 2 fingers. Yellow toggles KALIMBA (metallic partials) and MARIMBA. Bezel: OCT+, CHORD (same as PIANO), SUS, OCT- |
| **Punch-in FX** | Hold the yellow key and drag: FILTER, STUTTER, CRUSH, TAPESTOP, DELAY, REVERSE, PITCH, GATE |
| **Tilt** | Optional IMU control of filter + vibrato |
| **Sample sets** | 20 synthesized sample sets (SMP SET in Settings): the 4 s / 16-slice sample behind SAMPLE mode and the MIC kit is built only when you pick it. A recording you made always wins |
| **HELP** | Settings → HELP: one short page per mode (touch, the four bezel buttons, yellow, blue, yellow+blue). Yellow / lower half = next page, blue / upper half = previous, bezel = back |
| **Display** | Themes SEGMENT / CALC / GAMEWATCH / NEON / BLUEPRINT / VAPOR / TERMINAL / PAPER / AURORA / CANDY × motion SMOOTH / STEPPED, animated original mascots, beat-reactive visuals |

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
| Blue tap | Next mode (KAOS → PADS → SAMPLE → PIANO → GUITAR → GRID → STEP → HARP → KALIMBA; modes can be switched off in Settings) |
| Blue hold | Record from the mic until released |
| Yellow + Blue | Settings: HELP, THEME, MOTION, SCALE, KEY, OCTAVE, BPM, FX, TILT, VOLUME, TAP SND (haptic buzz on touch, it sounds like a beep: OFF by default), PIANO / GUITAR / GRID / STEP / HARP / KALIMBA (on/off: which modes the blue key visits), PIANO SZ (BIG 5+5 keys, the default / HUGE 4+4 / FULL 7+7), SMP SET (sample set), PRESET, DEL SMPL, DEL LOOP, GRID RST, RESET, LAUNCHER (launcher build only). Yellow tap = next row, blue tap = change / run |

## 初期プリセット PARTY とクリアの方法

何も入れず・何も触らずに起動しても楽しいよう、初回起動は **PARTY** です。

- D メジャー・124 BPM・NEON 表示・KAOS は SUPRSAW でアルペジオ入・パッドは HOUSE キット・ディレイ強め。
- ループの 1〜2 層目に「4 つ打ち＋バックビートのドラム」と「跳ねるベースのリフ」が入っていて鳴り続けます（上に自分のループを 2 層まで重ねられます）。
- サンプルを録っていないときの SAMPLE モード / MIC キットは、起動時に合成する「既定のサンプル」（4 秒・16 のスライス: ボーカル風チョップ・和音スタブ・ブラスヒット・FX）を使います。Flash は増えません（RAM/PSRAM に 128KB）。第三者の音源は一切使っていません。
- 設定メニュー（黄＋青）に: **PRESET**（PARTY / EMPTY＝従来の何も無い状態）・**DEL SMPL**（録ったサンプルを消して既定に戻す）・**DEL LOOP**（ループとパッドのパターンを消す。次の起動でも戻らない）・**RESET**（すべて PARTY の初期値へ）・**LAUNCHER**（ランチャー版のみ）。消す操作は 3 秒以内にもう一度タップ（値が SURE? になる）。
- 以前の版で保存した設定はそのまま読めます（自分の設定を保ち、PARTY のループだけ加わります）。
- `ctest` の `party_preset` が初期状態（今は起動直後は無音）・メニュー・保存の互換を検査し、`party_demo` が試聴用の WAV を書き出します。


## 音源・サンプルの組・テーマ（v0.3）

詳細・出典・測定値は [docs/LIBRARY.md](docs/LIBRARY.md)。

### KAOS の音源 36 種（今回 +20。Y 軸＝指の縦位置）

| # | 名前 | 方式 | Y 軸 |
|---|---|---|---|
| 16 | SYNCLEAD | ハードシンクのリード | スレーブの音程比 1〜5 |
| 17 | SUBBASS | 正弦＋ソフトクリップ | 飽和（正弦→矩形寄り） |
| 18 | REESE | 3 ソーのデチューン＋サブ | デチューン＋明るさ |
| 19 | FMBASS | 2 オペ FM（1:1・指数が減衰） | 変調指数 |
| 20 | STRINGS | 3 ソー＋ゆっくり揺れるアンサンブル | 明るさ |
| 21 | CHOIR | 3 ソー＋ビブラート＋3 フォルマント | 母音 AH→OH→OO |
| 22 | DRONE | ソー 2＋5 度＋サブ、ゆっくり動くフィルタ | フィルタ＋5 度の量 |
| 23 | SHIMMER | 加算（1・2・3・4 倍音）＋トレモロ | 上の倍音の量 |
| 24 | WIND | ノイズ＋ふらつく共鳴帯 | ふらつきの速さ |
| 25 | TINES | FM の電子ピアノ（ボディ＋ティン） | 噛みつき＋ティン |
| 26 | CLAV | 2 ソーの差（くし形）＋フィルタ包絡 | ピックアップ位置 |
| 27 | MARIMBA | モーダル 1:4:10 | マレットの硬さ |
| 28 | GAMELAN | 自由棒 1:2.76:5.40:8.93＋うなり | 棒の明るさ |
| 29 | BRASS | 2 ソー＋開くフィルタ＋スクープ | 明るさ |
| 30 | WHISPER | ノイズ励振のフォルマント | 母音 A-E-I-O-U |
| 31 | LASER | ピッチダイブ（正弦＋ソー） | ダイブの深さ |
| 32 | BOOM | ピッチ下降の正弦＋ソフトクリップ | 減衰の長さ |
| 33 | SYNTOM | 正弦＋膜モード＋クリック | 減衰の長さ |
| 34 | BITWAVE | 8 ビット整数式の波形 | 式の変化 |
| 35 | STEPTRI | 階段三角波（ビット落とし） | ビット深度 |

分類: リード（SYNCLEAD）・ベース（SUBBASS REESE FMBASS）・パッド（STRINGS CHOIR）・アンビエント（DRONE SHIMMER WIND）・キー／プラック／マレット／金属（TINES CLAV MARIMBA GAMELAN）・ブラス／ボイス（BRASS WHISPER）・FX／ドラム系（LASER BOOM SYNTOM）・チップ／レトロ（BITWAVE STEPTRI）。

### サンプルの組 20 種（SMP SET）

PARTY（既定）/ VOCAL / STABS / BREAKS / LOFIKEY / SUBKIT / PUNCHKIT / BLIPS / CINEMA / AMBIENT / DNB / TRAP / DISCO / AFRO / GAMELAN / SYNTHWAV / DUBTECH / MALLETS / GLITCH / NATURE。すべて起動後に合成（Flash 不使用）。表は docs/LIBRARY.md。

### テーマ 10 種

SEGMENT / CALC / GAMEWATCH / NEON / BLUEPRINT（従来）と、VAPOR（夕焼けの帯と太陽）/ TERMINAL（緑の CRT・文字だけ）/ PAPER（紙と墨・赤い印鑑）/ AURORA（暗い空の光の帯）/ CANDY（パステルの丸み）。

### 起動と設定の変更点

- 起動直後は無音で待ちます。PARTY のループ・GRID の場面は用意だけして止めておき、触る・LOOP・GRID のセル・パッド・鍵・弦のどれかで初めて鳴ります（中身は PARTY のまま）。
- 設定は V4（V3 までの保存は読めます）。PIANO は既定が 5+5 の大きい鍵（当たり判定は描画より広い）。

## 演奏モード（PIANO / GUITAR / GRID）

- PARTY のキー・スケール・BPM・FX・ディレイをそのまま共有します（PARTY のループは鳴り続けるので、その上で弾けます）。パンチイン FX（黄ホールド＋ドラッグ）も全モードで使えます。
- **PIANO**: 下段が基準オクターブ、上段がその 1 つ上。鍵盤の点はスケール内の音、大きい点が主音。パネルは単点タッチなので、和音は CHORD ボタン（スケールから作る 3 和音 / 4 和音）。
- **GUITAR**: 音源は Karplus-Strong（弦ごと 1 本・分数遅延のオールパスで音程を合わせ、ピッキング位置のくし形フィルタ・ボディの共鳴・ELEC はドライブ＋キャビネット）。左半分のコードの帯の色は長調 / 短調 / セブンス、表記は短調が「B-」。弦の右端の数字がそのコードのフレット（X は弾かない弦）。
- **GRID**: セルの色と図柄がトラック（DRUMS・BASS・CHORD・MELODY・SAMPLE）。点灯＝再生中、枠が点滅＝次の小節の頭で開始、塗りが点滅＝次の小節で停止、白い点は録音したクリップ。同じ行は常に 1 つだけ鳴ります。GRID が鳴っている間は KAOS のループ層を一時停止し、全停止（STOP）で戻ります。
- 設定は V2 の末尾追加（V3、36 バイト。今は V4・40 バイトで PIANO SZ と SMP SET を足した）。格子の中身（録音したクリップと消した PARTY セル）は別の NVS キー `grid`（最大 1652 バイト）に保存します。PARTY の場面は毎回コードから作るので保存しません。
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
- CoreS3 のランチャー（0x10000 の工場の面）向けは env `m5stack-cores3-launcher`（同じく `-t upload` しない）。
- `v*` のタグを打つと CI（`tools/make_release.sh`）が GitHub Release へ `chaoswatch-launcher.bin`（StopWatch）・`chaoswatch-cores3-launcher.bin`（CoreS3）・`manifest.json` を出します。manifest の上の段（`id`・`version`・`size`・`sha256`・`file`）は StopWatch 用、`boards` に機種ごとの `file`・`size`・`sha256`。ControlDeck がこれを機種ごとに照合して取り込み、繋いだ機種の版だけをランチャーへ配ります。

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
