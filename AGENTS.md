# AGENTS.md

## Purpose

Farscape Firmware: MeshCore companion firmware with a built-in chat page (the Farscape web companion), on top of code copied from MeshCore-EastMesh, which is itself built on upstream MeshCore.

Main area of work:

- the web companion: `*_companion_radio_web` builds, `examples/companion_radio/FarscapeWeb.*` and `MyMeshWeb.cpp`, the page in `src/helpers/web/companion/`, and its `FARSCAPE_*` hooks in `examples/companion_radio/MyMesh.cpp` and `main.cpp`
- docs and tooling for it

Inherited from MeshCore-EastMesh and kept working, but not the focus:

- `*_repeater_observer`, ESP-NOW and MQTT bridge, and `*_room_server_mqtt_bridge` builds
- MQTT uplink, the repeater and room server web panels

**Default:** preserve upstream MeshCore and inherited EastMesh behaviour. Keep companion changes behind `FARSCAPE_WEB` / `FARSCAPE_COMPANION` so other builds, including the stock `*_companion_radio_wifi` builds, are unchanged.

## Principles

- Minimal, targeted changes
- Prefer additive over modifying upstream code
- Avoid unrelated refactors
- Maintain parity with upstream behaviour outside the web companion

## Guardrails

### Upstream and inherited code

- Do not modify unrelated MeshCore logic
- Do not change existing CLI semantics unless explicitly required (the web companion's own `wifi.*` commands replace the companion's only in `FARSCAPE_WEB` builds)
- Do not introduce breaking changes to existing targets
- `src/helpers/web/WebPanelServer.*` is shared with the repeater and room server panels: put companion-only code under `FARSCAPE_COMPANION`, and build one observer and one room server target after changing it

### Web companion

- **Threading:** the web server runs on its own task. Anything touching the mesh, contacts, channels or message history must run on the main loop: go through `FarscapeWeb::submit()` as `/api/farscape` and `/api/command` do.
- **Page source:** edit `src/helpers/web/companion/*.html`, then run `python3 eastmesh-tools/build-companion-panel.py` and commit the regenerated `src/helpers/web/CompanionPanelHtml.h` with it. Never edit the header by hand.
- **API changes:** keep `eastmesh-tools/companion-panel-mock.py` answering the same as `MyMeshWeb.cpp`.
- **Browser support:** the page supports current browsers and Safari 15 (iOS/iPadOS 15). Don't use features missing there (`<dialog>`, `color-mix()`, `dvh`, `:has()`, `Array.prototype.at`, `structuredClone`), or add a fallback that runs only where the feature is missing. Time double taps yourself rather than trusting `click.detail`.
- **Testing the page:** drive it against the mock in a browser, normally and with touch (`hasTouch`) at phone size, and say what you checked and whether a fallback was needed.
- **Memory:** boards without PSRAM (Heltec V3) are tight. Allocate large buffers with `heap_caps_malloc` preferring SPIRAM, as `FarscapeWeb` and `WebPanelServer` do, and keep per-request buffers off the httpd stack.

### Docs (update in the same change when practical)

| Change | File |
| --- | --- |
| Web companion behaviour, page, setup | `eastmesh-docs/companion-web.md` |
| Web companion CLI | `eastmesh-docs/custom-cli.md` (Farscape Web Companion Commands) + `companion-web.md` |
| New web companion board | `README.md`, `eastmesh-docs/index.md`, `companion-web.md`, `local-builds.md`, `boards.md` |
| Page look (worth new screenshots) | `eastmesh-docs/_assets/companion_web_*.png` (see below) |
| Inherited CLI | `eastmesh-docs/custom-cli.md` (reference) + the build's guide |
| Observer behaviour | `eastmesh-docs/observer.md` |
| MQTT bridge behaviour | `eastmesh-docs/observer-mqtt-bridge.md` |
| Room server behaviour, room panel | `eastmesh-docs/room-server.md` |
| Repeater web panel UI/behaviour | `eastmesh-docs/web-panel.md` |
| Building and flashing | `eastmesh-docs/local-builds.md` |

### Screenshots

README and docs screenshots come from the mock, never from a real device: run `python3 eastmesh-tools/companion-panel-mock.py --quiet --seed 7`, sign in, change the password (so the default-password bar is hidden) and capture at a device scale factor of 2. Keep the existing file names.

### Web Panel Gate

If editing `examples/simple_repeater/MyMesh.cpp`, also update `eastmesh-docs/custom-cli.md`.

## Tooling

- Use `uv` + PlatformIO via `uv run`
- Do not assume global `pio`

### Build Policy

Builds are expensive. Avoid unless necessary.

Do NOT build firmware for:

- docs only
- page-only changes (HTML/CSS/JS in `src/helpers/web/companion/`): regenerate the header and test against the mock instead

Build only if:

- C++ or build configuration changed
- firmware behaviour must be verified

### Commands

```bash
uv sync
uv run pio run -e <env>
uv run pio run -e heltec_v4_companion_radio_web -t upload --upload-port <port>
uv run pio device monitor --port <port> --baud 115200
python3 eastmesh-tools/build-companion-panel.py [--check]
python3 eastmesh-tools/companion-panel-mock.py [--port 8080] [--quiet] [--seed N]
uv run --group docs zensical serve
uv run --group docs zensical build
```

List build targets:

```bash
bash eastmesh-build.sh list
```

## Key Files

- `examples/companion_radio/FarscapeWeb.h`, `FarscapeWeb.cpp`: Wi-Fi (`NetworkService`), the web server (`WebService`), message history, main-loop hand-off, web companion CLI
- `examples/companion_radio/MyMeshWeb.cpp`: `/api/farscape` JSON API
- `examples/companion_radio/MyMesh.cpp`, `main.cpp`: `FARSCAPE_WEB` hooks (history, ACKs, CLI, deferred TCP/mDNS start)
- `src/helpers/web/companion/`: page source; `src/helpers/web/CompanionPanelHtml.h` is generated from it
- `src/helpers/web/WebPanelServer.cpp`: web server shared with the inherited panels (plain HTTP in companion builds, HTTPS for the others)
- `variants/heltec_v4/platformio.ini`, `variants/heltec_v3/platformio.ini`: `*_companion_radio_web` builds
- `eastmesh-tools/`: page generator, mock device, heap check script
- `eastmesh-docs/*.md`: docs site (`mkdocs.yml`)
- `eastmesh-build.sh`, `variants/eastmesh/platformio.ini`, `src/helpers/mqtt/MQTTUplink.cpp`: inherited EastMesh builds

## Workflows and Releases

There is no Farscape release flow yet. The workflows inherited from MeshCore-EastMesh are parked in `.github/upstream-workflows/` so they don't run; `.github/workflows/` doesn't exist. Don't move them back or add release tags unless asked. `RELEASE.md` and `release-notes.yml` describe MeshCore-EastMesh's release process and are kept for reference.

## Pulling in Upstream Changes

This repository has no shared git history with MeshCore-EastMesh or MeshCore: it started as a copy of `xJARiD/MeshCore-EastMesh` at `6023dce74f72f309c5828ae3ea0314b21269fcaf`. When asked to bring in upstream fixes:

- compare MeshCore-EastMesh from `6023dce` (or the last commit brought in) to the commit wanted, and apply that diff here on a branch
- resolve conflicts so the web companion keeps working
- say in the commit message which upstream commit the changes come from

Develop on a branch and merge to `main`; there is no `develop` branch.

## Scope Boundaries

Do NOT (unless asked):

- rename builds or change inherited build behaviour
- re-enable the parked workflows or create release tags
- expand the CLI without updating docs
- change upstream CLI semantics outside `FARSCAPE_WEB` builds
- introduce new versioning schemes

## Commit Messages

Use concise, conventional prefixes:

- `feat:` new functionality
- `fix:` bug fixes
- `docs:` documentation changes
- `chore:` maintenance, tooling, non-functional
- `refactor:` code changes without behaviour change

Keep messages short and scoped.

## Decision Rule

If a change isn't clearly for the web companion or explicitly requested, don't modify upstream or inherited code. When uncertain, prefer no change or ask.
