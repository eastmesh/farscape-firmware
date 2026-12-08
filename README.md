# Farscape Firmware

MeshCore companion firmware with a chat page built in, for the [Farscape](https://github.com/eastmesh/farscape) project. The radio joins your home Wi-Fi, or opens its own setup network when it can't, and any phone or computer on that network can open it in a browser to read and send messages. No app or always-on computer is needed.

![The Farscape web companion's chat page in dark mode, showing a channel with sender-coloured messages and the composer](./eastmesh-docs/_assets/companion_web_chat_dark.png)

## What it does

- **Wi-Fi with a setup fallback.** With no Wi-Fi saved, or when it can't connect for a minute, the radio opens an open network called `Farscape-XXXX`. Join it, open `http://192.168.4.1/`, and enter your Wi-Fi details.
- **Chat in the browser.** Channels and direct messages with unread counts and sender colours. Long messages are split between words and sent five seconds apart. Tap a message to reply, copy it or send it again.
- **Timeline.** Every conversation as a row against a time ruler, as in Farscape: drag or scroll to move through time, set the span from 1 minute to 24 hours, tap a row to write to it. Farscape's playback, colours, groups and row controls are left out.
- **Contacts, channels and settings.** Search the radio's contacts, add `#hashtag` or private channels, change the device name and web password, send adverts, and install firmware updates from the page.
- **Shared history.** The device keeps recent messages (2,000 on boards with PSRAM, 160 without), including ones sent and received through MeshCore apps. Each browser also keeps its own copy of the last 1,500.
- **MeshCore apps still work.** They connect over Wi-Fi on port 5000, as with MeshCore's own Wi-Fi companion firmware.

The full guide is [Farscape Web Companion](./eastmesh-docs/companion-web.md).

## Screenshots

These screenshots come from the page's test server (`eastmesh-tools/companion-panel-mock.py`), with made-up names and messages.

### Chat

The page follows the system's light or dark setting.

![Chat in light mode: the conversation list with unread counts beside a channel's messages](./eastmesh-docs/_assets/companion_web_chat_light.png)

### Timeline

![Timeline: a row per conversation against a 12-hour ruler, with an opened message showing its time](./eastmesh-docs/_assets/companion_web_timeline.png)

### Phone

<p>
  <img src="./eastmesh-docs/_assets/companion_web_phone_list.png" alt="Conversation list on a phone" width="300">
  <img src="./eastmesh-docs/_assets/companion_web_phone_chat.png" alt="A channel on a phone, with Reply and Copy shown under a tapped message" width="300">
</p>

### Contacts

![Contacts list with type filter, route and when each was last heard](./eastmesh-docs/_assets/companion_web_contacts.png)

### Settings

![Settings: device name, adverts, Wi-Fi and the setup network option](./eastmesh-docs/_assets/companion_web_settings.png)

## Supported boards

| Board | Build | Message history on the device |
| --- | --- | --- |
| Heltec V4 | `heltec_v4_companion_radio_web` | 2,000 messages |
| Heltec V3 | `Heltec_v3_companion_radio_web` | 160 messages (no PSRAM) |

Heltec V4 is the better choice: it has PSRAM and 16 MB of flash. Other ESP32-S3 boards can be added by copying one of these builds into the board's `platformio.ini`.

## Get the firmware

There are no prebuilt releases yet, so build it yourself:

1. Install [uv](https://docs.astral.sh/uv/getting-started/installation/).
2. From this folder, run `uv sync`.
3. Connect the board over USB and run:

   ```bash
   uv run pio run -e heltec_v4_companion_radio_web -t upload
   ```

   Add `--upload-port <port>` if more than one serial device is connected.

The first build downloads the ESP32 toolchain, which takes a few minutes. Once the device runs this firmware, later updates can be installed from **Settings → Firmware** in the page, using `.pio/build/<build>/firmware.bin`.

See [Build Locally With uv](./eastmesh-docs/local-builds.md) for more commands.

## Working on the page

The page's source is plain HTML in [`src/helpers/web/companion/`](./src/helpers/web/companion). After editing it, regenerate the header the firmware embeds:

```bash
python3 eastmesh-tools/build-companion-panel.py
```

To try the page without a device, run `python3 eastmesh-tools/companion-panel-mock.py` and open `http://127.0.0.1:8080/` (password `password`). It answers the same requests as the firmware, with made-up contacts and traffic.

The firmware side is in:

- [`examples/companion_radio/FarscapeWeb.cpp`](./examples/companion_radio/FarscapeWeb.cpp): Wi-Fi, the web server, message history, and handing web requests to the main loop
- [`examples/companion_radio/MyMeshWeb.cpp`](./examples/companion_radio/MyMeshWeb.cpp): the `/api/farscape` JSON API
- [`src/helpers/web/WebPanelServer.cpp`](./src/helpers/web/WebPanelServer.cpp): the web server (plain HTTP for the companion), shared with the inherited repeater and room server panels

## Also in this repository

This firmware started from [MeshCore-EastMesh](https://github.com/xJARiD/MeshCore-EastMesh), and that project's builds are still here and still compile:

- `*_repeater_observer`: Wi-Fi repeaters that publish to MQTT, with a local web panel
- `*_repeater_bridge_espnow` and `*_repeater_observer_espnow`: ESP-NOW bridges between nearby repeaters
- `*_repeater_observer_mqtt_bridge` and `*_room_server_mqtt_bridge`: mesh bridges and synced room servers through an MQTT broker you run

Their guides are in [`eastmesh-docs/`](./eastmesh-docs), kept as they were in MeshCore-EastMesh. Their release workflows are parked in [`.github/upstream-workflows/`](./.github/upstream-workflows) and don't run here, so for prebuilt copies of those builds use [MeshCore-EastMesh's releases](https://github.com/xJARiD/MeshCore-EastMesh/releases). Observer builds feed EastMesh's network telemetry and are meant for Eastern Australia repeaters only.

Upstream MeshCore's own documentation is in [`docs/`](./docs).

## Security

The web page has a password but is meant for your own network. It uses plain HTTP (dropping HTTPS freed the memory for a larger message history), so anyone on that network can see the password and messages as they cross it, and Wi-Fi details typed on the open setup network can be overheard. Anyone on that network who knows the password can read and send messages and change settings. Change the default password `password` after first setup, and don't expose the device to the internet. See [Security](./eastmesh-docs/companion-web.md#security) in the guide, and [SECURITY.md](./SECURITY.md) to report a vulnerability.

## Credits and license

Started as a copy of [xJARiD/MeshCore-EastMesh](https://github.com/xJARiD/MeshCore-EastMesh) at commit `6023dce74f72f309c5828ae3ea0314b21269fcaf` (4 December 2026), which is based on [MeshCore](https://github.com/meshcore-dev/MeshCore) by Scott Powell / Ripple Radios and the MeshCore contributors. This repository is maintained separately and is not a GitHub fork of either; their history stays in their repositories. ExpressLRS board support came to MeshCore-EastMesh from [f3sty/MeshCore](https://github.com/f3sty/MeshCore).

MIT licensed. The license and copyright notices are in [license.txt](./license.txt).
