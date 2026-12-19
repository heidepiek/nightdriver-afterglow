# NightDriver Afterglow TODO & Roadmap

## 1. Hexagon & Q*bert (`~/src/hex`)
* [x] **Audit & salvage `~/src/hex`**: Synthesized complete architecture guide ([docs/hex/hex_architecture.md](hex/hex_architecture.md)) and rescued browser rapid-prototyping sandbox ([docs/hex/hexproto.html](hex/hexproto.html)). Ready to retire `~/src/hex`.
* [ ] Implement isometric Q*bert arcade simulation on 271-pixel hex grid (per [docs/qbert.md](qbert.md)).

## 2. Hardware Bring-up & Multi-Channel
* [x] **LightCrafter-16 Bring-up**: Added `custom_lightcrafter16.in_` (symlinked to `custom_lightcrafter16.ini`) using `-DLED_PINS=...` via FastLED's Channels API (no `ws281xgfx_16channels.patch` needed). Verified 8MB Octal PSRAM, all 16 channels registered, and live strip output on Rev B bench hardware.
* [x] **Waveshare ESP32-S3-RGB-Matrix** (`ws_s3_hub75-64x64`): Complete esp-hub75 bring-up once the RMA board arrives.
* [x] **Memory type check**: Verified `dev_ws_s3_hub75` memory type (`opi_opi`) against schematic (ESP32-S3-WROOM-2-N32R16V has 32MB Octal Flash & 16MB Octal PSRAM). Updated comments in `platformio.ini`.
* [x] **Hardware Ethernet Support**: Implemented reusable `ENABLE_ETH=1` support in `nd_network` using Arduino-ESP32's native `ETH.h` (`ETH_PHY_W5500`) and standard `ETH_PHY_*` macros. Verified DHCP over copper on LightCrafter-16 (`192.168.2.27` with Wi-Fi disconnected). Ready to reuse for GLEDOPTO and Waveshare Ethernet boards.
* [ ] **Rename `GetWiFiLocalIP()` / `IsWiFiConnected()`**: Now that wired Ethernet is supported, rename these (or add honest `GetLocalIP()` / `IsNetworkConnected()` primary APIs) across `src/` and `include/effects/`.
* [ ] **Persistent Display Rotation Setting**: Persist software display rotation (e.g., `rotate 180`) in `DeviceConfig` / settings so inverted/flipped matrices survive power flickers without needing telnet.
* [ ] **LightCrafter-16 IR & `WIZ_RESET_PIN` Gating**: When `ENABLE_ETH=0` on LightCrafter-16 (or before Ethernet init), verify whether `IO3` (`WIZ_RESET_PIN`) needs a board-gated pulse (`-DCONTROLLER_LIGHTCRAFTER16=1`) to release the `U5` (`74LV4066PW,118`) mux for `IR`/`VBUS_DET`/`WIZ580_nINT`/`RS485_DE`.
* [x] **LightCrafter-16 Power Telemetry (`VMES`/`IMES`)**: Implemented in `SystemHardwareHub` (decoupled from I2C via `HAS_I2C_BUS`) returning `std::optional<float>` from `GetBusVoltage()` / `GetBusCurrent()`. Uses verified `10k/1.43k` (`VMES`) and `5.1k/10k` (`IMES`, `ACS770xCB-100U-PFF`) dividers with boot auto-zeroing (`[280, 380] mV` window). Verified on Rev B bench hardware up to 4.8 A.
* [ ] **DDP vs Color Server / `LEDS_AS_MATRIX`**: Decide whether a lightweight DDP UDP receiver sidecar near `src/socketserver.cpp` is worth maintaining (vs directing users to WLED), and retire/resolve any leftover `LEDS_AS_MATRIX` notes.

## 3. Effects Modernization & Engine Optimization
* [x] **PatternCyclicCA (Scrubbed)**: Retired from active roadmap. Boundary absorption on low-res matrices collapses spiral rotors into diagonal wipes; code preserved in git history.
* [ ] **SoulMate (`*SM*`) & Legacy Matrix Effects**:
  * [x] Audit ATMega-era code: matrix render paths are 100% single-precision `float`/fixed-point FPU math.
  * [x] Optimize `PatternLife`: eliminated 65,536 modulo divisions per frame via branchless coordinate wrapping; converted generational transitions to $O(1)$ ping-pong buffer toggles; removed dead 4,096-iteration copy loop and redundant CRC allocation.
  * [x] Optimize `PatternSMStarDeep`: converted 8-bit `sin8()`/`cos8()` float pipeline to integer fixed-point math; halved inner vertex trig calculations; added $O(1)$ bounding-box clipping in `DrawStarLine()`.
  * [ ] Refactor remaining heavy patterns (`PatternSMFire2021/2012`, `PatternSMNoise*`).
  * [ ] Audit bounds checking & loop variable underflows (`uint8_t` iterators vs native `int`).
* [ ] **Audio/FFT Optimization**: Evaluate replacing `kosme/arduinoFFT` with Espressif’s `esp-dsp` (leveraging ESP32-S3 LX7 PIE vector instructions).
* [x] **FastLED Tech Debt**: Clean up `reinterpret_cast` warnings/errors in the LED controller bottom-half.

## 4. Core Firmware Modernization (C++26 Standards)
* [x] **Constants**: Replaced legacy math macros (`PI`, `M_PI`, `TWO_PI`) with `<numbers>` (`std::numbers::pi_v<float>`).
* [ ] **Retire TaskManager VAXian Idle Spinners (`taskmgr.cpp`)**: Replace Dave's legacy VAX-era `IdleTask` busy-loop CPU-burn architecture (`Idle0` and `Idle1` spinning at `tskIDLE_PRIORITY + 1`) with native FreeRTOS idle hooks (`vApplicationIdleHook`) or tickless idle accounting. The current custom idle tasks consume massive CPU cycles simply measuring unspent time, starve priority 0 tasks like `prvIdleTask` (which reaps deleted task memory and stacks), and generate heat on battery/USB devices for zero architectural benefit.
* [ ] **Data Structures**: Migrate raw C arrays to `std::array` across effects and math classes for bounds safety and range support.
* [ ] **Memory Operations**: Audit manual `memset`/`memcpy` in network/display buffers; migrate to `std::fill`, `std::copy`, or value initialization.
* [ ] **Ownership / Allocations**: Review raw `new` and `auto p = ...` in network/socket code for migration to `std::make_unique`.
* [x] **Debugger enhancements**: Add `gpio` and `dump` commands in `debug_cli` using `StreamToCli` to expose `gpio_dump_io_configuration()`, `esp_intr_dump()`, `esp_timer_dump()`, and `esp_vfs_dump_fds()`.

## 5. PlatformIO & Build Hygiene
* [x] Modularize `platformio.ini` using `custom_*.ini` includes to compose hardware + capability flags.
* [x] Prune redundant environments and reduce cold-build times.
* [x] **Triage abandoned boards**: `m5stackdemo` and `ledstrip_feather_wrover` are already safely parked in `custom_legacy_props.in_` outside the active build matrix.
* [x] **Triage stale remote branches**: Pruned 5 obsolete/merged branches from GitHub (`waveshare-hub75`, `feat-tinyled-qmi8658-hub`, `robertlipe-patch-1`, `fix/ci-windows-and-fastled-pin`, `jules-fix-windows-ci-parallel-*`). Retained `origin/node` and `origin/arduino4`.
* [ ] **Self Identification**: Since we preserved the SHA256(?) hash to the build and in d7f119e3d2ed320323bbec71fe53ce6ee2af0298, panic_tool can dig throgh the archives of build images to find the (symbolized, with debug symbols) firmware.elf by firmware version, it's helpful to know what version we're actually executing (we don't even REALLY know which of the two system images we're running), we should call esp_app_get_elf_sha256_str (?) (or as appropriate) so we can ask the firmware what version is currently running.  That's probably announced in PrintOutputHeader(), but maybe debug_cli.cpp gets a new entry in core_commands that adds a way to return the hash of the currently running image. Actually, maybe we just let it ride along in PrintHelp(). DoPartitions() or maybe DoUptime(), but that seems a bit week. Needs more thought. I suddenly miss SCCS and what(1) strings in the binary. OK, whew! That moment passed. See if there's anything useful in $(esptool image_info ./.pio/build/tinyled-hex/firmware.bin) or related interrogations that make sense to ride along in this sidecar.
