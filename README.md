# 聚气罗盘 · Luopan Qi

A feng-shui **Luopan** (羅盤) tilt game for the **UNIHIKER K10** (ESP32-S3).
Tilt the board so the cinnabar needle swings into the glowing jade sector, hold it
steady to gather *qi*, and lock it in before the round timer runs out. Run out of
lives and the board speaks **"气数已尽"** ("your qi is spent") out loud.

Built with the **PlatformIO CLI** — no VSCode required.

---

## Gameplay

- The K10's accelerometer drives a cinnabar compass needle (gravity, not a real magnetometer — the K10 has none).
- Each round, one of the 8 trigrams (八卦) lights up as the lucky direction (jade wedge).
- Aim the needle into the wedge and **hold steady ~1.2 s** to lock the qi → score up, golden LED flash, a chime.
- Miss the deadline → lose a life (one of the 3 onboard RGB LEDs goes dark), low buzz.
- Every 3 points the level rises: the lucky window narrows and the timer shortens.
- 3 misses → **game over**, TTS announces 气数已尽. Press **A** to restart.
- High score is persisted to flash (survives reboot).

## Controls

| Input | Action |
|-------|--------|
| Tilt the board | Aim the needle |
| Hold needle in jade wedge | Gather qi / lock |
| Button **A** | Restart after game over |

## Hardware

- **UNIHIKER K10** (ESP32-S3, 240×320 LCD, onboard accelerometer, 3× RGB LED, speaker).
- USB-C data cable.

No SD card, camera, or extra wiring needed.

## Build & Flash

Requires [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) (CLI).

```bash
# build
pio run

# upload to the board
pio run -t upload

# serial monitor (115200)
pio device monitor
```

The DFRobot platform + board are pulled automatically from `platformio.ini`:

```ini
[env:unihiker]
platform = https://github.com/DFRobot/platform-unihiker.git
board    = unihiker_k10
framework = arduino
```

### Gotcha: the Bluetooth serial port

PlatformIO sometimes auto-detects macOS's `/dev/cu.Bluetooth-Incoming-Port` and the
upload fails with *"No serial data received."* The `platformio.ini` here pins the USB
port with a glob so this doesn't happen:

```ini
upload_port  = /dev/cu.usbmodem*
monitor_port = /dev/cu.usbmodem*
```

If the board still won't enumerate: re-seat the USB cable (must be a **data** cable),
or hold **BOOT** while plugging in.

## Tuning

If the needle moves the wrong way or feels too twitchy, tweak the two macros at the
top of [`src/main.cpp`](src/main.cpp):

```cpp
#define TILT_SENS 1.0f   // sensitivity multiplier
#define TILT_INV  1      // flip to -1 if the needle is mirrored
```

## How it works

A few implementation notes worth calling out:

- **Partial refresh, no flicker.** The ornate rings, 24 mountains, and 8 trigrams are
  drawn **once per round**. Every frame only the inner disc (taiji + needle + gauges)
  is repainted via `clearLocalCanvas` over an offscreen sprite, then blitted once with
  `updateCanvas`. No full-screen clear → no flicker.
- **No filled-triangle primitive.** The K10 canvas API can't fill a triangle, so the
  needle uses a hand-rolled scanline `fillTriangle()`.
- **Taiji by scanline.** The 太极 yin-yang is a cream circle, a left-half ink fill drawn
  scanline-by-scanline, two half-circle "heads", and two eyes.
- **Gravity compass.** Direction is `atan2(ax, -ay)` — screen angle with 0° = up,
  clockwise positive.
- **Audio.** In-game chimes use `Music::playTone`; the game-over line uses the onboard
  ASR/TTS engine (`asr.speak`).

## Project layout

```
src/main.cpp     # the whole game
platformio.ini   # board + upload config
include/ lib/    # standard PlatformIO dirs (unused)
```

## Developing with Claude Code

This project was built with the help of a UNIHIKER K10 Arduino skill. If you use
Claude Code, install it from
[rockets-cn/unihiker-k10-skills](https://github.com/rockets-cn/unihiker-k10-skills)
for K10 API reference and upload helpers.

## License

[MIT](LICENSE) © sharkqwy
