# Pedestrian alert — edge firmware

ESP-IDF firmware for the edge device. It detects pedestrians on the device with
Espressif's INT8 `pedestrian_detect` model (ESP-DL), plays the alert sound itself
when a pedestrian stays in view for `dwell_s`, and reports each alert to the master
as `{id}/event` with a snapshot. Frames go to the master only in stream mode
(`python -m master.cli start <id>`).
Design: `docs/superpowers/specs/2026-10-11-on-device-inference-design.md`
(original: `2026-09-29-pedestrian-alert-design.md`).

Board: Freenove ESP32-S3-WROOM CAM (Wi-Fi). Network and pins are behind
`main/net.h` and `main/board.h`; LTE (Waveshare ESP32-S3-SIM7670G-4G) is added
later as `net_lte.c` + `boards/waveshare_s3_4g.h`.

## Host tests (no ESP-IDF needed)

```sh
sh test/host/run.sh                       # components/core unit tests
python -m pytest tools/test_wav2raw.py    # clip converter
```

## Compile and flash the firmware

The firmware has never been compiled on the development PC (no ESP-IDF there).
The first `idf.py build` on your ESP-IDF machine is its first real compile; use
the bring-up checklist below to verify it.

### 1. Install ESP-IDF (once per machine)

Supported: **ESP-IDF v5.3 to v5.5** (ESP-DL needs v5.3 or later; developed on v5.5). ESP-IDF 6.x is not
supported yet (see Troubleshooting).

- **Windows:** install with the ESP-IDF Windows Installer (Espressif's "ESP-IDF
  Tools Installer"), choosing v5.5. It adds an **"ESP-IDF PowerShell"** (and
  "ESP-IDF CMD") shortcut; run every `idf.py` command below from that shortcut.
- **Linux / macOS:**
  ```sh
  mkdir -p ~/esp && cd ~/esp
  git clone -b v5.5 --recursive https://github.com/espressif/esp-idf.git
  cd esp-idf && ./install.sh esp32s3
  . ./export.sh            # run this in every new terminal
  ```

Check: `idf.py --version` prints `ESP-IDF v5.x`.

### 2. Get the code

```sh
git clone git@github.com:Suikyoo/pedestrian-classification.git
cd pedestrian-classification/firmware
```

All commands below run inside `firmware/`.

### 3. Select the chip

```sh
idf.py set-target esp32s3
```

This creates `sdkconfig` from `sdkconfig.defaults` (PSRAM, flash size, partition
table, TLS bundle, watchdog). `sdkconfig` is machine-local and git-ignored.
Running `set-target` again deletes `sdkconfig` and starts from the defaults.

Flash size: the defaults assume a Freenove **N16R8** module (16 MB flash, 8 MB
PSRAM; the module marking is printed on its metal shield). For **N8R8**, change
`CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y` to `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y` in
`sdkconfig.defaults` before `set-target`, or set it in menuconfig under
*Serial flasher config → Flash size*.

### 4. Configure the build

```sh
idf.py menuconfig
```

Open **Pedestrian Edge** and set:

| Option | Value |
|---|---|
| Board | Freenove ESP32-S3-WROOM CAM (only choice for now) |
| Network backend | Wi-Fi (only choice for now) |
| Secret salt for the Setup Network password | change it for production builds and keep it private (see "Setting up a device") |
| MQTT broker URI | the default shown in the setup page; see "MQTT URI choices" below |
| MQTT username / MQTT password | leave empty unless broker auth is enabled |
| Firmware version | reported in `{id}/status`; change when you release |
| Development seed: Wi-Fi SSID / password | leave **empty** for production builds (see below) |

Save with `S`, quit with `Q`. Settings live in `sdkconfig`.

The Wi-Fi network is no longer baked into the firmware: the Installer enters it from a phone
(next section). For bench work you can seed a network at build time. The seed is used only
when no valid credentials are stored on the device, so a device that was set up through the
phone keeps its own network. Put it in a git-ignored file, for example `sdkconfig.local`:

```
CONFIG_WIFI_SSID="my-network"
CONFIG_WIFI_PASSWORD="my-password"
CONFIG_MQTT_URI="ws://192.168.1.20:9001/mqtt"
```

and build with both default files (delete `sdkconfig` first so they apply):

```sh
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.local" set-target esp32s3
```

A device built with a seed never enters Provisioning Mode on first boot, and "Forget saved
network" falls back to the seed after the restart. Leave the seed empty for anything you ship.

### 5. Build

```sh
idf.py build
```

The first build needs internet access once: the component manager downloads
`espressif/esp32-camera`, `espressif/esp-dl`, and `espressif/pedestrian_detect`
(declared in `main/idf_component.yml`) into `managed_components/`.
A successful build ends with
`Project build complete` and the image `build/pedestrian_edge.bin`. The build
prints the image size and the free space left in the 4 MB factory partition.

### 6. Flash and watch the log

Connect the board by USB, then find its serial port:

- Windows: Device Manager → *Ports (COM & LPT)*, e.g. `COM5`
- Linux: `ls /dev/ttyACM* /dev/ttyUSB*`; macOS: `ls /dev/cu.usb*`

```sh
idf.py -p COM5 flash monitor
```

Exit the monitor with `Ctrl+]`. If flashing cannot connect, hold **BOOT**, tap
**RST**, release **BOOT**, and run the command again.

A device with no stored network (and a build with no seed) starts in Provisioning Mode
instead: the log shows `provision: Provisioning Mode: join Wi-Fi "PedAlert-XXXX"` and the
device MAC. Set it up as described in "Setting up a device", then the log should show, in
order: `config_store`, `audio: ready: 19200-byte clip on
GPIO 14`, `net_wifi: got ip ...`, `mqtt_link: connected`, and
`main: running as <id>`. `<id>` is the device ID used by the server, the CLI and
the dashboard.

`idf.py flash` also writes the pedestrian model into the `pedestrian_det`
partition. The log then shows `detect: model loaded in ... ms`, and every 30th
frame `detect: 640x480: decode .. ms, inference .. ms, score ..`. `app-flash`
skips the model; a board flashed only that way logs
`pedestrian_det partition is empty` and reports `detect_ok: false`.

To try another model without rebuilding:
`parttool.py write_partition --partition-name pedestrian_det --input <model>.espdl`.

### Rebuilding after changes

| Change | Command |
|---|---|
| C code, Kconfig values, alert clip | `idf.py build flash` (or `idf.py -p COM5 flash monitor`) |
| `sdkconfig.defaults` | delete `sdkconfig` (or `idf.py set-target esp32s3`), then build |
| Something behaves stale | `idf.py fullclean`, then build |

### MQTT URI choices

- Through Cloudflare Tunnel: `wss://pedestrian-detection.suikyoo.xyz:443/mqtt` (the default)
- Bench, straight to the PC's Mosquitto websockets listener: `ws://<pc-ip>:9001/mqtt`
- Bench, plain MQTT: `mqtt://<pc-ip>:1883`

For the two bench URIs, the PC's Mosquitto listener must bind to the LAN address
(the shipped `server/deploy/mosquitto.conf` binds to 127.0.0.1 only), and the
Windows firewall must allow the port.

### Troubleshooting the first build

These are the spots the code review could not confirm without a compiler:

| Symptom | Fix |
|---|---|
| `Failed to resolve component 'json'` | You are on ESP-IDF 6.x, where cJSON moved out of IDF. Use v5.x, or replace `json` with the managed component `espressif/cjson` in `components/core/CMakeLists.txt` and add it to a `components/core/idf_component.yml`. |
| `esp_camera.h: No such file` | The component manager did not run or had no internet. Run `idf.py reconfigure` with internet access. |
| Boot aborts in `audio_init` at `ledc_timer_config` (clock conflict) | The camera's XCLK timer and the audio PWM timer chose different LEDC clock sources. In `main/audio.c`, set `.clk_cfg` to the same source the camera uses (try `LEDC_USE_APB_CLK`). |
| `PSRAM ID read error` / boot loop at start | The module has no octal PSRAM or a different size. Check the module marking (N8R8 / N16R8) and the PSRAM mode in menuconfig (*Component config → ESP PSRAM*). |
| `Detected size(8192k) smaller than the size in the binary image header(16384k)` (or the reverse) | Flash size in `sdkconfig.defaults` does not match the module; see step 3. |
| `Camera init failed` | Reseat the camera ribbon (contacts facing the board) and power-cycle. The firmware retries and reboots after 5 failed captures. |
| Wi-Fi never connects | The saved password is wrong or the network is 5 GHz only. Hold BOOT for 5 s (device running, not at reset) and enter it again. |
| Setup Network does not appear | The device has a saved network (or the build has a development seed), so it started in normal mode. Hold BOOT for 5 s while it runs. |
| Phone joins the Setup Network but no page opens | Browse to `http://192.168.4.1/`. Turn off mobile data / VPN on the phone; some phones prefer cellular for "no internet" networks. |
| Setup page rejects the broker address | It must start with `mqtt://`, `mqtts://`, `ws://` or `wss://` and name a host. |
| `Failed to resolve component 'espressif/pedestrian_detect'` | Run `idf.py add-dependency "espressif/pedestrian_detect"` with internet access, then build. |
| `pedestrian_det partition is empty` at boot | The model was not flashed. Run `idf.py flash` (not `app-flash`). |
| `detect: ... inference` well above 250 ms | Check that `sdkconfig` has `CONFIG_COMPILER_OPTIMIZATION_PERF=y` and 64 KB data cache; delete `sdkconfig` and rebuild if it came from older defaults. |
| `detect_ok:false` or slow detection after choosing `frame_size` above VGA | Detection decodes the full frame into PSRAM (SXGA/UXGA need 4-6 MB and take much longer). Keep `frame_size` at VGA or below while alerts matter. |
| Watchdog reboots during large frame uploads | Lower `frame_size` or raise `jpeg_quality` with `python -m master.cli config <id> ...`. |

## Setting up a device (Wi-Fi and broker)

A device with no saved network starts in **Provisioning Mode**: it broadcasts a private Wi-Fi network (the
**Setup Network**) and serves a setup page. Camera, detection and MQTT do not run, and the megaphone relay
stays off. Terms are defined in `GLOSSARY.md`; the design is in
`docs/superpowers/specs/2026-12-19-device-provisioning-design.md`.

**Label.** The Setup Network is named `PedAlert-<last 4 hex digits of the MAC>`. Its password is derived from the
MAC and the build's secret salt (`CONFIG_SETUP_AP_SALT`), so print it on the device's label when you flash it:

```sh
python tools/setup_password.py aa:bb:cc:dd:ee:ff --salt "<the salt of the flashed build>"
```

The MAC is printed in the boot log of Provisioning Mode (`device MAC ...`). Without `--salt` the script uses the
development default, which matches a build that did not change the salt.

**Installer steps.**

1. Power the device. Within a few seconds join `PedAlert-XXXX` from a phone with the label password.
2. The setup page opens by itself (otherwise browse to `http://192.168.4.1/`).
3. Pick the Wi-Fi network from the list (or *Hidden network...*), enter its password and the broker address, and
   press **Connect and save**. 2.4 GHz networks only.
4. The device tests the connection first and saves only if it works; a wrong password is reported and nothing is
   saved. On success the device restarts into normal mode. During the test the phone may briefly drop off the
   Setup Network (the radio moves to the target network's channel); the page keeps waiting and picks up again.

With no activity for 10 minutes the device restarts: back to normal mode if a network is saved, otherwise back to
Provisioning Mode.

**Changing the network later.** While the device is running, hold the **BOOT** button for 5 seconds. The LED
blinks fast yellow while you hold, then the device restarts into Provisioning Mode (slow blue pulse). The page
shows the saved network name but never its password; saving replaces everything, and doing nothing keeps the
old network. Holding BOOT while *powering on or resetting* does not do this: it puts the ESP32-S3 into USB
download mode.

**Moving a device to another site.** In the setup page press **Forget saved network**. The device restarts and
waits for a new network.

## Alert sound

```sh
python tools/wav2raw.py my_sound.wav main/assets/alert.raw   # any 8/16-bit WAV
python tools/wav2raw.py --demo main/assets/alert.raw         # built-in chime
```

The clip is embedded in the firmware (16 KB per second). Rebuild after changing it.

Wiring: GPIO 14 → 1 kΩ → (15 nF to GND) → 10 kΩ → (1.5 nF to GND) → PAM8403 L-in.
Common ground. Set the level with the module's volume knob.

## Bring-up checklist

Run in order; each step depends on the previous one.

1. `idf.py build` succeeds with no warnings in `main/` or `components/core/`.
2. Boot log shows `config_store: ...`, `audio: ready: 19200-byte clip on GPIO 14`,
   `detect: model loaded in ... ms`, no camera error.
3. First boot of a build with an empty seed: log shows `no network credentials` and
   `provision: Provisioning Mode`; the Setup Network `PedAlert-XXXX` appears and a phone can join it with the label
   password (`tools/setup_password.py`). The setup page opens by itself.
   - A wrong Wi-Fi password is reported ("Wrong password for this network") and nothing is saved (reload the page:
     the saved network is still empty).
   - A correct one is saved, the device restarts, and `net_wifi: got ip ...` follows within 10 s.
   - Leave a freshly provisioned-blank device alone for 10 minutes: it restarts and the Setup Network comes back.
   - Normal mode: hold BOOT for 5 s: the LED blinks fast yellow, the device restarts into Provisioning Mode, the saved
     network name is shown without its password. Release early (under 5 s): nothing happens. Wait 10 minutes without
     saving: it restarts into normal mode on the old network.
   - **Forget saved network** restarts the device into Provisioning Mode.
   Then, in normal mode, `net_wifi: got ip ...` within 10 s; unplug the AP → `disconnected, retry in 5000 ms`, then 10000, 30000.
4. `mqtt_link: connected` and `main: running as <id>`. On the PC:
   `mosquitto_sub -t '<id>/#' -v` shows `<id>/online 1` and `<id>/status {...}` with
   `"detect_ok":true` and the detection settings.
5. Timing: the `detect:` log line shows decode + inference ≤ 250 ms at VGA.
6. Empty scene, streaming off (the default): `mosquitto_sub -t '<id>/#' -v` shows
   only `status` every 60 s. No `image`, no `event`.
7. Stand in view for `dwell_s` (default 5 s): the chime plays, the log shows
   `stream: ALERT ...` then `event: event sent`, and the dashboard lists a warning
   with a snapshot. Walk through quickly: no chime.
8. Network off (unplug the AP), stand in view: the chime still plays. Plug the AP
   back in: the warning appears on the dashboard after reconnect.
9. `python -m master.cli start <id>` → frames arrive; the dashboard shows YOLO and
   device scores side by side. `stop <id>` → frames stop; reboot → still stopped.
10. `python -m master.cli config <id> threshold=0.5 dwell_s=3` → the device logs the
    new config and its next status shows them. `threshold=1.5` is rejected by the CLI.
11. `python -m master.cli alert <id>` → chime plays once; `--repeat 3` → three times.
12. `python -m master.cli status <id>` → new status message; `reboot <id>` → device restarts and reconnects.
13. Power off the device → `<id>/online 0` within about 45 s (keepalive 30 s × 1.5).
