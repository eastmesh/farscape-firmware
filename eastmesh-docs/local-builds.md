# Build Locally With uv

This repo uses `uv` for Python tooling and runs PlatformIO through `uv run`.

This page is for building from source. The Farscape web companion has no prebuilt releases yet, so this is how you get it. For the inherited MeshCore-EastMesh builds, prebuilt copies are on [MeshCore-EastMesh's releases](./releases.md).

## Setup

From the repo root:

```bash
uv sync
```

## Farscape Web Companion

Build and flash over USB:

```bash
uv run pio run -e heltec_v4_companion_radio_web -t upload
uv run pio run -e Heltec_v3_companion_radio_web -t upload
```

Add `--upload-port <port>` when more than one serial device is connected. The first build downloads the ESP32 toolchain, which takes a few minutes.

Build without flashing; the firmware for updating from the page is then `.pio/build/<build>/firmware.bin`:

```bash
uv run pio run -e heltec_v4_companion_radio_web
```

After a full flash erase, flash the merged image at `0x0` instead:

```bash
uv run pio run -e heltec_v4_companion_radio_web -t mergebin
uv run pio pkg exec -p tool-esptoolpy -- esptool.py --chip esp32s3 --port <port> write_flash 0x0 .pio/build/heltec_v4_companion_radio_web/firmware-merged.bin
```

The web page's source is in `src/helpers/web/companion/`. After changing it, regenerate the header the firmware embeds, and commit both:

```bash
python3 eastmesh-tools/build-companion-panel.py
python3 eastmesh-tools/build-companion-panel.py --check   # fails if the header is out of date
```

Try the page without a device, with made-up contacts and traffic, at `http://127.0.0.1:8080/` (password `password`):

```bash
python3 eastmesh-tools/companion-panel-mock.py
```

To add the web companion to another ESP32-S3 board, copy `heltec_v4_companion_radio_web` from `variants/heltec_v4/platformio.ini` into that board's `platformio.ini` and change `extends` and the board-specific flags. Boards with PSRAM keep 2,000 messages and boards without keep 160; set `-D FARSCAPE_HISTORY_SIZE=<n>` to change it.

## Useful Commands

List build targets:

```bash
bash eastmesh-build.sh list
```

Plain PlatformIO build for a single target:

```bash
uv run pio run -e heltec_v4_repeater_observer
uv run pio run -e heltec_v4_repeater_bridge_espnow
uv run pio run -e heltec_v4_repeater_observer_espnow
uv run pio run -e Xiao_S3_WIO_repeater_observer_mqtt_bridge
uv run pio run -e DakeFPV_2_4G_Nano_Pro_repeater_observer_mqtt_bridge
uv run pio run -e unified_esp32c3_lr1121_rx_repeater_observer_mqtt_bridge
uv run pio run -e DakeFPV_2_4G_Nano_Pro_room_server_mqtt_bridge
```

Flash a target:

```bash
uv run pio run -e heltec_v4_repeater_observer -t upload --upload-port /dev/tty.usbmodemXXXX
```

Serial monitor:

```bash
uv run pio device monitor --port /dev/tty.usbmodemXXXX --baud 115200
```

## Release-Style Local Builds

If you want the same version metadata used by the release workflows, export the version variables first.

Observer:

```bash
export FIRMWARE_VERSION=v1.15.0
export EASTMESH_VERSION=v2026.5.1
bash eastmesh-build.sh build-firmware heltec_v4_repeater_observer
```

Repeater ESP-NOW bridge:

```bash
export FIRMWARE_VERSION=v1.15.0
bash eastmesh-build.sh build-firmware heltec_v4_repeater_bridge_espnow
```

Observer ESP-NOW:

```bash
export FIRMWARE_VERSION=v1.15.0
export EASTMESH_VERSION=v2026.5.1
bash eastmesh-build.sh build-firmware heltec_v4_repeater_observer_espnow
```

This produces versioned artifacts in `out/`.

Versioning rule:

- `repeater-bridge-espnow` uses the upstream MeshCore version as `FIRMWARE_VERSION`
- `observer-eastmesh`, `observer-eastmesh-bridge-espnow`, `observer-eastmesh-bridge-mqtt`, and `room-server-eastmesh-bridge-mqtt` use the upstream MeshCore version as `FIRMWARE_VERSION` plus the EastMesh release version as `EASTMESH_VERSION`

## Supported `repeater_observer` Boards

These are the full PlatformIO env names used for local source builds and release artifact naming.

```text
DakeFPV_2_4G_Nano_Pro_repeater_observer
Ebyte_EoRa-S3_Repeater_observer
Generic_E22_sx1262_repeater_observer
Generic_E22_sx1268_repeater_observer
Heltec_E213_repeater_observer
Heltec_E290_repeater_observer
heltec_rc32_repeater_observer
heltec_rc32_without_display_repeater_observer
Heltec_T190_repeater_observer
heltec_tracker_v2_repeater_observer
Heltec_v2_repeater_observer
Heltec_v3_repeater_observer
heltec_v4_expansionkit_repeater_observer
heltec_v4_r8_repeater_observer
heltec_v4_r8_tft_repeater_observer
heltec_v4_repeater_observer
heltec_v4_tft_repeater_observer
Heltec_Wireless_Paper_repeater_observer
Heltec_Wireless_Tracker_repeater_observer
Heltec_WSL3_repeater_observer
LilyGo_T3S3_sx1262_repeater_observer
LilyGo_T3S3_sx1276_repeater_observer
LilyGo_TBeam_1W_repeater_observer
LilyGo_TDeck_repeater_observer
LilyGo_TETH_Elite_sx1262_repeater_observer
LilyGo_Tlora_C6_repeater_observer
LilyGo_TLora_V2_1_1_6_repeater_observer
M5Stack_Unit_C6L_repeater_observer
Meshadventurer_sx1262_repeater_observer
Meshadventurer_sx1268_repeater_observer
Meshimi_repeater_observer
meshnology_w12_repeater_observer
nibble_screen_connect_repeater_observer
RAK_3112_repeater_observer
Station_G2_logging_repeater_observer
Station_G2_repeater_observer
Station_G3_ESP32_logging_repeater_observer
Station_G3_ESP32_repeater_observer
T_Beam_S3_Supreme_SX1262_repeater_observer
Tbeam_SX1262_repeater_observer
Tbeam_SX1276_repeater_observer
ThinkNode_M2_Repeater_observer
ThinkNode_M5_Repeater_observer
ThinkNode_M7_repeater_observer
unified_esp32c3_lr1121_rx_repeater_observer
Waveshare_S3_LR1121_repeater_observer
WHY2025_badge_repeater_observer
Xiao_C6_repeater_observer
Xiao_S3_LoRa2021F33-2G4_repeater_observer
Xiao_S3_repeater_observer
Xiao_S3_WIO_repeater_observer
```

## Supported Bridge Boards

Bridge targets can be listed from the repo root:

```bash
bash eastmesh-build.sh list | grep '_repeater_bridge_espnow'
bash eastmesh-build.sh list | grep '_repeater_observer_espnow'
```

Common examples:

```text
heltec_v4_repeater_bridge_espnow
heltec_v4_repeater_observer_espnow
Station_G2_repeater_bridge_espnow
Station_G2_repeater_observer_espnow
T_Beam_S3_Supreme_SX1262_repeater_bridge_espnow
T_Beam_S3_Supreme_SX1262_repeater_observer_espnow
```

## Supported `room_server_mqtt_bridge` Boards

A `room_server_mqtt_bridge` build is defined for each observer board (except the `Station_G2_logging` variant).

List the available targets:

```bash
bash eastmesh-build.sh list | grep '_room_server_mqtt_bridge'
```

## Supported `repeater_observer_mqtt_bridge` Boards

An `mqtt_bridge` build variant is defined for each observer board.

List the available targets:

```bash
bash eastmesh-build.sh list | grep '_repeater_observer_mqtt_bridge'
```

MQTT bridge firmware relays mesh packets through a peer MQTT broker you run. See the [Observer MQTT Bridge guide](./observer-mqtt-bridge.md) for broker and node setup.
