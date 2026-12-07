# CLAUDE.md — Architecture & Development Guide

## Target & Version
- Hardware: **Waveshare ESP32-S3-Touch-AMOLED-1.75C** (`esp32s3`, 32 MB QIO flash, 8 MB octal PSRAM, CO5300 466×466 AMOLED, QMI8658 IMU, AXP2101 PMU, ES8311/ES7210 audio).
- Firmware version: **`2.0.0`** (defined in `firmware/CMakeLists.txt` via `PROJECT_VER`).

## Repository Layout
- `ui/` — Platform-independent LVGL 9.5 + C UI shared verbatim between ESP32-S3 firmware and desktop simulator:
  - `face.h`, `face.c`, `face_math.h`: Dual-core analytical span 3D renderer (`eye_rows_fast` + `fill16` + `blend565_u5`) with cat-eye slit (`slit`) and 4-point star (`star`) pupils, per-eye heterochromia (`color2`, `pupil_color2`, `hetero`), zero-copy `face_present` streaming hooks and full-ball fallback (`eye_rows`) placed in `.iram1.face` (`FACE_HOT`) and compiled with `-O3 -fno-math-errno -fno-trapping-math`.
  - `pip.h`, `pip.c`: Pet mood/reaction controller, customizable RGB eye colors (`pip_set_colors`), heterochromia (`pip_set_hetero`, `pip_set_colors2`), 5 pupil presets (`normal`, `cat`, `small`, `big`, `star`), 8 persistent personas (`angry` default, `auto`, `happy`, `chill`, `suspicious`, `curious`, `love`, `rage`), 6 expressive autonomous idle skits (`pip_idle_play`), upward menu swipe, tap/pet, and direct panel frame streaming (`s.was_direct` transition sync).
  - `pet.h`, `pet.c`: Tamagotchi state machine (`PET_VERSION 4`) and mood evaluation tree.
  - `apps.h`, `apps.c`: Kept apps only — `persona` («Характер») 2×4 picker, `pupils` («Зрачки») 5-style pupil + heterochromia picker, and `care` («Пип»).
  - `shell.h`, `shell.c`: Single rotary `MENU_LIST` launcher (`MAX_APPS 4`) with `shell_imu_gyro()` 6-axis entry point.
  - `theme.h`, `theme.c`: Single AMOLED dark theme (`th`).
  - `voice.h`, `voice.c`, `imu.h`, `imu.c` (6-axis gyro+accel complementary filter, 360° horizon roll + vertical-axis yaw looking), `mic.h`, `mic.c`, `doodle.h`, `doodle.c`.
  - `ui/fonts/`: Only `font_instr_{20,28,40}.c` (Latin + Cyrillic; avoid unsupported Greek/symbol codepoints in UI strings).
- `firmware/` — ESP-IDF v5.5 project:
  - `main/main.c`: TE-synced zero-copy CO5300 flush pipeline (`panel_present_direct`), event-driven `panel_task`, QMI8658 6-axis gyro+accel (`QMI_CTRL7=0x03`, `QMI_CTRL3=0x56`), adaptive sensor/mic/audio sleep delays, NVS keys (`pet`, `power`, `feat`, `bright`, `eco`, `sclera`, `iris`, `sclera2`, `iris2`, `hetero`, `pupil`, `persona`).
  - `main/debug.c`: USB Serial JTAG (`@S`, `@C`, `@P`, `@U`, `@H`, `@N`, `@K`, `@T`, `@B`) telemetry (including `fps`/`draw`/`rnd`/`te`) and CLI (`color`, `color2`, `hetero`, `pupil`, `pupils`, `persona`, `personas`, etc.).
  - `sdkconfig.defaults`: `-Os` (`CONFIG_COMPILER_OPTIMIZATION_SIZE=y`), `CONFIG_LV_DEF_REFR_PERIOD=5`, BLE/NimBLE omitted, `LV_BUILD_EXAMPLES`/`LV_BUILD_DEMOS` and 33 unused LVGL widgets disabled (`CONFIG_LV_USE_*=n`).
- `sim/` — Host LVGL simulator (`pipsim`), offscreen C tests (`face_test`, `pet_test`, `voice_test`), and `sim/check.py`.
- `web-flasher/` & `tools/gen_manifest.py` — ESP Web Tools flasher (`manifest.json` + `build-info.json`) deployed automatically by `.github/workflows/deploy.yml`.
- `docs/` — Web Serial config panel (`docs/index.html`) and mood-tree debugger (`docs/debug.html`).

## Build & Verification Commands
- Configure & build simulator: `cmake -S sim -B build -G Ninja && cmake --build build`
- Unit & smoke tests: `./build/face_test`, `./build/pet_test`, `./build/voice_test`, `python3 sim/check.py`
- Keep `sim/lv_conf.h` LVGL widget flags synchronized with `firmware/sdkconfig.defaults`.
- Note on ESP32-S3 dual-core locking: `lvgl_task` (prio 6, core 0) must never spin-wait on `face_busy` owned by `face_master_task` (prio 4, core 0); coordinate face buffer resets asynchronously in `tick_cb()`.
