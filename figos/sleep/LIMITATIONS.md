# Sleep: technical limits and verification

## Confirmed by the pinned API

The app is built against figOS commit `cfa8cd73f13d7a3e60902712d712f9d59cc51373`.
The pinned [`figos_app.h`](../../.sdk/figos/tools/wasm/figos_app.h) defines the sleep result as a valid flag, UTC
start/end times, and up to 50 `(kind, seconds)` pairs. The same header says the kind values are `0...3` and their
meanings are not named. I checked the header against the available `origin/main`; it has no newer sleep fields.

- **Sleep score — not implemented.** The sleep result has no score, rating, or score components. The app does not
  invent a score from interval duration or stage totals.
- **Named stages — partially implemented.** The app aggregates and displays the actual seconds grouped by raw IDs
  (`Stage 0` through `Stage 3`). The API and [`figOS app guide`](../../.sdk/figos/AGENTS.md) do not define which ID
  means Deep, Light, REM, or Awake, so the app does not assign those labels.
- **Awakening count and times — not implementable from this result.** It contains category durations, not event
  timestamps or an awakening count. The category meanings are also unspecified. The watch may keep more internal
  information, but it is not exposed by this app ABI.
- **History — partial by design.** The app stores up to 32 start/end intervals locally. The API returns the last
  night, not an archive; earlier nights cannot be backfilled, and the app does not persist the stage pairs.
- **Sync path.** Sleep reads the on-watch `fig_health_sleep` record from figOS Health. It does not fetch sleep data
  from FMC Companion or communicate directly with Nothing X; use Nothing X for the watch's normal synchronization.
  The pinned [health notes](../../.sdk/figos/docs/wp2-health.md) describe the firmware record but say the hardware
  findings have not been checked on a watch, so the Nothing X-to-Health-service path still needs physical verification.
- **Notification — call implemented, delivery unverified.** The pinned ABI exposes `fig_notify`; Sleep calls it after
  a newly discovered interval has been saved. The header marks this import as requiring figOS of 2026-12-22 or later;
  older firmware refuses apps using it. Whether a background wake and notification are delivered as expected must
  still be checked on the actual watch.
- **Time zone — optional FMC Companion feature.** FMC supplies only the time-zone rules used to render UTC records as
  local dates and times; it is not part of sleep-data synchronization. Without those rules, durations and stage totals
  remain available but local dates and times do not.

Health records require figOS and the user's Health permission. The [figOS health notes](../../.sdk/figos/docs/wp2-health.md)
describe the CMF Watch Pro 2 firmware data source, but explicitly say the hardware findings have not been checked on a
watch. No physical-watch behavior is claimed as tested here.

## Simulator verification

The pinned [figOS known-issues list](../../.sdk/figos/docs/known-issues.md) says installed WebAssembly apps do not run
in the Windows simulator. The Sleep scenario was run in WSL2 with the host's `os_test_main.c` fixture. It exercised
Home, History, Stages, swipe-back navigation, saved history, and denied Health permission. The first run exposed the
Stages subtitle extending 10 px beyond its row; shortening it to “Generic stage IDs” fixed the layout check.

On the rerun, all scenario text assertions passed, layout passed for all 11 checked screens, colour passed, and the
host reported no firmware errors or stale pixels. The simulator still exits with a failed overall check because its
stack checker reports the figOS OS task named `beat` at 6,312 bytes against its 6,144-byte host allowance (3,072-byte
task stack scaled by 2). The task is created for figOS's heartbeat in
[`os.c`](../../.sdk/figos/components/figos/sys/os.c); it is not the app's `main` task. This remains a simulator/OS
stack-check warning; the scenario's UI and interaction assertions passed, but the run is not fully green.

An earlier interactive WSL2 run with Health permission enabled and no sleep record showed the empty state; no device
data was fabricated. The focused host test now also checks that this state directs the user to sync the watch in
Nothing X. Navigating to empty History in the earlier run produced a separate host layout warning:
`layout-list-end`, scale 0.98, 0 px past the glass, on the header row. This empty-history layout warning is unresolved.

The app's runtime launcher artwork is generated as `sleep.icon` from the approved `icon.svg` with
[`gen-app-icons.py`](../../.sdk/figos/tools/gen-app-icons.py), then embedded through `FIG_ICON`. The store PNG and
the runtime artwork are separate outputs. The interactive launcher capture confirmed the custom crescent-and-stars
artwork; the fixture-driven demo displays an 8 h interval and raw stage totals. These values are simulator fixtures,
not watch data.

The latest scenario run captured overview, history, raw stages, and denied-permission state in
`target/figos/sleep-sim-nothing-x/`. Compared with the approved `shots/`, the app preserves the
black figOS screen, centered text, and stock pill/list interactions. The score, named stages, and awakenings shown in
some approved references cannot be reproduced from the pinned sleep API and are intentionally absent. The approved
images remain design references, not store screenshots.

### Local test steps (WSL2)

From the repository root, build and run the focused checks:

```bash
export PATH="$PWD/target/figos-tool-cache/tools/uv-x86_64-unknown-linux-gnu:$PATH"
python3 scripts/store build sleep
python3 scripts/store check sleep
cc -std=c11 -Wall -Werror -fsanitize=address,undefined \
  -I .sdk/figos/tools/wasm figos/sleep/test.c -o target/figos/sleep-test
target/figos/sleep-test
```

Run the simulator scenario with figOS's host fixture:

```bash
MAIN_SRC="$PWD/.sdk/figos/tools/host/src/os_test_main.c" \
  python3 .sdk/figos/bin/figos sim - "$PWD/figos/sleep/test.scn" \
--profile cmf-watch-pro-2 --no-video --out "$PWD/target/figos/sleep-sim-nothing-x"
```

The scenario command may exit nonzero for the `beat` stack warning above even when the app assertions and screen
checks pass. Inspect `target/figos/sleep-sim-nothing-x/contact.png` and the individual `overview.png`, `history.png`,
`stages.png`, and `denied.png` captures in that folder. The scripted scenario does not include the no-record state;
the focused C test checks its Nothing X instruction. Windows-native simulator execution of this installed WASM app
remains unsupported.

## Still to verify

- On a CMF Watch Pro 2 running figOS: Health permission, actual sleep-record/stage values, stage navigation, persisted
  interval history, local notification behavior while the app is not foregrounded, and FMC Companion time-zone sync.
- Capture and compare the no-record empty state in a simulator scenario; the current scenario covers the saved
  interval, history, stages, and denied-permission states.
