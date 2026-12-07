## yoRadio Fusion: ProS3 radio + April's Speaker

A fork of [`SimZs/yoRadio-Fusion`](https://github.com/SimZs/yoRadio-Fusion) (built on e2002's ёRadio)
for two devices, one codebase, one PlatformIO env per device:

| Device | Env | Board header | Doc |
|--------|-----|--------------|-----|
| ProS3 radio: Unexpected Maker ProS3 + ILI9341 + custom PCB + HiGrow BT companion | `yoradio-um_pros3-ili9341` (default) | [`boards/pros3.h`](boards/pros3.h) | [`docs/PROS3.md`](docs/PROS3.md) |
| April's Speaker: Unexpected Maker FeatherS3[D] + Pirate Audio 3W HAT + microSD + Node BT companion | `aprils-speaker` | [`boards/aprils_speaker.h`](boards/aprils_speaker.h) | [`docs/APRILS_SPEAKER.md`](docs/APRILS_SPEAKER.md) |

The Bluetooth companion firmware (classic-BT ESP32 for A2DP send/receive) is a separate project:
[BT-A2DP-Source-HiGrow](https://github.com/starsalmon/BT-A2DP-Source-HiGrow), protocol in
[`docs/BT_COMPANION.md`](docs/BT_COMPANION.md).

### Build

Build one env at a time (the shared framework is reinstalled when envs/projects switch; see below):

```bash
pio run -e yoradio-um_pros3-ili9341      # ProS3
pio run -e aprils-speaker                # April's Speaker
pio run -e <env> -t buildfs              # SPIFFS image (logos are generated automatically)
pio device monitor -b 115200
```

Every firmware build must end with both guard lines. Otherwise the image is renamed
`firmware.bin.REJECTED` and must not be flashed:

```
[fw-guard] lwip: Audio_IDF_MOD build linked (OK)
[fw-guard] sd_diskio: CMD12 fix linked (OK)
```

### Safe flashing

General rules:

- **Never interrupt a flash** (no unplugging, no Ctrl-C, no second tool on the port).
- **Never flash anything older than the tag `milestone-2026-10-18-bt-rx-stable`**:

  ```bash
  git merge-base --is-ancestor milestone-2026-10-18-bt-rx-stable HEAD && echo OK-to-flash
  ```
- Name the port explicitly and make sure it is the right device.
- Keep the last known-good `.bin` so you can roll back.

**ProS3: app only, at 0x10000.** Don't use `-t upload` (it rewrites the bootloader and partition
table too). Write only the app image:

```bash
pio run -e yoradio-um_pros3-ili9341      # check both [fw-guard] OK lines
~/.platformio/penv/bin/python ~/.platformio/packages/tool-esptoolpy/esptool.py \
  --chip esp32s3 --port <PROS3_PORT> --baud 921600 --before default_reset --after hard_reset \
  write_flash 0x10000 .pio/build/yoradio-um_pros3-ili9341/firmware.bin
```

0x10000 is `app0` in [`partitions/partition_16MB_ota_spiffs_bigspiffs.csv`](partitions/partition_16MB_ota_spiffs_bigspiffs.csv).
SPIFFS (`uploadfs`) is separate and only needed when `data/` changed.

**April's Speaker: upload check.**

1. Copy `platformio_private.ini.example` to `platformio_private.ini` (gitignored) and set
   `upload_port` to the FeatherS3 and `custom_upload_mac` to its MAC (`pio device list`).
2. Unplug the "GoL" ProS3 (and any other ESP32-S3).
3. Run `pio run -e aprils-speaker -t upload`.

`tools/pio/verify_aprils_speaker_upload.py` guards `upload` and `uploadfs`. From the USB descriptors
only, it refuses unless the port is the only Espressif device plugged in, is not a ProS3, and is a
FeatherS3 (UM USB PID/product, or the MAC in `custom_upload_mac`). Details:
[`docs/APRILS_SPEAKER.md`](docs/APRILS_SPEAKER.md#build--upload).

### Repo layout

- **Board config**: [`boards/<device>.h`](boards/); [`myoptions.h`](myoptions.h) only selects one
- **PlatformIO envs**: [`platformio.ini`](platformio.ini); local overrides in `platformio_private.ini` (gitignored)
- **Build scripts**: [`tools/pio/`](tools/pio/) (lwip swap, SD patch, fw guard, per-env data overlay, upload check)
- **Playlist**: [`data/data/playlist.csv`](data/data/playlist.csv) (`Name<TAB>URL<TAB>0`), shared by both devices
- **Per-device SPIFFS overlay**: `boards/<device>/data/` (`custom_data_overlay`)
- **Wi‑Fi credentials**: `data/data/wifi.csv` (gitignored) from [`data/data/wifi.example.csv`](data/data/wifi.example.csv)
- **Logos source**: [`images_src/station_logos/`](images_src/station_logos/) (tracked); generated `data/logos/*.ylg` (gitignored)

### Documentation

- **Docs index**: [`docs/README.md`](docs/README.md)
- **Devices**: [`docs/PROS3.md`](docs/PROS3.md), [`docs/APRILS_SPEAKER.md`](docs/APRILS_SPEAKER.md)
- **BT companion + UART protocol**: [`docs/BT_COMPANION.md`](docs/BT_COMPANION.md)
- **Controls**: [`docs/CONTROLS.md`](docs/CONTROLS.md)
- **Known issues**: [`docs/KNOWN_ISSUES.md`](docs/KNOWN_ISSUES.md)
- **TODO / Roadmap**: [`docs/TODO_ROADMAP.md`](docs/TODO_ROADMAP.md)
- **Worklog (history)**: [`docs/WORKLOG_AND_POLISH_NOTES.md`](docs/WORKLOG_AND_POLISH_NOTES.md)
- **Upstream snapshot testing**: [`docs/UPSTREAM_TESTING.md`](docs/UPSTREAM_TESTING.md)
- **Station logo pipeline**: [`images_src/station_logos/README.md`](images_src/station_logos/README.md)
- **Plugin API**: [`src/pluginsManager/README.md`](src/pluginsManager/README.md), [`src/plugins/README.md`](src/plugins/README.md)

## What’s custom in this fork

Most of this is ProS3 hardware support; options are per board in `boards/<device>.h`.

- **PROS3 hardware bring-up**: LDO2 (3V3_AUX) enable + optional external antenna init in `src/yoradio_user.cpp`
- **Battery gauge**: MAX17048 via I2C (can be disabled in the board header with `BATTERY_ENABLED 0`)
  - Uses MAX17048 **ALRT** pin (ProS3: `BATTERY_INT` / GPIO10) for low-battery alert threshold (default 5%) to reduce reliance on slow % polling
  - Battery implementation lives in `src/battery/` (`battery.h/.cpp`)
- **Ambient backlight auto-dimming (BH1750, optional)**:
  - Uses a BH1750 light sensor on the same I2C bus as the MAX17048 (ProS3: GPIO8/9)
  - Auto brightness is smoothed and respects the user’s brightness slider as a **max cap**
  - **Build-time**: enable the sensor with `BH1750_ENABLE` in the board header
  - **Runtime** (MQTT/HA): enable + tune ALS mapping without rebuilding (see MQTT section)
- **Deep sleep power management**:
  - Wake pins: `WAKE_PIN1` + optional `WAKE_PIN2` (RTC GPIO only) via ext1 wake
  - Auto deep sleep (when wake pins are configured): `AUTO_DEEPSLEEP_IDLE_MINUTES`, `AUTO_DEEPSLEEP_BATT_PCT`
- **Charging bolt (footer)**:
  - Uses **5V sense OR MAX17048 charge-rate OR full battery** to decide whether to show the bolt (more robust across different power-path wiring)
- **NeoStatus LED (NeoPixel / ring)**:
  - NeoStatus can drive either the ProS3 onboard WS2812 (GPIO18) **or** an external NeoPixel ring
  - On the PCB build, it drives an **8‑pixel ring on GPIO14** via:
    - `NEOSTATUS_PIN`
    - `NEOSTATUS_COUNT`
  - This fork currently keeps NeoStatus intentionally minimal (to avoid a tangled config surface):
    - Boot animation
    - Volume spin feedback
    - Podcast RSS indexing animation
    - Mode/Power button LED handling
- **Offline SD playback + footer connectivity UX**:
  - Switch into SD mode without needing Wi‑Fi (avoid unnecessary reboots)
  - Footer IP shows `no IP` when disconnected instead of `0.0.0.0`
  - Wi‑Fi icon logic improved (5-step RSSI + explicit “not connected” icons)
- **Display tuning**:
  - `TFT_SPI_FREQ` is used by the ILI9341 driver and logged at boot as `##[BOOT]# TFT_SPI_FREQ <value>`
- **Unicode SSIDs on boot screen**:
  - The classic boot font can’t render arbitrary emoji; non‑ASCII SSID characters are shown as `U+XXXX` to avoid garbled glyphs.
  - Special case: 👾 (U+1F47E) is rendered as a built-in custom glyph, so `"Connecting to 👾"` looks right.
- **Date format mapping fixed (web UI + TFT)**: `dateFormat` is now consistent (see below)
- **Station logos (SPIFFS `.ylg`)**:
  - Logos are generated from `images_src/station_logos/` into `data/logos/*.ylg`
  - PNG alpha is supported (alpha → RGB565 color-key `0xF81F`; firmware treats that key as transparent)
  - Lookup uses the **stable playlist name** so logos don’t disappear when ICY metadata changes the displayed station title
  - `.ylg` header is packed (14 bytes) in both generator and firmware
- **Bluetooth receive (phone -> radio) via the companion (optional)**: Bluetooth mode hands the I2S bus to the
  companion (A2DP sink), shows title/artist, knob press mutes. See [`docs/BT_COMPANION.md`](docs/BT_COMPANION.md)
- **Bluetooth audio output (A2DP Source) via companion ESP32 (optional)**:
  - ESP32‑S3 is BLE-only, so Classic-BT A2DP TX is handled by a second ESP32 over UART + I2S
  - Output can be toggled (speaker vs BT) and the footer shows BT **off/searching/connected/audio** state (separate BT icon left of the speaker)
  - Podcasts can be 48kHz: the ProS3 now informs the companion of PCM sample-rate changes (`SR 44100|48000`) so BT output stays pitch-correct (companion resamples to A2DP’s fixed 44.1kHz)
- **Bi-amp DSP crossover (2x MAX98357, optional)**:
  - Uses **one I2S stereo stream** and routes **low band** to one channel and **high band** to the other
  - Wiring: both MAX98357 share `I2S_BCLK`/`I2S_LRC`/`I2S_DOUT`, then strap one amp to **Left** and the other to **Right** using the MAX98357 LRC strap pin
  - DSP is **compile-time optional** (`BIAMP_ENABLE=1`), and **auto-bypasses** when Bluetooth output is selected
  - Runtime tuning (MQTT/HA): enable/disable, low-on-left vs low-on-right, crossover Hz
  - Note: older “tweeter protection HP” fields are retained for EEPROM compatibility but are currently **not used** in the DSP path.
- **SD/Podcast playback UI**:
  - Optional **track position overlay** (`mm:ss / mm:ss`) shown while playing SD/Podcast
  - Controlled via the board header:
    - `TRACKPOS_ENABLE` (0/1)
    - `TRACKPOS_REPLACE_WEATHER_WHILE_PLAYING` (0/1) — if enabled, temporarily hides weather while the counter is visible
- **Audio/UI performance work** (opt-in diagnostics + throttling):
  - 1Hz audio diagnostics (`[AUD] …`) and display loop diagnostics (`[DSP] …`)
  - Adaptive VU throttling based on buffer health and audio loop time
  - Text scrolling throttles during playback to avoid starving audio
- **Moode playlist import helper**:
  - `tools/moode/export_moode_radio_to_yoradio_csv.py` can pull stations from `http://moode.local` and merge into `data/data/playlist.csv`
- **Filesystem ordering fixes**: SPIFFS mount timing fixed (theme load only after `SPIFFS.begin()`)

## Date format mapping (`dateFormat`)

Source of truth is `src/displays/widgets/widgets.cpp`:

- `0`: `DD/MM/YYYY`
- `1`: `DOW - DD MONTH`
- `2`: `DOW - DD/MM/YYYY`
- `3`: `DOW - MONTH DD`
- `4`: `DOW - MM/DD/YYYY`
- `5`: `MONTH DD, YYYY`

## MQTT + Home Assistant

MQTT is enabled/disabled via `MQTT_DISABLE` in the board header. This fork includes Home Assistant MQTT discovery and additional state topics.

- **Key options**:
  - `MQTT_DISABLE`: set to `1` to disable MQTT entirely
  - `MQTT_QUIET_LOGS`: set to `1` to suppress noisy AsyncMqttClient INFO logs on Serial

- **State topics (retained)** (assuming `MQTT_ROOT_TOPIC` already ends with `/`):
  - `availability`: `online|offline` (LWT is `offline`)
  - `status`: JSON including playback + station + mode + brightness

- **Screen brightness**
  - `brightness`: user brightness slider (0..100)
  - `brightness_current`: effective brightness after ALS/dimming (0..100)

- **ALS / auto brightness (BH1750)**
  - `als_enable`: `ON|OFF`
  - `als_lux_current`: live lux reading (integer `lx`)
  - `als_min_pct`, `als_max_pct`: clamp range (0..100)
  - `als_update_ms`: update interval (200..10000)
  - `als_alpha_x100`: smoothing (0..100)
  - `als_gamma_x100`: response curve (10..250 → gamma 0.10..2.50)
  - `als_lux_min`, `als_lux_max`: mapping bounds (`lx`)

- **Audio controls**
  - `volume`: (0..100), `cmd/volume`
  - EQ: `bass`, `middle`, `treble`, `balance` (all -16..16) with matching `cmd/*` topics

### Bi-amp DSP controls (MQTT)

If you build with `BIAMP_ENABLE=1`, you can control the bi-amp DSP crossover at runtime over MQTT (and via Home Assistant discovery).

- **State topics (retained)**:
  - `biamp_enable`: `ON|OFF`
  - `biamp_map`: `Low->Left|Low->Right`
  - `biamp_crossover_hz`: integer (Hz)

- **Command topics**:
  - `cmd/biamp_enable`: `ON|OFF` (also accepts `1|0`, `enable|disable`, `true|false`)
  - `cmd/biamp_map`: `Low->Left|Low->Right` (also accepts `left|right`, `1|0`)
  - `cmd/biamp_crossover_hz`: integer Hz (clamped 50..20000; DSP also clamps relative to sample-rate)
 
Notes:
- These entities are only published when `BIAMP_ENABLE=1` at build time.

- **Home Assistant discovery (retained)**:
  - Published under `homeassistant/<component>/<nodeId>/<objectId>/config`
  - Exposes sensors + buttons + sliders (volume/brightness stay in sync)

## PlatformIO scripts (important)

`platformio.ini` runs these (`tools/pio/`):

- `apply_audio_idf_mod.py`: swaps in the patched `liblwip.a` + `libesp_netif.a` (stops web-radio
  stalls) before the link, and patches the Adafruit GFX `glcdfont` icon glyphs
- `patch_sd_shared_spi.py`: patches the framework `sd_diskio.cpp` (shared-bus lock + CMD12 fix)
- `fw_guard.py` (post): rejects an image without the lwip mod or the CMD12 fix
- `ha_board_meta.py`: injects HA device metadata defines
- `pre_fs_generate_logos.py`: generates logos during `buildfs/uploadfs`
- April only: `patch_adafruit_spitft_pins.py`, `per_env_data_dir.py`, `verify_aprils_speaker_upload.py`

## Playlists

`data/data/playlist.csv` is tab-delimited:

```
Station Name<TAB>https://example/stream<TAB>0
```

### Podcast mode (flat episodes list)

Podcast sources live in `data/data/podcasts.csv` (tab-delimited):

```
Show Name<TAB>https://example/show.rss<TAB>5
```

When you switch to **Podcast** mode, the firmware fetches each RSS feed, extracts the most recent N episodes, and writes a generated episode playlist to:

- `SPIFFS:/data/podcast_episodes.csv` (tab-delimited, same format as `playlist.csv`)

Notes:

- The generated playlist is designed to reuse the existing station browser:
  - **Top line** (station name) shows the **podcast/show name**
  - **Second line** (title) shows the **episode title**
- Some BBC feeds use `open.live.bbc.co.uk/mediaselector/.../audio-nondrm-download-rss/...` links in RSS; the firmware rewrites those to `audio-nondrm-download` so the episode URLs match what works in a browser.
- Episode list generation runs in a **background task** and is guarded to reduce watchdog/network contention:
  - It refreshes on entering Podcast mode (throttled, see below), and can refresh again after playback stops while still in Podcast mode (also throttled).
  - It avoids rebuilding while audio is actively playing, and aborts early if you leave Podcast mode mid-refresh.
- Uploading a new `podcasts.csv` via the web UI will remove the generated playlist/index so it rebuilds next time you enter Podcast mode.

Indexing behavior:

- **Entering Podcast mode** will perform an RSS refresh + index build at most **once every ~3 hours** and shows **progress** on the player screen.
  - Switching into Podcast mode again within that window reuses the cached `podcast_episodes.csv` list (no refresh).
  - **Press MODE while it's indexing to cancel.** The build stops (within ~4 s worst case, usually immediately), the previous episode list is kept, and the mode change then happens as normal.
  - **Booting into Podcast mode uses the existing list** (controls aren't running yet at boot, so a refresh there couldn't be cancelled). The refresh happens the next time you enter Podcast mode. With no list yet (first boot), boot still builds one.
- Feeds are read in 1.5 KB chunks through a streaming parser (`src/core/podcast_rss.h`) that only keeps title / `itunes:subtitle` / enclosure URL, so long show notes no longer slow it down or cause episodes to be dropped.
- **Per-feed cache**: each feed's last episodes are stored in `SPIFFS:/data/pc_<hash>.tsv` with its `ETag` / `Last-Modified`. Refreshes send a conditional GET; an unchanged feed answers `304` with no body (BBC and risky.biz feeds do; ABC feeds don't, so they're always fetched). A feed that fails or times out keeps its cached episodes instead of disappearing. Caches of feeds removed from `podcasts.csv` are deleted after the next full refresh; caches are not written if SPIFFS has less than 16 KB free.
- If you ever hit a `Stack canary` crash during indexing, increase `PODBUILD_STACK` in `src/core/podcasts.cpp`.

Resume behavior:

- Podcasts support **best-effort resume** (last ~10 episodes) keyed by the **episode enclosure URL**.
  - Checkpoint saved roughly every ~10s while playing, and flushed on stop.
  - Resume uses HTTP **Range** requests; if a host doesn’t accept ranges, the episode will start from the beginning.
  - Resume state lives at `SPIFFS:/data/podcast_resume.bin`.


### Import stations from Moode (fast)

If Moode is reachable from your dev machine:

```bash
python3 tools/moode/export_moode_radio_to_yoradio_csv.py \
  --base-url "http://moode.local" \
  --merge \
  --playlist "data/data/playlist.csv"
```

This pulls Moode’s `cfg_radio` from `command/cfg-table.php?cmd=get_cfg_tables` and appends new stations by unique URL.

## Station logos

More info: [`images_src/station_logos/README.md`](images_src/station_logos/README.md)

Summary:

- **Source**: `images_src/station_logos/*.png|*.jpg` (tracked)
- **Podcast show logos (cached)**: `images_src/podcast_logos/*.png` (tracked; fetched from RSS on `buildfs/uploadfs`)
- **Output**: `data/logos/*.ylg` + `data/logos/index.tsv` (gitignored; uploaded to SPIFFS)
- **Default logo**: `images_src/station_logos/default_logo.png` → `/logos/default.ylg`
- **Default podcast logo**: `images_src/podcast_logos/default_podcast.png` → `/logos/podcast_default.ylg`
- **Generation** runs automatically on filesystem builds:

```bash
platformio run -e yoradio-um_pros3-ili9341 -t uploadfs
```

Notes:

- Podcast show logo fetching is **best-effort** during filesystem builds. To disable it (offline builds), set `PODCAST_LOGOS_FETCH=0`.

## Controls

The full upstream-style controls reference (buttons/encoders/IR/touch) lives here:

- [`docs/CONTROLS.md`](docs/CONTROLS.md)

## Diagnostics / debug toggles

All the usual “turn on logging” knobs live in the board header under `/* DIAGNOSTICS */`.

- **IR / controls (reduce Serial noise)**:
  - `IR_WAKE_DIAG_LOG`: set to `1` to log the IR wake “waiting for POWER code” flow
  - `IR_RECORD_DIAG_LOG`: set to `1` for verbose IR record/learn logs
- **BT companion UART debug**:
  - `BT2_DIAG_LOG`: set to `1` to log BT companion UART commands/responses + state transitions

- **Display**:
  - `DSP_DIAG_LOG`: prints `DspTask.core` and `[DSP] …` loop timing
  - `VU_PERF_LOG`: prints VU draw timing stats
- **Audio**:
  - `AUDIO_DIAG_LOG`: prints `[AUD] …` once per second (codec, SR/ch/br, buffer %, loop times, task HWM)
  - `AUDIO_DIAG_LOG_INTERVAL_MS`: cadence
- **Task/core pinning (advanced)**:
  - `AUDIO_TASK_CORE_ID`, `DSP_TASK_CORE_ID`
- **Controls polling task (optional)**:
  - Defaults to “poll on every Arduino loop”
  - You can experiment with a separate polling task via `CONTROLS_TASK_ENABLE`

## NeoPixel status tuning knobs (ProS3)

This fork can run a small “NeoStatus” animation engine for either:

- the ProS3 onboard WS2812 (single pixel), or
- an external NeoPixel ring (e.g. 8px behind the rotary knob).

- **Enable/disable**
  - `NEOSTATUS_ENABLE 1` (set `0` to disable)
  - `NEOSTATUS_BRIGHTNESS` (0..255) controls overall brightness

- **Select which NeoPixel device NeoStatus drives**
  - `NEOSTATUS_PIN` (GPIO)
  - `NEOSTATUS_COUNT` (number of pixels; set to `1` for a single pixel)

- **Ring behavior**
  - When `NEOSTATUS_COUNT > 1`, NeoStatus maps “pulse sequences” to **spins**:
    - 1 pulse = 1 spin
    - 2 pulses = 2 spins
    - BT SEARCHING/CONNECTED “pulses” become a continuous spin
  - Spin rate: `NEOSTATUS_SPIN_PERIOD_MS` (default 500ms per full rotation)
  - Optional: `NEOSTATUS_COLORFUL_ENABLE 1` enables a multi-color “dual comet” effect for sequences

- **Colors** (override in the board header)
  - `NEOSTATUS_BOOT_RGB`
  - `NEOSTATUS_NET_RGB`
  - `NEOSTATUS_SD_RGB`
  - `NEOSTATUS_RADIO_START_RGB`
  - `NEOSTATUS_PODCAST_START_RGB`
  - `NEOSTATUS_SPK_SELECT_RGB`
  - `NEOSTATUS_WIFI_LOST_RGB`
  - `NEOSTATUS_SLEEP_RGB`
  - `NEOSTATUS_LOW_BATT_RGB`
  - `NEOSTATUS_BT_SEARCH_RGB`
  - `NEOSTATUS_BT_CONN_RGB`

- **Timing**
  - `NEOSTATUS_BOOT_DELAY_MS`
  - `NEOSTATUS_NET_DELAY_MS`

## Known issues

More info: [`docs/KNOWN_ISSUES.md`](docs/KNOWN_ISSUES.md)

- **SD → WEB → HLS AAC stall (real bug)**: certain HLS AAC stations may fail to start after SD playback.
- **Some AAC stations are “CPU heavy”** and can make UI responsiveness / VU refresh worse.
- **FLAC**: decodes cleanly; very high-bitrate streams from distant servers can underrun (32 KB TCP window, see KNOWN_ISSUES).
- **SD hot-insert**: brief white flash (shared SPI bus); accepted, intentionally not fixed.
- **SD album art**: disabled.
- **Podcast indexing**: press MODE to cancel (the old list is kept). Boot uses the existing list and defers the refresh. Web UI / MQTT mode changes still can't cancel it, because they're handled by the same blocked loop.

## TODO / Roadmap

More info: [`docs/TODO_ROADMAP.md`](docs/TODO_ROADMAP.md)