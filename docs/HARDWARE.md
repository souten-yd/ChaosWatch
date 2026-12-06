# ChaosWatch CW-01 — Hardware / HAL notes (M5Stack StopWatch, SKU C152)

Everything below was read from the library sources the firmware is pinned to
(**M5Unified 0.3.1**, **M5GFX 0.3.1**, both tagged 2026-11-29) and the M5Stack docs. Where
the docs and the sources disagree, the sources win, because that is the code that runs.

## 1. SoC and memory

| Item | Value |
|---|---|
| SoC | ESP32-S3R8 (dual-core LX7 @ 240 MHz), 8 MB **OPI** PSRAM, 16 MB flash |
| PSRAM use | UI canvas 466×466×2 = 434 KB, mic buffer 6 s × 24 kHz × 2 = 288 KB, M5GFX panel framebuffer (468×468×2 ≈ 438 KB) |
| Internal RAM use | 3 × 512 B audio blocks, I2S DMA, M5GFX DMA line buffers |

`board_build.arduino.memory_type = qio_opi` is required. Without OPI PSRAM, M5GFX logs
"M5StopWatch: OPI-PSRAM is disabled; direct drawing may render incorrectly", and the canvas
cannot be allocated.

## 2. Pin / bus map

| Function | ESP32-S3 GPIO / bus | Source |
|---|---|---|
| Display CO5300 (QSPI, SPI2, 80 MHz write) | CS 39, SCLK 40, IO0 41, IO1 42, IO2 46, IO3 45, TE 38 (input) | M5GFX `board_detect/m5/generated/esp32s3_board_data.hpp`, `esp32s3.inl` |
| Display geometry | M5GFX panel 468×468, x offset 6; visible round area 466 px → our canvas sits at (1,1) | same |
| Internal I2C (port 1) | SDA 47, SCL 48 | M5Unified `_pin_table_i2c_ex_in` |
| External I2C (port) | SCL 11, SDA 10 | same |
| Touch | CST820 @0x15 (older units) or CST9217 @0x5A (newer), INT 13. Raw range 0..233, mapped to panel pixels by M5GFX | `esp32s3_construct.inl` |
| PMIC M5PM1 | I2C 0x6E. Power key → `M5.BtnPWR` (click/hold states only). PM1 G2 = charge status | `m5unified_i2c_addr.hpp`, `Power_Class.inl` |
| IO expander M5IOE1 | I2C 0x4F. G1 USB-C mux, **G3 audio power**, **G4 display power**, **G9 vibration motor (PWM ch1, 2 kHz)**, **G10 speaker PA enable** | `M5Unified.inl`, `Power_Class.inl` |
| Codec ES8311 | I2C 0x18. I2S MCK 18, BCK 17, WS 15; **DOUT 21** (speaker, I2S0); **DIN 16** (mic, I2S1) | `M5Unified.inl` `_begin_audio` |
| Amp | AW8737A (enabled through M5IOE1 G10 by M5Unified) | — |
| IMU | BMI270 on internal I2C | M5Unified IMU auto-detect |
| RTC | RX8130 (VBAT is a 10 µF cap: time is lost quickly without the battery) | `RTC_Class.inl` |
| KEYA (yellow) | GPIO 2, active low → **`M5.BtnA`** | `M5Unified.inl` `update()`: bit0 = !GPIO2 |
| KEYB (blue) | GPIO 1, active low → **`M5.BtnB`** | bit1 = !GPIO1 |

## 3. Display path

`M5.Display` on the StopWatch is a `Panel_AMOLED_Framebuffer` with `autoDisplay = true`.
Drawing goes into a PSRAM framebuffer, and each outermost `endWrite()` streams the dirty
rectangle to the panel over QSPI (two DMA line buffers, synchronous). Per frame we:

1. `renderUi(gfx, model)` into a 466×466 RGB565 `M5Canvas` in PSRAM (`src/hal/GfxM5.h`
   maps cw::Gfx 1:1 to M5GFX; `fillArc` angle semantics are identical, except that we turn a
   zero span into a full ring to match the host rasterizer).
2. `M5.Display.startWrite(); canvas.pushSprite(&M5.Display, 1, 1); M5.Display.endWrite();`
   gives exactly one flush per frame (~434 KB over QSPI, about 11 ms at 80 MHz ×4).

The frame rate is capped at about 60 fps. The serial log reports the real fps, average render
and push times, and the worst frame.

## 4. Audio: speaker, mic, and half-duplex operation

* Speaker: `M5.Speaker` on I2S0, configured to **32 kHz** (the engine rate, so the mixer does
  no resampling), DMA 8 × 128 frames (32 ms), with the M5Unified speaker task at prio 20 on
  core 0. Our `cw_audio` task (prio 19, core 0) calls `engine.render(buf, 256)` and
  `M5.Speaker.playRaw(buf, 256, 32000, false, 1, /*ch*/0, false)`. It rotates 3 buffers and
  refills only while `M5.Speaker.isPlaying(0) < 2`, the pattern `Speaker_Class.hpp`
  documents for runtime-generated data. Master volume 128 is unity gain with the StopWatch
  preset `magnification = 4`. The user volume is applied in the engine.
* **The speaker and the mic cannot run at the same time.** Both use the single ES8311 and share
  MCK/BCK/WS, and M5Unified's enable callbacks reprogram the codec. A recording does this:
  1. Mute the audio task (handshake). The task keeps calling `engine.render()` in real time
     but discards the output, so the sequencer clock and command queue keep running.
  2. `M5.Speaker.stop(); M5.Speaker.end();`
  3. `M5.Mic.config({sample_rate = 24000, task prio 20, core 0}); M5.Mic.begin();`
  4. Queue `M5.Mic.record(buf + n, 1200, 24000)` while `M5.Mic.isRecording() < 2`. A release
     callback counts the completed samples, and the UI loop uses that count for the level
     meter and progress.
  5. `M5.Mic.end(); M5.Speaker.begin();`, then unmute.
  6. `App::onSampleRecorded(buf, n, 24000)` runs on the UI task. The buffer is one 6 s PSRAM
     block that stays valid until the next recording.
  Steps 1–5 run on a worker task (`cw_mic`, core 1), so the UI keeps rendering throughout.
* The ES8311 analog stage needs about 1 s to warm up after power-up (M5Unified
  `Mic_Class.hpp`), and M5Unified powers the analog stage down on every `Mic.end()`. The first
  part of each recording can therefore be digital zeros. The HAL trims up to 1.5 s of leading
  near-silence (|s| ≤ 2). Expect the first ~0.5–1 s of a "blue-hold" sample to be lost.

## 5. Power, haptics, battery

* `M5.Power.setVibration(level)` sets M5IOE1 PWM ch1 duty to `level*4095/255` (0 = off). It
  is an I2C write, so `Platform::vibrate(ms, strength)` starts the motor and the UI loop stops
  it later. Nothing blocks.
* `M5.Power.getBatteryLevel()` (0–100) and `M5.Power.isCharging()` are polled every 5 s.
* `M5.begin()` keeps the default `output_power = true` (M5PM1 external output). If nothing
  is attached to the port, setting it to false would save some battery. This has not been
  measured.

## 6. Building and flashing

### PlatformIO (recommended)

```
pio run -e m5stack-stopwatch            # build
pio run -e m5stack-stopwatch -t upload  # flash
pio device monitor -b 115200            # logs: [stat] fps / heap / psram every 5 s
```

The env uses the **pioarduino** platform release `55.03.313` (arduino-esp32 **3.3.13**, IDF 5.5).
That platform needs PlatformIO core **≥ 6.2.0**. Use the *pioarduino IDE* VSCode extension, or
install the core fork the same way CI does:
`pip install https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.2.0.post1.zip`.
The `platformio.ini` header explains why the docs' `espressif32 @ 6.12.0` (arduino-esp32 2.0.17)
is not used. GitHub Actions (`.github/workflows/build.yml`) builds the firmware and uploads
`firmware.bin`, `bootloader.bin` and `partitions.bin`. To flash those by hand:

```
esptool.py --chip esp32s3 --baud 921600 write_flash \
  0x0 bootloader.bin 0x8000 partitions.bin 0x10000 firmware.bin
```

(For a fully erased chip, also flash `boot_app0.bin` from the arduino-esp32 package at 0xe000.)

### Arduino IDE 2.x / arduino-cli

1. Boards Manager: install **M5Stack** board package **3.3.7 or newer** (URL
   `https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json`), then select
   board **M5StopWatch**.
2. Library Manager: install **M5Unified ≥ 0.3.1** and **M5GFX ≥ 0.3.1** (the docs' minimum is
   0.2.15 / 0.2.21, but this code was checked against 0.3.1).
3. Run `tools/make_arduino_sketch.sh`. It creates `build/arduino/ChaosWatch/ChaosWatch.ino`
   plus a copy of `src/`, and symlinks `lib/chaoscore` into `~/Arduino/libraries/`.
4. Open `ChaosWatch.ino`. Check *Tools → PSRAM = OPI PSRAM*, *Flash Size = 16MB*,
   *USB CDC On Boot = Enabled* (the M5StopWatch board definition should already default to
   these). Then upload.
   Note: Arduino IDE builds everything with `-Os`. PlatformIO builds `chaoscore` with `-O2`.

### Download mode

If the upload cannot connect (for example, the firmware crashed with USB-CDC down), press and
hold the **power key for about 2 s until the internal green LED lights**, then release. The
device then waits in download mode. Upload again, then press reset or power-cycle.

## 7. Known risks / to verify on hardware

| Risk | Notes / mitigation |
|---|---|
| Toolchain choice | pioarduino 55.03.313 / arduino-esp32 3.3.13 is what M5Unified's CI builds. It is new (Nov 2026). Fallback: `55.03.38`. The docs' espressif32 6.12.0 (Arduino 2.0.17) is no longer CI-tested by M5Unified. |
| Mic warm-up | First ~1 s of each recording may be silent (codec analog power-up). It is trimmed, but the user loses that audio. A fix would need M5Unified to keep the ES8311 ADC powered between captures. |
| Mic gain | The StopWatch mic preset is PGA +21 dB, ADC +6 dB, and the default `magnification 16` (×8 after oversampling). Loud sources may clip. If they do, lower `mic_config_t::magnification` in `MicRecorder.cpp`. |
| IMU axes | The BMI270 orientation relative to the panel is undocumented. Set `CW_TILT_X/Y` in `src/hal/HalConfig.h` (or via `-D`) on hardware. |
| Touch controller variants | Units ship with CST820 or CST9217. M5GFX auto-detects them. Only single touch is used. |
| Shared I2C | Touch, IMU, PMIC, IO expander and codec share I2C port 1. Codec switching on the `cw_mic` task runs at the same time as UI-task I2C reads; M5GFX's per-port recursive mutex serializes them. |
| Frame rate | Full-frame push is about 11 ms of QSPI plus the PSRAM copy. Heavy UI frames plus PSRAM contention with the audio task could drop below 40 fps. Watch `[stat]`. |
| Power key | `BtnPWR` only reports click/hold (from the PMIC), not raw edges. A click is delivered to the App as DOWN+UP in the same frame. A long hold is handled by the PMIC (power off). |
| Audio underruns | `[stat] underrun` counts times the speaker queue was empty. If it rises, increase `kSpeakerDmaBufCount` or check `maxRender` (must stay well below 8000 µs per 256-sample block). |

## 11. M5Stack CoreS3 (`pio run -e m5stack-cores3`, `-DCW_BOARD_CORES3=1 -DCW_UI_CORES3=1`)

Same engine and App; the HAL differs and the screen is the CoreS3's own (320×240, touch only) (M5Unified 0.3.1 sources: `M5Unified.inl` board tables, `M5GFX.cpp` `Panel_M5StackCoreS3_T`, `Touch_M5StackCoreS3`).

| Item | CoreS3 |
|---|---|
| Display | ILI9342C 320×240 SPI (no panel framebuffer, MISO shared on GPIO35, readable → `shot` works); touch FT6336 (M5GFX `Touch_FT5x06`), 2 points, x 0..319 / y 0..239 |
| Memory | ESP32-S3, 8 MB **QSPI** PSRAM (`qio_qspi`, not OPI), 16 MB flash, `default_16MB.csv` (app0 0x10000 / app1 0x650000 each 0x640000) |
| Audio | AW88298 speaker (I2S1, BCK 34 / WS 33 / DOUT 13, magnification 4), ES7210 mic (I2S1 too, DIN 14) → speaker and mic share the I2S port, so `MicRecorder`'s speaker-end → mic-begin → speaker-begin sequence is required (and is what it does) |
| Keys | no A / B buttons and no bezel: everything is on the screen (below); power key = AXP2101 `getPekPress` → `BtnPWR.wasClicked()` → `Key::PWR` = HOME / back |
| Haptics / LED | none (`vibrate()` is a no-op, the M5PM1 LED call is StopWatch-only) |
| IMU | BMI270; axes not remapped by M5Unified (tilt sign is a provisional default, see `HalConfig.h`) |

### Screen and controls (`CW_UI_CORES3`)

The watch picture is not used. `lib/chaoscore/src/ui/s3/` holds a 320×240 layout (`S3Layout.h`: every hit-test the App needs, same
names as `ui::layout`) and its renderer (`S3Render.cpp` toolkit / bar / rail, `S3Modes.cpp` six play surfaces, `S3Panels.cpp` HOME /
SETUP / HELP / REC). `App.cpp` picks the layout at compile time (`namespace lay`), `renderUi()` forwards to `s3::render()`, and
`app/App_cores3.inc` turns touches on the on-screen controls into the same actions the watch's keys and bezel trigger.

```
 0        48   88        192  232  276  320
 +--------+----+----------+----+----+----+   0
 | FACE   | <  |  sound   | >  | FX | REC|        top bar, 40 px
 +----+---+----+----------+----+----+----+  40
 | S0 |                                  |
 | S1 |        play surface              |        rail 44 px: the mode's four soft buttons (the watch's bezel buttons)
 | S2 |        276 x 200                 |
 | S3 |                                  |
 +----+----------------------------------+ 240
```

| Watch | CoreS3 |
|---|---|
| blue tap (next mode) | FACE → HOME panel: six mode tiles, SETUP, HELP |
| yellow tap (next sound) | `<` `>` (both directions, repeat while held; the name is a button too) |
| hold yellow + drag (punch-in FX) | FX latches; the surface drives the FX until FX is tapped again |
| hold blue (sample the mic) | REC starts; a tap anywhere (or the power key, or 6 s) stops |
| bezel 12 / 3 / 6 / 9 | rail S0..S3 |
| yellow + blue (settings) | HOME → SETUP: 2 × 4 cells per page, left 60 px of a cell = value down, the rest = up |

A finger belongs to what it started on (`App::s3Filter`): fingers that start on a button never play, fingers on the surface (max 2)
go on to the mode. All targets are at least 40 px (5 mm); the FULL piano's white keys are 39 px. Two skins: NIGHT / DAY (SETUP → THEME).

Drawing: a 320×240 RGB565 `M5Canvas` (internal RAM, PSRAM fallback) behind `GfxCanvasLcd`, `TileGfx(…, 320, 240)` on top (20 × 15
tiles); a frame sends only the changed rectangle over SPI (full screen ≈ 30 ms). The renderer is built for that: animated things have
fixed places (spectrum blocks, loop lamps, step lamps), glows fade in steps. `host/cores3_native.cpp` measures it (`ctest -R cores3`):
playing sends 4–34 % of the screen per frame on average. Previews: `cores3_native preview <dir>`.

"Back" = boot the other OTA slot (`DevicePlatform::returnToLauncher`) when it holds a valid app.
Screen grab for checks: `tools/serial_shot.py /dev/ttyACM0 out.png` (sends `shot`, works on both boards).
