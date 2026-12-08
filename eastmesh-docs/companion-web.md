# Farscape Web Companion

The `*_companion_radio_web` builds are MeshCore companion radios with a chat page built in. The radio joins your Wi-Fi, or opens its own setup network when it can't, and any browser on that network can open it to read and send messages. No app or computer needs to stay connected.

Builds:

| Board | Build | Message history on the device |
| --- | --- | --- |
| Heltec V4 | `heltec_v4_companion_radio_web` | 2,000 messages |
| Heltec V3 | `Heltec_v3_companion_radio_web` | 160 messages (no PSRAM) |

Each browser also keeps its own copy of the last 1,500 messages it has seen, so history stays visible in that browser after the device restarts.

![The chat page in dark mode: conversations on the left, a channel's messages and the composer on the right](./_assets/companion_web_chat_dark.png)

*Screenshots on this page come from the page's test server, with made-up names and messages.*

## Get the firmware

There are no prebuilt releases yet. Build and flash it over USB with [uv](https://docs.astral.sh/uv/getting-started/installation/), from the repository folder:

```bash
uv sync
uv run pio run -e heltec_v4_companion_radio_web -t upload
```

Use `Heltec_v3_companion_radio_web` for a Heltec V3, and add `--upload-port <port>` if more than one serial device is connected. The first build downloads the ESP32 toolchain, which takes a few minutes. See [Build Locally With uv](./local-builds.md#farscape-web-companion) for more.

Once the device runs this firmware, install later builds from **Settings → Firmware** with `.pio/build/<build>/firmware.bin`.

## First setup

1. Flash the build and power the radio.
2. With no Wi-Fi saved, it opens an open network called **Farscape-XXXX** (`XXXX` is the start of its public key). Join it.
3. Open `http://192.168.4.1/`.
4. Sign in with the password **password**.
5. In **Settings → Wi-Fi**, enter your network name and password and press **Save and connect**. The device moves to your network and the setup network closes.
6. Find the device's new address from your router, or open `http://meshcore_<name>.local/` where your system supports `.local` names. `<name>` is the device name with anything other than letters, digits, `-` and `_` removed.
7. Change the web password in **Settings → Web password**. The page reminds you until you do.

If the saved Wi-Fi can't be reached for a minute, the setup network opens again so you can fix it. Turn that off with **Open a setup network when Wi-Fi can't connect** in Settings, or `set setup.ap off` from the CLI.

## Using it

- **Chats** lists channels and conversations, newest first, with unread counts. Pick one to read it and write in the box at the bottom. Enter sends; Shift+Enter starts a new line.
- The box shows how many bytes are left in the message. Longer messages are split between words and the parts are sent five seconds apart.
- Tap a message for **Reply** (starts your message with `@[name]`), **Copy**, and **Send again** for a direct message that failed or wasn't confirmed.
- **＋** adds a channel: type `#name` for a hashtag channel, or a name, a space and the 32-digit hex secret for a private one. **Remove** in a channel's header removes it from the device.
- **Timeline** shows every channel and conversation as a row, with each message placed at the time it was sent, as in Farscape's timeline. Drag sideways (or scroll sideways on a trackpad) to move through time, and set how much time is shown with **Span**, from 1 minute to 24 hours; pinch on a trackpad or Ctrl+scroll zooms too. **Latest** keeps the newest messages in view. Tap a message to see all of it with its time, and tap a row's name (or an empty part of the row) to choose where the box at the bottom sends. Farscape's playback, track colours, hiding, reordering, groups and row heights are left out.
- **Contacts** lists everything the radio knows. **Message** opens a direct conversation with a companion or room server. Room servers need a sign-in from a MeshCore app before they send posts.
- **Settings** has the device name, adverts, Wi-Fi, the web password, firmware updates (use `firmware.bin`, not the merged file) and restart.

![Timeline: a row per conversation against a 12-hour ruler, with an opened message showing its time](./_assets/companion_web_timeline.png)

![Contacts, with each contact's type, route and when it was last heard](./_assets/companion_web_contacts.png)

![Settings: device name, adverts, Wi-Fi and the setup network option](./_assets/companion_web_settings.png)

Direct messages are marked **Not confirmed** when no acknowledgement arrives and **Failed** when they couldn't be sent. A missing acknowledgement doesn't prove the message wasn't received.

The device's clock is set from network time while it's on your Wi-Fi. On the setup network, the page gives it your browser's time instead.

## MeshCore apps

The MeshCore apps can still connect over Wi-Fi on port 5000, as with the `*_companion_radio_wifi` builds. Messages they send and receive also appear in the web page's history. A message is removed from the device's queue once an app collects it, but stays in the web history.

## CLI

These work from the CLI in a MeshCore app and from the serial rescue console. They're also listed in the [CLI Reference](./custom-cli.md#farscape-web-companion-commands).

| Command | What it does |
| --- | --- |
| `set wifi.ssid <name>` / `set wifi.pwd <password>` | Join a network (each change reconnects) |
| `set wifi.clear` | Forget the network |
| `get wifi.status` | Connection, address and signal |
| `wifi.reconnect` | Reconnect now |
| `get setup.ap` / `set setup.ap on\|off` | Setup network state, and whether it may open |
| `get web.status` | Web server state and address |
| `set web.password <password>` | 4 to 32 characters, no spaces |

Wi-Fi settings from an earlier `*_companion_radio_wifi` build are kept.

## Security

- The page uses plain HTTP, not HTTPS. Your Wi-Fi's own encryption (WPA2 or WPA3) protects it from outsiders, but anyone already on the same network can see the web password, the session and messages as they cross it. Use it on a home network you trust, never on public Wi-Fi.
- Anyone on the same network who knows the password can read and send messages and change settings. Change the default password, and don't expose the device to the internet.
- The setup network has no Wi-Fi password, so the Wi-Fi password you enter there can be read by anyone nearby who is watching. It only opens while Wi-Fi isn't working; set Wi-Fi up somewhere private, and change your Wi-Fi password if you think someone was listening.
- The device dropped HTTPS so the memory a TLS session needs can hold message history instead (see the boards table above).
- Browsers signed in at the same time share one session. It ends after 15 minutes with no page open. Changing the password doesn't sign out browsers that are already signed in.

## Working on the page

The page's source is `src/helpers/web/companion/login.html` and `app.html`. After editing them, run:

```bash
python3 eastmesh-tools/build-companion-panel.py
```

to regenerate `src/helpers/web/CompanionPanelHtml.h`, and commit both. To try the page without a device, run `python3 eastmesh-tools/companion-panel-mock.py` and open `http://127.0.0.1:8080/` (password `password`). The mock answers the same requests as the firmware, with made-up contacts and traffic.

The page avoids features missing from Safari 15 (iOS 15), such as `<dialog>`, `color-mix()` and `dvh` units, and falls back where `requestSubmit()` is missing.
