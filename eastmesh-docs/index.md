# Farscape Firmware Docs

Farscape Firmware is MeshCore companion firmware with a chat page built in. The radio joins your home Wi-Fi, or opens its own setup network when it can't, and any phone or computer on that network can read and send messages from a browser. It's part of the [Farscape](https://github.com/eastmesh/farscape) project.

![The Farscape web companion's chat page](./_assets/companion_web_chat_dark.png)

## Start here

- **Set up and use the web companion:** [Farscape Web Companion](./companion-web.md)
- **Build and flash it:** [Build Locally With uv](./local-builds.md#farscape-web-companion)
- **Look up a command:** [CLI Reference](./custom-cli.md#farscape-web-companion-commands)

Web companion builds:

| Board | Build | Message history on the device |
| --- | --- | --- |
| Heltec V4 | `heltec_v4_companion_radio_web` | 2,000 messages |
| Heltec V3 | `Heltec_v3_companion_radio_web` | 160 messages (no PSRAM) |

There are no prebuilt releases yet: build the firmware from source and flash it over USB. Later updates can be installed from the page.

## Also in this repository

This firmware started from [MeshCore-EastMesh](https://github.com/xJARiD/MeshCore-EastMesh), and that project's repeater and room server builds are still here. Their guides are kept as they were in MeshCore-EastMesh:

- [Compare Boards](./boards.md)
- [Observer](./observer.md): Wi-Fi repeaters that publish to MQTT
- [Observer MQTT Bridge](./observer-mqtt-bridge.md): linking meshes through an MQTT broker you run
- [Room Server](./room-server.md): room servers whose posts sync through MQTT
- [Use the Repeater Web Panel](./web-panel.md) and [Use the Repeater Web API](./api.md)
- [Migration From xJARiD/MeshCore](./migration.md)
- [Download and Flash Releases](./releases.md)

This repository doesn't publish releases of those builds. The release and flasher links in those guides lead to MeshCore-EastMesh's releases and the [EastMesh Flasher](https://flasher.eastmesh.au), or you can build them here. Observer builds feed EastMesh's network telemetry and are meant for Eastern Australia repeaters only.

!!! note "ESP-NOW bridges and MQTT bridges do different jobs"

    The ESP-NOW bridge builds link two nearby repeaters that use different MeshCore radio configs, for example one on `Australia (Narrow)` and another on `Australia (Mid)`. They are not MQTT-over-WAN, VPN, or internet tunnels.

    The MQTT bridge builds (`*_repeater_observer_mqtt_bridge` and `*_room_server_mqtt_bridge`) relay encrypted mesh packets through an MQTT broker you run, so the bridged nodes can be on the same LAN or far apart.

## Current scope

These docs cover what this repository adds to MeshCore. For general MeshCore behaviour, radio operation and upstream firmware concepts, see [meshcore-dev/MeshCore](https://github.com/meshcore-dev/MeshCore).

## Australian regional references

These references are community-maintained rather than official project documentation, but they are useful for Australian regional setup notes, local conventions and area-specific MeshCore references.

### ACT / NSW / QLD / SA / TAS / VIC

- [wiki.eastmesh.au](https://wiki.eastmesh.au/)
- [wiki.meshcoreaus.org](https://wiki.meshcoreaus.org/)

### Sydney

- [nswmesh.au](https://nswmesh.au/)
- [github.com/nswmesh](https://github.com/nswmesh/)

### Brisbane

- [wiki.mbug.com.au/en/Meshcore/Settings](https://wiki.mbug.com.au/en/Meshcore/Settings)
