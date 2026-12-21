# NightDriver Afterglow TODO & Roadmap

## 1. Hexagon & Q*bert (`~/src/hex`)
* [ ] Implement isometric Q*bert arcade simulation on 271-pixel hex grid (per [docs/qbert.md](qbert.md)).

## 2. Hardware Bring-up & Multi-Channel
* [x] **Persistent Display Rotation Setting**: Persist software display rotation (e.g., `rotate 180`) in `DeviceConfig` / settings so inverted/flipped matrices survive power flickers without needing telnet.
* [ ] **LightCrafter-16 IR & `WIZ_RESET_PIN` Gating**: When `ENABLE_ETH=0` on LightCrafter-16 (or before Ethernet init), verify whether `IO3` (`WIZ_RESET_PIN`) needs a board-gated pulse (`-DCONTROLLER_LIGHTCRAFTER16=1`) to release the `U5` (`74LV4066PW,118`) mux for `IR`/`VBUS_DET`/`WIZ580_nINT`/`RS485_DE`.
* [ ] **DDP vs Color Server / `LEDS_AS_MATRIX`**: Decide whether a lightweight DDP UDP receiver sidecar near `src/socketserver.cpp` is worth maintaining (vs directing users to WLED), and retire/resolve any leftover `LEDS_AS_MATRIX` notes.

## 3. Effects Modernization & Engine Optimization
* [ ] **SoulMate (`*SM*`) & Legacy Matrix Effects**:
  * [ ] Refactor remaining heavy patterns (`PatternSMFire2021/2012`, `PatternSMNoise*`).
  * [ ] Audit bounds checking & loop variable underflows (`uint8_t` iterators vs native `int`).
* [ ] **Audio/FFT Optimization**: Evaluate replacing `kosme/arduinoFFT` with Espressif’s `esp-dsp` (leveraging ESP32-S3 LX7 PIE vector instructions).

## 4. Core Firmware Modernization (C++26 Standards)
* [ ] **Retire TaskManager VAXian Idle Spinners (`taskmgr.cpp`)**: Replace Dave's legacy VAX-era `IdleTask` busy-loop CPU-burn architecture (`Idle0` and `Idle1` spinning at `tskIDLE_PRIORITY + 1`) with native FreeRTOS idle hooks (`vApplicationIdleHook`) or tickless idle accounting. The current custom idle tasks consume massive CPU cycles simply measuring unspent time, starve priority 0 tasks like `prvIdleTask` (which reaps deleted task memory and stacks), and generate heat on battery/USB devices for zero architectural benefit.
* [ ] **Data Structures**: Migrate raw C arrays to `std::array` across effects and math classes for bounds safety and range support.
* [ ] **Memory Operations**: Audit manual `memset`/`memcpy` in network/display buffers; migrate to `std::fill`, `std::copy`, or value initialization.
* [ ] **Ownership / Allocations**: Review raw `new` and `auto p = ...` in network/socket code for migration to `std::make_unique`.

## 5. Host-Native Testing & Effect Previewer
* [ ] **Host-Native ASan/UBSan Effect Harness**: Build a lightweight host C++26 binary (no PlatformIO, no ESP-IDF/WiFi/DMA emulation) compiled with `clang++ -std=gnu++26 -fsanitize=address,undefined -fno-omit-frame-pointer`:
  * Shim only the minimal FastLED surface (`CRGB`/`CHSV`, `lib8tion` math/noise, `ColorFromPalette`, `blur2d`), a `GFXBase` backed by `std::vector<CRGB>` (ASan red-zones catch `leds[-1]` / OOB writes automatically without `mmap` guard pages), and deterministic `millis()` + existing `simbeat`/fake audio stubs.
  * Instantiate every matrix/hex effect at real geometries (`64x64`, `64x32`, `32x32`, `16x16`, `19x19` hex / 271 px) **plus** an obnoxious prime size (e.g. `37x23`) to expose hardcoded `64`/`32` assumptions, and step `Draw()` for ~60 frames to catch wraparounds, `uint8_t` underflows, div-by-zero, shift UB, and uninitialized ctor members.
  * Optional follow-on: wire the same host framebuffer to a simple window (Qt/SDL/pygame or `nightdriver_client.py` `DRLC` stream) for fast desktop effect debugging without flashing hardware.
* [ ] **Python Capture Protocol Regression Tests (`tools/test_nightdriver_client.py`)**: Formalize the inline `DRLC` framing test into stdlib `unittest` covering `19x19` hex (271 px) auto-detection, `19x19` rect (361 px), `271x1` strip with explicit `--hex-layout none`, and `64x64` matrix alignment across consecutive frames.
