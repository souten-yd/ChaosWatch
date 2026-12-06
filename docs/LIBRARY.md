# 音源・サンプルの組・テーマ・実機の重さ（v0.3）

利用者の要望（2026-12-05）: 音源の種類とサンプルのプリセットを各 20 種ずつ、表示テーマを 5 種、起動時は無音、設定に HELP、GRID の重さ、ピアノの当たりの狭さ。すべて合成・オリジナル（第三者の音源・製品の音色名や見た目は使っていない）。

## 1. KAOS の音源 36 種（+20）

追加分は既存 16 の後ろへ足した（保存済みの番号が変わらない）。SAMPLE モードが使う MICSYNTH は 15 番のまま（`kSampleSynthProg`）。実装は `lib/chaoscore/src/engine/Engine.cpp`（`SynthVoice::render`）、表は `Programs.h`。

| カテゴリー | 名前 | 方式 | Y 軸 |
|---|---|---|---|
| リード | SYNCLEAD | ハードシンク（子の位相を親の周期で戻す） | 子の音程比 1〜5（包絡で動く） |
| ベース | SUBBASS | 正弦＋ソフトクリップ | 飽和 |
| ベース | REESE | 3 ソーのデチューン＋サブ＋ローパス | デチューン＋明るさ |
| ベース | FMBASS | 2 オペ FM（比 1:1、指数が包絡で減衰）＋サブ | 変調指数 |
| パッド/ストリングス | STRINGS | 3 ソー、各々ゆっくりした LFO で揺れる | 明るさ |
| ボイス | CHOIR | 3 ソー＋5Hz ビブラート＋3 フォルマント | 母音 AH→OH→OO |
| ボイス | WHISPER | ノイズ励振のフォルマント | 母音 A-E-I-O-U |
| アンビエント | DRONE | ソー 2＋5 度＋サブ、ゆっくり動くフィルタ | フィルタ＋5 度の量 |
| アンビエント | SHIMMER | 加算（1・2・3・4 倍音）＋トレモロ | 上の倍音の量 |
| アンビエント/FX | WIND | ノイズを、音程のまわりでふらつく共鳴帯に通す | ふらつきの速さ |
| キー | TINES | FM の電子ピアノ（ボディ＋14 倍のティン） | 噛みつき＋ティン |
| プラック | CLAV | ソー−ずらしたソー（くし形）＋フィルタ包絡 | ピックアップ位置 |
| マレット | MARIMBA | モーダル 1:4:10 | マレットの硬さ |
| ベル/金属 | GAMELAN | 自由棒 1:2.76:5.40:8.93＋離調した双子（うなり） | 棒の明るさ |
| ブラス | BRASS | 2 ソー、フィルタが開く・4 分音のスクープ | 明るさ |
| FX | LASER | ピッチダイブ（正弦＋ソー） | ダイブの深さ |
| ドラム系 | BOOM | ピッチ下降の正弦＋ソフトクリップ | 減衰の長さ |
| ドラム系 | SYNTOM | 正弦＋膜の第 2 モード＋クリック | 減衰の長さ |
| チップ/レトロ | BITWAVE | 8 ビット整数式の 1 周期波形 | 式の変化 |
| チップ/レトロ | STEPTRI | 階段三角波（4 ビット風） | ビット深度 |

- 叩く系（TINES CLAV MARIMBA GAMELAN LASER BOOM SYNTOM FMBASS と PLUCK ACID FM）は、音を変えるたび・アルペジオの 1 歩ごとに包絡を戻す（`isStruckOsc`）。
- `fenv` と `pe`（速いピッチ包絡）は 1e-5 未満で 0 にする。指数減衰の累乗が非正規化数になると、PC の測定で MARIMBA が 2 倍、SYNTOM が 3.5 倍遅くなった（ESP32 の FPU でも同じ罠に当たる可能性がある）。
- **CPU（host、1 声・1 ブロック 128 サンプル、SUPRSAW=1.0）**: 追加 20 種は 0.8〜1.6 倍（`ctest sound_library`、2.5 倍を超えたら不合格＝声数を減らす基準）。1 ブロックの予算は 4000µs で、host の実測は 2〜3µs（実機は桁違いに遅いので比だけを使う）。全部 1 声なので声数の調整は不要だった。
- 試聴: `ctest` が `build-host/out/audio/kaos_library_all.wav`（36 種×2 秒、4 音のフレーズで Y を 0.1→0.9）と `kaos_library_index.txt`（開始秒）を出す。

## 2. サンプルの組 20 種（SMP SET）

`SamplePresets.cpp`（部品は `SampleParts.cpp`）。16kHz・4 秒・16 スライス（0.25 秒）は従来と同じで、`Engine` のバッファ 128KB を 2 枚（空いた方で合成してから差し替える。2 枚目は初めて別の組を選んだ時に確保）。**選んだ組だけ**を合成するので起動は遅くならない（既定の PARTY は従来どおり起動時に 1 組）。録ったサンプルがある間は録音が優先され、組の選択は保存されて DEL SMPL の後に効く。

| # | 名前 | 内容 |
|---|---|---|
| 0 | PARTY | 従来の既定（ボーカルチョップ・和音スタブ・ブラス・FX） |
| 1 | VOCAL | 母音・音節・息のチョップ |
| 2 | STABS | ハウス風の和音・オルガン・パワースタブ |
| 3 | BREAKS | ブレイクビーツ風のドラム片・ゴースト・ロール・逆シンバル |
| 4 | LOFIKEY | FM のエレピ（和音・単音）＋テープの揺れ・ほこり |
| 5 | SUBKIT | 長いサブキックのアナログ系キット |
| 6 | PUNCHKIT | 硬く短いアナログ系キット |
| 7 | BLIPS | チップのジャンプ・コイン・レーザー・アルペジオ・ノイズ |
| 8 | CINEMA | 映画風のインパクト・ブラーム・ライザー・心音・クラスター |
| 9 | AMBIENT | パッド・グラス・風・粒雲・ドローン・水泡 |
| 10 | DNB | リース・サブ・タイトなスネア・ブレイク片 |
| 11 | TRAP | ハットのロール（3〜6 連）・スライドするサブ・クラップ |
| 12 | DISCO | 弦のスタブ・ギターのチャック・ベースのプラック・ホイッスル |
| 13 | AFRO | コンガ・ボンゴ・トーキングドラム・アゴゴ・カリンバ |
| 14 | GAMELAN | 金属棒 8 音（うなり）・ゴング・ボナン風 |
| 15 | SYNTHWAV | アナログ風スタブ・アルペジオ・ゲートスネア・タム・リード |
| 16 | DUBTECH | 低域を削った和音＋エコー・サイレン |
| 17 | MALLETS | マリンバ・ビブラフォン・カリンバ・グロッケン風 |
| 18 | GLITCH | クリック・ビット落とし・スタッター・モデム風 |
| 19 | NATURE | 風・雨・水滴・鳥・コオロギ・雷・波・フクロウ |

- 生成時間（host、1 組）: 0.2〜2.2ms、合計 15.9ms。実機は約 10 倍の見込みで最大でも約 20ms（未実測）。
- 試聴: `build-host/out/audio/sample_set_NN_NAME.wav`（組ごと 4 秒）と `sample_sets_all.wav`（全組を 16 スライスずつ並べ、組の間 0.3 秒）、`sample_sets_report.txt`（スライスごとのピーク・RMS・明るさ）。`ctest sample_sets` が無音・NaN・決定性・PARTY の不変（従来出力と一致）・ドラムの減衰を検査。

## 3. 表示テーマ 10 種（+5）

`ThemeStyled.cpp`（5 テーマを 1 つのスタイル表で実装）。PIANO / GUITAR / GRID は全テーマ共通の `PlayViews.cpp` に色（`PlayPal`）だけ渡す。

| テーマ | 方向性 | 背景 | ボタン/pad の形 | 文字 |
|---|---|---|---|---|
| VAPOR | 夕焼け | 12px の帯 27 本、縞の太陽、動く地面の格子 | 太い帯のベゼル、輪郭のネオン pad | 斜体 14 セグ＋ピンクの影 |
| TERMINAL | 緑の CRT（黒地） | 走査線、流れる更新帯、ドット格子 | `[LABEL]`、`[01]`、選択は `>01<` | 5x7 のみ、ブロックカーソル |
| PAPER | 紙と墨（明るい） | 薄い紙色、繊維 | 墨の線を 4fps で揺らす、赤は印鑑だけ | 線描きセグ |
| AURORA | 暗い空の光 | 星と、スペクトルで揺れる光の帯 | 淡い光の弧 | 細線セグ＋光 |
| CANDY | パステルの丸み（明るい） | ピンク地とやわらかい円 | 太いカプセル、影つきの飴の pad | 5x7 を拡大＋影 |

- 描画の塗り面積（`perf_demo`、Kpix/フレーム。旧 KAOS は 272〜381）: 新 5 テーマの KAOS は 193〜267、PIANO / GUITAR / GRID は 239〜297。
- 画像: scratchpad の `chaoswatch-more-ui/`（10 テーマ × 画面）と `chaoswatch-more-contact-all.png`・`chaoswatch-more-help-all.png`（HELP の実ページ 7 枚 × 10 テーマ）。本文の対比（コントラスト比）は主要な組で 4.3 以上。

## 4. 起動直後は無音

`seedPartyLoop()` は PARTY のループを用意するだけで再生しない（`partyWait`）。次のどれかで初めて鳴る: 画面を触る・パッド・鍵・弦・LOOP（REC / 再生）・GRID のセルや場面・GRID の録音。設定やモード切替・メニューでは鳴らない。ループの中身（4 つ打ち＋ベース、GRID の場面）は従来どおり。起動時の効果音は元々無い。`party_preset` / `play_modes` / `features` が検査。

## 5. HELP（設定の先頭）

設定 → HELP で、今のモードのページから開く。黄＝次のページ・青＝前のページ・画面の上半分＝前・下半分＝次・縁（ベゼル）か電源キー＝設定へ戻る。ページは KAOS / PADS / SAMPLE / PIANO / GUITAR / GRID / 設定の 7 枚、1 行 22 文字以内・拡大 2.4 倍の 5x7 文字（`HelpView.cpp`、全テーマで色だけ変わる）。

## 6. GRID の重さと実機の [stat]

利用者の実機の数字（#5 の版、ギター／ピアノ画面）: `fps 9.4 | render 59852us push 40543us max frame 106688us | underrun 25→35（数秒ごと）`。1 フレーム約 100ms、タッチは 1 フレームに 1 回読むので反応が最大 0.1 秒遅れる。host の時間は実機より桁違いに軽く使えないため、**描画のピクセル数**を実機に合わせて見る（描画 60ms÷当時の約 56 万 px ≒ 0.1µs/px）。

原因と直し（host `build-host/perf_demo` で測定。NEON、塗り面積 Kpix/フレーム）:

| 画面 | 直す前 | 直した後 | 内容 |
|---|---|---|---|
| GRID | 557 | 292 | 全画面の塗りが 2 回（テーマと `renderPlay`）→ 1 回。セルの枠は「外側を塗る＋内側を塗る」の 2 回塗りを「内側 1 回＋輪郭 2px（`drawRoundRect`）」に |
| PIANO | 591 | 304 | 同上（鍵の枠も） |
| GUITAR | 536 | 282 | 同上（コード行の枠） |
| KAOS | 309 | 309 | 変更なし（比較用） |

- 予測（0.1µs/px）: GRID / PIANO / GUITAR の描画 60ms → 約 30ms。**未実測**。
- 音は GRID が重い原因ではない見込み: host で 1 ブロック（4ms 分）の時間は KAOS 4〜5µs・GRID（5 トラック演奏）10〜13µs・全部入り 23µs。止まっているクリップは回していない（`gridTick` は演奏中のセルだけ、レンダは `active` な声だけ）。ただし無音の声の control（exp / pow / tan）を毎チャンク回していたので、`silent()` の声は回さないようにした（`live`・ループ層）。
- 実機の 1 フレームを短くする仕組み（`src/` に追加。**実機で確認が必要**）:
  1. `DisplayHal::present()`: 16×16 のタイルごとにハッシュを取り、変わったタイルだけを `setClipRect` ＋ `pushSprite` で送る（60% 超が変わった時は全面）。`-DCW_FULL_PUSH=1` で従来の全面送りへ戻せる。
  2. `GfxM5`: 描画中に 4ms ごとに `M5.update()` ＋ タッチ・キーの読み取り（`kDrawPollUs`）。1 フレーム 30〜60ms でもタッチの遅れは最大 4ms 程度。読み取りは UI タスクと同じスレッドなのでロックは要らない。
  3. `AudioHal`: DMA を 4 本→6 本（遅延 16→24ms）。リフィル間隔の最大 `maxGap` を [stat] に追加。
- 実機の確認手順: USB で `[stat]`（5 秒ごと）を見る。画面は GRID・ピアノ・ギター・KAOS で 30 秒ずつ。直す前の `render` / `push` / `fps` / `underrun` と比べる。新しい項目: `push ... (diff Xus, dirty tiles N/900)`（`diff` はハッシュの時間、`dirty tiles` は変わったタイル数）、`maxGap`（音の補充の最大間隔。DMA の遅延 24ms を超えると途切れる）。ビルドに `-DCW_FULL_PUSH=1` を足すと従来の全面送りと比べられる。部分送りが画面に欠けや縞を出したら `CW_FULL_PUSH` を 1 にして、描画だけの効果を見る。

### 6.1 実機の実測を受けた直し（PR #6 の版の [stat]）

実測: `fps 11.6 | render 58860us push 22560us (diff 22472us, dirty tiles 0/900) max frame 86623us | maxRender 5684us maxGap 8108us`。

- **差分の方式を変更**: ピクセルのハッシュ（PSRAM を 434KB 読む）は変化ゼロでも 22ms かかっていた。やめて、`GfxM5` が**描画呼び出しごとに触れたタイルへ呼び出しの内容（種類・座標・色）を混ぜる**形にした。描画は決定的なので、タイルの呼び出しハッシュが前フレームと同じなら画素も同じ。PSRAM は読まない。`diff` は常に 0。変わったタイルだけを送る（隣り合う物は 1 回の `pushSprite`＋`setClipRect`）。6 割超が変わる・連続区間が 40 を超える・3 秒ごと・初回は全面送り。
- **描画の内訳の [stat]（新しい `[draw]` 行、5 秒ごとの 1 フレーム平均）**: `time us rest/text/ring/play (poll)` は、それぞれ文字（`pixText`・`segText`）・ベゼルのリング・PIANO/GUITAR/GRID の面（`renderPlay`）・それ以外（背景・XY 面・パッド・波形など）の描画にかかった µs と、描画中のタッチ読み取りにかかった µs。`calls` は種類ごとの描画呼び出し数（screen・px・line・rect・rrect・circ・tri・arc）、`area Kpx` は種類ごとの塗り面積。`-DCW_PROFILE=0` で時間の計測だけ止められる。
- **何が重いかの見立て**: 実測 2 点（旧: 呼び出し約 1000・面積 540Kpx で 59.8ms／今回: 呼び出し約 1950・面積 309Kpx（NEON KAOS の見込み）で 58.9ms）から、描画時間は「1 呼び出し約 18µs＋面積 1Kpx あたり約 77µs」とすると合う。つまり**面積だけでなく呼び出し数（特に太線を作る三角形）が重い**。30fps（描画 25ms 以下）には、呼び出し約 700 以下かつ面積約 100Kpx 以下が要る。`[draw]` の `calls` と `time us` でこの見立てを確かめて、次に減らす物（三角形の太線・文字の 1 ドット 1 矩形）を決める。
- **音のブロック 5.7ms**: 重い物を軽くした。ORGAN は 6 つの正弦の表引きを 2 回＋角度の恒等式に（4 音の和音で 1 ブロック host 19.5→15.3µs）、トレモロはチャンクごと 1 回。声が 6 を超えたら鳴り終わり中の声を 10ms で切る（`kSoftVoices`）。無音の声の control は飛ばす（前の直し）。実機の `maxRender` / `maxGap` で確かめる。

### 6.1b 実機の内訳を受けた直し（edcdc56 の版の [stat]・[draw]）

実測: `render 65150us push 3789us (dirty 20/900)`、`[draw] rest 18616 text 13227 ring 15866 play 17691 (poll 12939) | tri 622 circ 160Kpx rrect 182Kpx screen 217Kpx`。差分送りは効いた（push 22→4ms）。残りは描画 65ms で、うち 13ms はタッチ読み取り（I2C）で描画が止まっていた。

1. **タッチの読み取りを別タスクに**（`src/main.cpp` の `inputTask`）。コア 1・優先度 2（UI の描画タスクより上、音のコア 0 は触らない）。`M5.update()` の唯一の呼び出し元で、4ms ごとにタッチ・キー・傾き・電池を読む。I2C の待ちは CPU を使わないので、描画はその間も進む。App はスレッドセーフでないため、App への全呼び出し（このタスクと `loop()`）は `g_appMutex` を持って行う（エンジンのコマンドキューの生産者も常に 1 つ）。描画は 1 フレームの先頭で取ったモデルの**写し**から行う（途中で変わらない）。描画中の読み取りフックは廃止（`[draw]` の poll は消えた）。
2. **変わった所だけ描く（背景の焼き込みを自動で）**（`lib/chaoscore/src/gfx/TileGfx.h`）。テーマ・モードごとに背景を別スプライトへ焼く案は、各テーマの描画が背景と動く物を混ぜて描いているため書き直しが大きい。代わりに描画呼び出しの列そのものを使う: 直前のフレームがほぼ静止なら、描画を**記録モード**で 1 回走らせ（画素は書かない。全呼び出しを 16×16 タイルのハッシュに混ぜ、PSRAM のコマンドバッファ（36B×4096＝147KB）へ保存）、前フレームとハッシュが違うタイルを数個の矩形にまとめ、矩形ごとに保存した呼び出しを**その矩形でクリップして順番どおり再生**する（矩形に触れない呼び出しは何もしない）。矩形内は全面再描画と同じ画素になる。忙しい画面・初回・バッファ超過・180 フレームごとは従来どおり 1 回で全部描く。これで、動かない物（背景・縁のリング・大きな円・格子の枠・文字のラベル）は、変わらない限り再描画されず、動く物の周りだけが描かれる。
   - **host で全面再描画と画素単位で一致**を確認（`ctest tile_cache`: 10 テーマ × KAOS・PADS・SAMPLE・PIANO・GUITAR・GRID（再生中）・メニュー・設定変更・HELP の 2490 フレームで不一致 0）。記録パスは全面描画の約 20% の時間（host 26µs 対 134µs。画素を書かない分）。再生は記録した呼び出しの 22% しか実行しない。
   - **実機の描画時間の見込み**: 記録パスはレンダラ自身の計算だけなので、実測の 52ms（65−13）のうち画素を書く分（PSRAM への書き込み）が大半と見て、静止に近い画面（GRID 待機・PIANO / GUITAR の静止・メニュー・HELP）は記録 10〜15ms＋再生 2〜5ms ≒ **15〜20ms（50fps 前後）**。GRID で場面が再生中（セルの点灯・拍の脈動）はタイルの変化が増えるので 20〜30ms の見込み。NEON の KAOS のように全体が動く画面は全面描画のままで約 50ms（タッチ読み取りが消えた分だけ短くなる）。**これらは見込みで、実機の `[draw]` で確かめる**。KAOS 等を 25ms 以下にするには、次に太線の三角形（約 620 個）の呼び出しを減らす必要がある。
   - 実機で見る項目: `[draw] retained: two-pass frames a/b`（記録＋再生で描いたフレーム数）、`record N us, replay M us`、`calls recorded / rects / replayed / skipped`（再生した矩形数と、実行・飛ばした呼び出し数）。`input task: polls, worst us` はタッチタスクの回数と最悪の 1 回の時間。

### 6.1c 音が割れる（実機）

- **飽和（クリップ）**: 原因は出力段だった。各声の足し合わせは満杯の 2〜3.6 倍に達し（PARTY 2.4・GRID 3.2・全部入り 3.6）、旧出力段 `softclip(mix × 1.1)` が 0.4 付近から曲がり始めて 7〜20% のサンプルで潰していた（旧段の RMS は 0.49〜0.59＝ほぼ矩形波）。直し（`Engine.cpp` の出力段）: ①ミックスを 0.6 倍に絞る ②ピークリミッタ（しきい値 0.8、立ち上がりは速く、解放 120ms、なめらか）③0.7 まで完全に直線で 1.0 へ丸める膝（ソフトニー）④音量の上限を 1.0 に。直した後の host（全モード・PARTY・最大音量 VOLUME 10、`ctest headroom`）: リミッタ前のピークは 1.1〜2.2（以前 2.3〜3.6）、満杯超えは 0〜3.3%（以前 7〜20%）、ソフトニーに達するのは 0.2〜1.0%、出力のピークは 0.89〜0.95、int16 の満杯（|s|≥32700）は 0 個。音量は旧段より約 4.5〜5dB 小さい（旧は潰れて大きく聞こえていた）。
- **各音源の音量をそろえた**: 36 音源のゲインを、フレーズのピークと RMS の相乗平均が同じになるよう直した（ピーク 6400〜22900、RMS 0.073〜0.199。以前はピーク 3200〜26000、RMS 0.037〜0.52）。
- **スピーカー**: `kSpeakerMasterVolume` を 128（等倍）から 112（−2.4dB）に下げた（`-DCW_SPK_MASTER=NNN` で変えられる）。アンプ（AW8737A）側の歪みは host では測れないので、実機で確かめる: VOLUME 10 にして PARTY を鳴らし、割れが残るなら 112→104→96 と下げて聞き比べる。`[out]` 行の `output peak` が 0.95 を超えない・`soft knee %` が数 % 以内なら、ソフト側の飽和は無い（割れが残るならアンプ側）。
- **途切れ（underrun）**: 音のキューは 2 ブロック（8ms）で、`underrun` はその 8ms を過ぎたとき数える（DMA の 24ms がまだ残っていれば耳には聞こえない場合がある）。`maxGap` が 8067µs だったのはこのしきい値の近くだった。原因の見立て: 音の中の常時書き込み（FX 履歴 64KB を毎サンプル）が PSRAM にあり、パネルへの全面送り（PSRAM から DMA）と PSRAM のバスを取り合う。**FX 履歴を内部 RAM に移した**。描画の軽量化（上）で全面送りが減ることでも減る。DMA は 6 本（24ms）のまま。それでも増えるなら `kSpeakerDmaBufCount` を 8 に（遅れが 8ms 増える）。実機で `underrun`・`maxGap`・`maxRender` を見る。

### 6.1d 実機の切り分けを受けた決定と直し

切り分け（KAOS・起動直後・45 秒）: A（入力タスク無し）fps 10.9・render 49ms・push 39ms、B（記録再生も止める）9.6・61ms、C（弧を荒く）9.9・58ms、D（FX 履歴を PSRAM）9.9・58ms・heap 133KB。直す前は fps 4.6・render 140ms・push 73ms・heap 54KB。

- **既定**: 入力タスク無し（タッチは待ちの間・フレームの頭・push の直後に loop タスクで読む。入力タスクと `g_appMutex` のコードは削除）・retained 有り・弧は荒く（`CW_ARC_COARSE=1`）・FX 履歴は PSRAM（`CW_HIST_INTERNAL=0`）。
- **保存用バッファ**: 要求用 4.3KB と書き込み用の共有 1 本 4KB（以前は 12.5KB）。
- **push**: dirty 346/900 でも 39ms だった原因は、連続区間が 40 を超えると全面送りに切り替える条件でした（散らばった変化は区間が多い）。直し: 変わったタイルを**最大 8 個の矩形**にまとめ（`TileGfx::clusterDirty`、近い変化は 1 つに）、**矩形ごとに startWrite / setClipRect / pushSprite / endWrite**。パネルのフレームバッファ（`Panel_AMOLED_Framebuffer`）は 1 回の startWrite..endWrite の中で書いた範囲の外接矩形を送るので、散らばった変化を 1 回の書き込みにすると全面を送ってしまう。矩形ごとに分けて、送る面積に比例させる。矩形の合計が画面の 6 割を超えるときと 3 秒ごとだけ全面送り。`[stat]` の `push` に `copy`（フレームバッファへの写し）・`flush`（パネルへの送り）・`rects`（矩形数）・`Kpx sent`（送った画素数）を追加した。実機で、`flush` と `copy` が `Kpx sent` に比例するかを見る。
- **三角形の内訳**（NEON、host の `perf_demo`）: KAOS は文字 316・図形（リサジュー＋マスコット）336・リング 258・背景ほか 218・スペクトラム 128 の計 1259（実機の 1380 と近い）。PADS は 1136（ほか 634）、SAMPLE は 971。`[draw] triangles per frame by part` が実機でも同じ内訳を出す。
- **三角形を減らした**: リサジュー 72→48 分割＋輝きは 2 区間に 1 本、スペクトラムの輝きは高い棒だけ、`ntext` の輝きは大きい見出しだけ。KAOS は 1259→1107（−12%）、約 −2〜3ms の見込み。
- **まだ足りない**: 実測のモデル（1 呼び出し約 18µs＋1Kpx あたり約 77µs）で KAOS は約 1600 呼び出し・355Kpx＝約 55ms。25ms にするには呼び出しを半分以下にする必要があり、太線（四角形＝三角形 2 呼び出し）の輝き（太い暗い線＋細い明るい線の 2 度描き）をやめる／1 呼び出しの太線にする、全体が動く NEON の KAOS を背景＋少数の動く物に組み替える、といった構造の変更が要る。

### 6.1e push の二重コピーをなくす（38d87f3 の実測: copy 27.7ms・flush 14.4ms）

M5GFX 0.3.1 のソース（`Panel_AMOLED.inl`・`Panel_FrameBufferBase.inl`）を読んで確認した:
- StopWatch の `M5.Display` は `Panel_AMOLED_Framebuffer`（PSRAM のフレームバッファ）で、`M5.Display` への描画は**そのフレームバッファへ直接書き**、書いた範囲を `_range_mod` に記録する。最外側の `endWrite()`（autoDisplay）が `display()` を呼び、記録した範囲だけを 1 行ずつ DMA 行バッファへ `memcpy` して QSPI で送る（同期）。
- 以前は自前の PSRAM スプライトに描いて `pushSprite` でフレームバッファへ全画素を写していた。この写しが copy（27.7ms）で、描画のたびに二重に PSRAM を書いていた。
- **方式 (a) を採用**: `GfxM5` を `M5.Display` へ直接描く形にした（原点 (1,1) を足す）。`beginBatch()/endBatch()` = `startWrite()/endWrite()` で、1 回の flush は書いた範囲だけ。スプライト（434KB の PSRAM）と copy は無くなった。方式 (b)（スプライトを DMA で直接送る）は、M5GFX の公開 API にフレームバッファを経由せずにパネルへ送る経路が無い（パネルの `display()` はフレームバッファからだけ読む）ため不可。
- 変えた物: `TileGfx` が、全面を描くフレームは全体を 1 バッチ（flush は全面）、再生のフレームは**矩形ごとに 1 バッチ**（flush は矩形だけ）にする。`DisplayHal::present()` は無くなった。`[stat]` の `render` は「描画＋記録（flush を除く）」、`push` は「パネルの flush の合計」で、`copy` は無い。
- **まとめ方を細かく**: 変わったタイルを連続グループ（1 タイルの余白）にまとめ、箱の面積が変わったタイルの面積の 2 倍を超える箱は、空の行・列で再帰的に分ける（上限 16 矩形、超えたら全体 1 つ）。host（`ctest tile_cache`、2490 フレーム）では、clipped フレームで 1 フレーム 3.0 矩形・flush した 40,020 px が変わったタイル 23,584 px の 1.70 倍（以前は 1 つの大きな矩形で 217Kpx）。replay が実行する呼び出しも 23%→9% に減った。全面再描画と画素一致は 0 不一致のまま。
- **見込み**: 全体が動く画面（NEON の KAOS）は全面描画＋全面 flush で、push は flush だけの約 14ms（以前 42ms）。静止に近い画面は矩形の flush だけで数 ms。
- **輝きの 2 度描きをやめた**（NEON）: 太い暗い線＋細い明るい線を 1 本（少し太い）に。三角形は KAOS で 1259→997（−21%）。host の画像の前後: scratchpad の `chaoswatch-glow-before.png` / `chaoswatch-glow-after.png`（KAOS・PADS・SAMPLE・メニュー・録音・トーストを並べた）。

### 6.1f 帯（バンド）で描いて、まとめて PSRAM へ写す（`-DCW_STRIP=1` が既定・`0` で前の方式）

実機の実測（bdd5d3d）: 重い時は render 36〜56ms、うち replay 30〜46ms（1〜3 個の矩形へ 600〜860 呼び出し）。記録（record）は 8〜18ms で、同じ計算を画素を書かずにやっているので、replay の差は「画素を書く先」に出ている、という見立て。

M5GFX 0.3.1 のソースで確認できたこと（出典）:
- `Panel_FrameBufferBase.inl` の `writeFillRectPreclipped`（行ごとに `memset_multi`）・`drawPixelPreclipped`・`writePixels` は、描画 1 呼び出しごとに PSRAM の `_lines_buffer[y]` へ直接書き、`_range_mod` を広げる。三角形・円・円弧は走査線ごとの小さな塗り（数〜数十画素）に分かれるので、PSRAM への小さな書き込みが呼び出しの数だけ並ぶ。
- `writeImage`（同ファイル）は、回転 0・透過なし・同じ色深度（`no_convert`）なら **1 行 1 回の `memcpy`** で書く。
- 内部 RAM のスプライト（`LGFX_Sprite`）に描くと、同じ描画アルゴリズム（`LGFXBase`）が内部 RAM へ書く。
- **実機の PSRAM の書き込み速度そのものは host では測れない**ので、「PSRAM への細かい書き込みが遅い」は未検証。実機の `[draw] strip:` の数字で確かめる。

直し:
- `TileGfx` は、全ての再描画を「記録 → 帯ごとに再生」にした（`Gfx::bandPixels/bandOpen/bandClose`）。矩形（全面を含む）を、作業バッファに入る行数の帯に切り、帯ごとに記録した呼び出しのうち帯に触れる物だけを、帯の原点へずらして再生する（`OffsetGfx` / `GfxM5` の原点）。帯は黒で始め、描き終えたら `LGFX_Sprite::pushSprite` → `writeImage` で行ごとの連続コピーでフレームバッファへ写す。矩形ごとに `endWrite` で 1 回だけパネルへ送る（送る範囲は従来どおり）。
- 作業バッファは内部 RAM（DMA 可を優先、`CW_STRIP_ROWS` 行 × 466 画素 × 2B、既定 24 行 = 22.4KB。取れなければ半分に）。
- 記録が溢れた時（4096 呼び出し超）は、従来どおり 1 回で全部を直接描く。
- 画素は変わらない: `ctest tile_cache` が全面描画と画素単位で比べる。帯なし・16 行の帯・半端な帯（3000 画素）の 3 通り × 10 テーマ × 2490 フレームで不一致 0。
- 実機の切り分け: `-DCW_STRIP=0` で前の方式（フレームバッファへ直接描く）。`[draw] strip: bands N, draw into bands X us, copy to framebuffer Y us | mode M theme T`（1 フレーム平均）と、`[stack]` の `strip=` で確かめる。`X + Y` が前の replay より小さく、`Y`（写し）が数 ms なら効いている。
- 見た目を変えずに減らした物: NEON の軌跡（stepped）で、次の四角に完全に隠れる四角は描かない（指を止めると同じ所に積み重なる）。`hashframes`（10 テーマ × 3 モーション × 6 モード × 60 フレーム）で前後が全画素一致。

host で測った、描画量（NEON・5 秒平均・1 フレーム、前 = 帯なし／後 = 帯 24 行）は報告を参照。


**CoreS3 版（320×240・SPI の液晶）**: 同じ帯の方式で、書き込み先が PSRAM のフレームバッファではなく液晶になる。帯は内部 RAM に 320×24 行（15,360 B）を **2 枚**置き、1 枚へ描いている間にもう 1 枚を DMA で液晶へ送る（`GfxM5::initBand` の `mem2`、`GfxCanvasLcd`）。矩形の幅と帯の幅が同じなので、M5GFX の `Panel_LCD::writeImage` が帯全体を 1 回の `write_bytes` = 連続 1 本の DMA で送る（記述子は 15KB で 4 個）。PSRAM の 320×240 の canvas は、コマンドバッファが溢れて記録できないフレームと `CW_STRIP=0` のときの全面描画だけに使う（帯のときは触らない）。`[draw] strip:` が帯の数・帯への描画時間・送る時間、`[stat]` の push が最後の DMA の待ちを出す。
### 6.1g KAOS・SAMPLE・PADS が重い（実測 2026-12-06・NEON で 1 フレームのタイル 520 / 384 / 190）の直し

原因（host の `tile_budget report` で再現。NEON・待機の 1 フレームのタイル数）: ①`TileGfx` が描画呼び出しの内容を**外接矩形の全タイル**に混ぜていた（太線＝細い三角形 2 枚・大きな円の輪郭・縁だけの矩形は、矩形が広いだけで触るタイルは少ない）②装飾（回るリング・衝撃波・スペクトラムの輪・リサジュー・レーダー・歯車）の時計が毎フレーム進む③音のメーター（level・spectrum・kick・パッドの点滅）が毎フレーム違う値になる④進捗の円弧（ループ位置）は端が動くたびに全分割が作り直される。KAOS 520 の内訳（NEON）: 背景 374・スペクトラム 159・図形 102・リング 34・その他 76（重なりを含む）。

直し（見た目の意図は変えない・他のモードの画素は 1 つも変えない）:
- `TileGfx`: 形に合わせて触るタイルだけにハッシュを混ぜる（`mixShape`。三角形・線は行ごとの x 範囲、円の輪郭は環、枠線は縁。2px の余白で保守的）。画素は全面描画と同じ（`ctest tile_cache`、10 テーマ×3 帯設定で不一致 0）。これだけで NEON KAOS 待機 515→446。
- CALM ビュー（`Frame::calm` = KAOS・SAMPLE・PADS・滑らか・オーバーレイ無し）: 装飾の時計 `t` と音のメーターを 66ms（15Hz）刻み、`secS`（5Hz）をゆっくりした背景に、`App` が level / spectrum を 132ms ごとにだけモデルへ写す、beat・level・spectrum・padFlash を粗い段階に。`kick` で動く物は 2 状態に（`kk`）。回転は角度刻み（NEON の背景 3°・スペクトラム 11.25°・リサジュー 15°・ハブ 6°）、レーダー・歯車は拍の刻みで動く（補間しない）。ループの円弧は 30° の部品で作り、動くのは最後の 1 つだけ（`ui::loopArc`）。指に付く物は 16 点中 1 つおきの軌跡・波紋 1 つ・十字線は 12px 刻みで指から 120px まで。PAPER の揺れは 2 回/秒。
- 試験: `ctest tile_budget`（`host/tile_budget.cpp`・`host/tile_budget_table.h`）が 10 テーマ × KAOS・SAMPLE・PADS × 待機・触る・離した後・鳴っている の平均タイル数の上限を守る。目標（KAOS・SAMPLE を触っている最中 200 以下・PADS の待機 60 以下）は表より先に守る。例外は NEON の KAOS を触っている最中（約 240）。`tile_budget report` は部分（rest・text・ring・bg・spectrum・figure・trail）ごとの内訳も出す。

### 6.2 [stat] の項目の意味

| 項目 | 意味 |
|---|---|
| `fps` | 1 秒あたりのフレーム数 |
| `render` | 描画（`renderUi`）の平均 µs |
| `push` | パネルへの送り（`present`）の平均 µs。`dirty tiles N/900` は送ったタイル数（0 = 何も変わらず送らない） |
| `diff` | 常に 0（旧ハッシュ方式の名残） |
| `max frame` | 1 フレームの最大 µs |
| `audio blk` / `underrun` | 音の補充回数 / キューが空だった回数（増え続けたら途切れている） |
| `maxRender` | 音の 1 ブロック（128 サンプル＝4ms）の計算の最大 µs。4000 を超えると途切れる |
| `maxGap` | 音の補充の間隔の最大 µs（DMA 6 本＝24ms を超えると途切れる） |
| `[draw] time us rest/text/ring/play (poll)` | 描画の内訳（上） |
| `[draw] calls / area Kpx` | 種類別の描画呼び出し数と塗り面積 |

## 7. ピアノの当たり判定

描いた鍵は 42px（約 4mm）幅で、指より狭かった。当たり判定を見直した: 2 段の間の 8px の死角をなくす（境は y=210）・端の鍵は丸い画面の縁まで伸ばす・黒鍵は描画より左右 4px・下に 8px 広くして優先・上は y=60、下は y=362 まで（縦いっぱい）・鍵は 3 時 / 9 時のベゼルボタンより半径 212 まで優先（ベゼルは 205 から）。設定に PIANO SZ を追加: BIG（既定・5+5 鍵＝約 1.6 オクターブ・58px）/ HUGE（4+4 鍵・72px）/ FULL（7+7 鍵・従来）。

host `ctest piano_hit`: 狙った鍵の描画上の点に指を置き、検出点が最大 E px ずれる（E＝接触半径 4mm=42px / 5mm=52px、パネルは 1.75 インチ丸型 466px で約 10.5px/mm と仮定）として:

| 配置 | E | 狙った鍵 | 別の鍵 | どの鍵にも当たらない | 何かの鍵に当たる |
|---|---|---|---|---|---|
| FULL 従来 | 4mm | 34.9% | 49.2% | 15.9% | 84.1% |
| FULL 新 | 4mm | 43.7% | 56.1% | 0.2% | 99.8% |
| BIG 新（既定） | 4mm | 56.3% | 43.5% | 0.2% | 99.8% |
| HUGE 新 | 4mm | 66.1% | 33.7% | 0.2% | 99.8% |
| FULL 従来 | 5mm | 24.6% | 54.2% | 21.2% | 78.8% |
| FULL 新 | 5mm | 36.3% | 63.0% | 0.7% | 99.3% |
| BIG 新（既定） | 5mm | 47.8% | 51.6% | 0.6% | 99.4% |
| HUGE 新 | 5mm | 57.7% | 41.7% | 0.6% | 99.4% |

「別の鍵」が多いのは、鍵（4〜7mm）が指の誤差（4〜5mm）と同じ程度の大きさだからで、鍵そのものを大きくする BIG / HUGE が効く。ピアノの和音は CHORD ボタンのまま。保存の PIANO SZ は V4 の末尾（0=BIG、1=FULL、2=HUGE）。

### 7.1 ORGAN が鳴り続ける・音が悪い（実機の指摘）

- host で全経路を試験（`ctest features`、ORGAN・E.PIANO・GRAND × 押す→離す／押して隣へ滑る→離す／速い連打／鍵をまたいで揺らす／1 フレームに複数回のタッチ読み取り）: 離した後、全声が止まる（`keyVoicesActive()==0`）。エンジンの離す処理そのものには欠陥を再現できなかった。
- 実機で起こり得る原因として、離す瞬間の信号が飲み込まれる場合（黄の長押しの FX・メニュー／HELP が開く・タッチの読み取りの欠け）を塞いだ: `App::update` で「指が離れているのに PIANO の音が残っている」なら必ず離す（安全網）。FX の長押し開始・メニューを開く時にも離す。E.PIANO / GRAND は勝手に減衰するので気付かず、減衰しない ORGAN だけに見えた見込み。
- 音: `ctest organ_quality`（`organ_check.wav` を出力）で、単音・3 和音・7 和音・低い鍵・高い鍵・KAOS の ORGAN を測定: ピーク、クリップ数、調波以外のエネルギー（折り返し・ノイズ）、持続中と離した後の最大の段差、離した後の RMS。直す前は 7 和音でピーク 69%FS と音量の足し過ぎ、キークリックのノイズ（0.5）が大きかったので、ドローバーの重みの合計とゲインを下げ（7 和音 59%FS）、クリックを 0.18 に。折り返し（調波外のエネルギー）は 0.00〜0.06% で問題なし。

## 8. 設定の保存（V4）

`Settings4 = Settings3 + pianoSz + samplePreset`（末尾追加・magic 0xC0DE0105・40 バイト）。V1〜V3 の保存はそのまま読める（PIANO SZ は BIG、SMP SET は PARTY）。`ctest features` が V3 の読み込みと V4 の往復を検査。

## 9. 調べた出典（閲覧と検索のみ。導入・取得・コードの取り込みはしていない）

確認できた物だけ。**確認できなかった点**: Apple HIG の watchOS 固有サイズ・Material の 48dp・Wear OS のコントラスト比と最小文字サイズは公式ページから直接は確認できなかった。MIT Touch Lab の指先の寸法（8〜10mm / 10〜14mm）は二次資料のみで、資料により値が食い違う（16〜20mm と書く物もある）。Sound on Sound のクラップとハイハットの回は取得できず、クラップの「ずらしたノイズバースト」は基礎知識。モーダルの比（自由棒 1:2.76:5.40:8.93、マリンバ 1:4:10）の出典は見つからず、基礎知識として使った。

- 方式: FM（比と指数）https://en.wikipedia.org/wiki/Frequency_modulation_synthesis ・ ウェーブテーブル https://en.wikipedia.org/wiki/Wavetable_synthesis ・ Karplus-Strong https://en.wikipedia.org/wiki/Karplus%E2%80%93Strong_string_synthesis ・ フォルマント https://en.wikipedia.org/wiki/Formant ・ ハードシンク https://en.wikipedia.org/wiki/Oscillator_sync ・ グラニュラー https://en.wikipedia.org/wiki/Granular_synthesis
- ドラム合成（Gordon Reid, Sound on Sound "Synth Secrets" 系）: バスドラ https://www.soundonsound.com/techniques/synthesizing-drums-bass-drum ・ スネア https://www.soundonsound.com/techniques/practical-snare-drum-synthesis ・ シンバル https://www.soundonsound.com/techniques/practical-cymbal-synthesis ・ カウベル/クラベス https://www.soundonsound.com/techniques/synthesizing-cowbells-claves
- 音色の分類の考え方: General MIDI（16 ファミリー） https://en.wikipedia.org/wiki/General_MIDI （分類は「役割」を主軸、「発音原理」を副にした）
- チップ系: https://www.nesdev.org/wiki/APU_Pulse ・ https://www.nesdev.org/wiki/APU_Triangle ・ https://www.nesdev.org/wiki/APU_Noise ・ バイトビート http://countercomplex.blogspot.com/2011/10/algorithmic-symphonies-from-one-line-of.html ・ https://en.wikipedia.org/wiki/Bytebeat
- 丸い小さな画面・触る大きさ: https://developer.apple.com/design/tips （44pt・文字 11pt）・ https://www.w3.org/WAI/WCAG21/Understanding/target-size.html ・ https://www.w3.org/WAI/WCAG22/Understanding/target-size-minimum.html ・ https://www.nngroup.com/articles/touch-target-size/ （1cm 角・約 2mm の間隔・見た目と当たりの非対称）・ https://developer.android.com/design/ui/wear/guides/foundations/adaptive-design （余白は割合・小さい丸画面から設計）・ https://en.wikipedia.org/wiki/AMOLED ・ https://en.wikipedia.org/wiki/Fitts%27s_law
