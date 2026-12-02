# waveshare-2+1can-EAP

> Repository: <https://github.com/zeenwee/waveshare-2plus1can-EAP>
> (GitHub does not allow `+` in repository names and silently rewrites it to `-`,
> hence `2plus1can` in the URL; the project name itself is still
> `waveshare-2+1can-EAP`.)

**Two Waveshare ESP32-S3 boards that cover all three CAN buses of a Tesla Model 3/Y (X179).**

A single `ESP32-S3-CAN-2CH` has only two CAN channels, while the X179 exposes three bus pairs
(Party / Body / Chassis). On a regular 3/Y that means **Advanced EAP and torque NAG are physically
mutually exclusive** — one of them can never be used.

This repo adds a second board (`ESP32-S3-RS485-CAN`) to supply the third channel and removes the
either/or:

|  | Board 1 | Board 2 |
|---|---|---|
| Hardware | Waveshare **ESP32-S3-CAN-2CH** | Waveshare **ESP32-S3-RS485-CAN** |
| CAN A | XL2515 over SPI (GPIO 17/21/41/42) | **absent** (no MCP2515 on this board) |
| CAN B | ESP32-S3 built-in TWAI (GPIO 15/16) | ESP32-S3 built-in TWAI (GPIO 15/16) |
| Wired to X179 | 13/14 Chassis + 9/10 Body | 2/3 Party |
| Panel topology | Body + Chassis | Party only |
| Owns | Advanced EAP, TSL9 NAG, 0x331 no-reboot, TLSSC restore, EU Unlock/Summon R79, ISA suppression, ULC 0x3F8, Body Controls, pedal map 0x334, battery preheat | Torque NAG |

**One source tree, two artifacts.** The same code is compiled with either
`-DBOARD_WAVESHARE_S3_CAN_2CH` or `-DBOARD_WAVESHARE_S3_RS485_CAN`; both boards report the same
firmware version.

---

## Screen previews

These are the **actual dashboard pages rendered by this firmware** (generated from the production
dashboard source plus an offline API shim, so they cannot drift from the firmware).

**Board 2 (ESP32-S3-RS485-CAN), first boot** — the dashboard sees that this board has no CAN A,
so it offers exactly one legal topology, "Party CAN only", and hides Model Y L / Model S/X, which
that board cannot run:

![Board 2 first-boot setup](docs/images/preview-dual-party-only-setup.png)

The same board in Chinese:

![Board 2 first-boot setup (Chinese)](docs/images/preview-dual-party-only-setup-zh.png)

**Board 1 (ESP32-S3-CAN-2CH), first boot** — two CAN channels, two topologies to choose from:

![Board 1 first-boot setup](docs/images/preview-dual-body-chassis-setup.png)

**The running console (desktop)** — CAN A absent, CAN B carrying Party:

![Running console](docs/images/preview-dual-dashboard.png)

**Board 2's feature list** — the vehicle card shows only `✓ NAG`; `ADV EAP` and `EU UNLOCK` are struck
through, because board 2 can run neither (no Body CAN, no Chassis CAN):

![Board 2 feature list](docs/images/preview-dual-settings.png)

> To regenerate: `python tools/build_demo_preview.py <out.html> --lang en|zh --step vehicle|topology|turn`,
> then screenshot with a headless browser. The preview driver script only exists in the generated
> HTML and never reaches the firmware.

---

## Why this split

The X179 bus assignment is fixed, but there are only two CAN channels:

- **Advanced EAP** needs Body CAN *and* Chassis CAN
- **Torque NAG** needs Party CAN

With one board you either wire Body+Chassis (no Party → no torque NAG) or Party+Chassis
(no Body → no Advanced EAP). Two boards, each owning a non-overlapping feature set, removes the
choice.

### Topologies are role-driven, not slot-hardcoded

This work replaces hard-coded "physical controller ↔ logical bus" assumptions with a
**topology table + board capability set**:

- `vehicleProfileCanARole()` / `vehicleProfileCanBRole()` in `vehicle_profile.h` are the single
  source of truth for "which wire carries which bus"; every feature gate derives from a role
  comparison
- A fourth topology `VEHICLE_TOPOLOGY_PARTY_ONLY = 4` was added (Party on CAN B, CAN A has no role)
- Each board declares which CAN controllers it owns (`BOARD_CAN_CONTROLLERS`); a topology is only
  selectable when the controllers it needs are a subset of that set — a board without an MCP2515
  **cannot** select a topology that needs CAN A
- The NAG engine is parameterised by **slot** (`nagProcessPartyFrame(rxf, slot)`): board 1 uses
  CAN A (MCP2515), board 2 uses CAN B (TWAI), with identical logic

See [docs/party-only-firmware-spec.md](docs/party-only-firmware-spec.md) and
[docs/dual-board-plan.md](docs/dual-board-plan.md) for the details.

---

## Feature matrix

### Board 2 · Party only (CAN B = Party)

| Feature | State | Why |
|---|---|---|
| Torque NAG (0x370) | ✅ | Party is on CAN B |
| Advanced EAP / Auto Blinker 0x24A | ❌ | no Body CAN and no Chassis CAN |
| TSL9 NAG | ❌ | TSL9 rides Body CAN A 0x39B → board 1 |
| EU Unlock / Summon R79 | ❌ | needs the Chassis bus |
| ISA suppression | ❌ | needs the Chassis bus |
| ULC 0x3F8 no-confirm | ❌ | needs the Chassis bus |
| TLSSC restore / Banned Car | ❌ | needs the Chassis bus |
| Body Controls | ❌ | needs Body CAN |
| Pedal map 0x334 / AP Drive Profile | ❌ | needs Body CAN |
| Battery preheat | ❌ | needs the Vehicle/Body bus |
| 0x331 no-reboot | ❌ | rides Chassis → board 1 |

### Board 1 · Body + Chassis (CAN A = Body, CAN B = Chassis)

| Feature | State |
|---|---|
| Advanced EAP / Auto Blinker 0x24A | ✅ |
| TSL9 NAG (Body CAN A 0x39B) | ✅ |
| 0x331 no-reboot (Chassis CAN B) | ✅ |
| TLSSC restore / Banned Car | ✅ |
| EU Unlock / Summon R79 / ISA suppression / ULC 0x3F8 | ✅ |
| Body Controls / pedal map 0x334 / AP Drive Profile / battery preheat | ✅ |
| Torque NAG | ❌ Party is not on this board → board 2 |

---

## Wiring

### Board 2 (ESP32-S3-RS485-CAN)

- X179 **2/3 (Party)** → the board's CAN terminal H/L
- The CAN path is digitally isolated (π163E31): logic-side ground = `GND`, isolated-side = `SGND`
- The DC input `J2 VIN/GND` sits on the **logic side**, so feeding it vehicle 12 V does not break
  the CAN isolation
- The firmware never touches RS485: GPIO 17/18/21 are unused and SPI is not initialised

### Board 1 (ESP32-S3-CAN-2CH)

- X179 **13/14 (Chassis)** → `CAN_1` (TWAI, GPIO 15/16)
- X179 **9/10 (Body)** → `CAN_2` (XL2515, SPI)

Full pin table: [docs/WIRING_X179.md](docs/WIRING_X179.md).
**Measure with a multimeter before wiring** — the X179 has at least four electrical variants
(20/26-pin, post-SOP10, X177), and copying someone else's pin table can connect the wrong bus.

---

## Download

The firmware package is published as a GitHub release (**pre-release**, not yet validated on a car):

<https://github.com/zeenwee/waveshare-2plus1can-EAP/releases/tag/v3.30.3-ws2ch.12>

| Asset | Contents |
|---|---|
| `T2CAN-3CAN-DualBoard-package.zip` | Full package: `app.bin` + `FULLFLASH` images for both boards in EN and ZH, board 1's bootloader/partitions, flash scripts, partition-table validator, `manifest.json`, `SHA256SUMS.txt`, wiring and feature notes |
| `T2CAN-ws2ch-v3.30.3-ws2ch.12-{en,zh}.app.bin` | board 1 application image (write to `0x10000`) |
| `T2CAN-wsrs485-v3.30.3-ws2ch.12-{en,zh}.app.bin` | board 2 application image (write to `0x10000`) |
| `T2CAN-ws2ch-v3.30.3-ws2ch.12-{en,zh}.factory.bin` | board 1 whole-flash image (write to `0x0`, first flash / recovery) |
| `T2CAN-wsrs485-v3.30.3-ws2ch.12-{en,zh}.factory.bin` | board 2 whole-flash image (write to `0x0`, first flash / recovery) |
| `manifest.json` | sha256, byte size and offset of the 8 firmware images in this release |
| `SHA256SUMS.txt` | hash of every file inside the ZIP |

> `manifest.json` covers the 8 firmware images in the release; `SHA256SUMS.txt` covers every file inside the ZIP.

The repository's [`dist/`](dist/) directory is the firmware archive: `.6`–`.10` are the upstream
single-board historical builds (same names, same bytes as the upstream releases), and the
**dual-board line starts at `.12`**. The `.11` slot belongs to upstream (whose `.11` is a
pre-release), so this repository ships no file under that name — that avoids shipping a
same-named/different-content binary.

> ### ⚠️ Do not upgrade the dual-board firmware with the panel's "Check for updates / Install update"
>
> That button reads the release feed of the **upstream single-board repository**
> `HalfBilt/t2can-waveshare-2ch` — `T2CAN_FW_REPO` in `update_check.h` is hard-coded at compile
> time (guarded by `#ifndef`, so a build flag can override it).
>
> - **Measured**: upstream's current `releases/latest` is `v3.30.3-ws2ch.10`, older than this
>   firmware's `v3.30.3-ws2ch.12`, so nothing is offered today. The daily auto-check
>   (off by default) only queries the feed — it never installs on its own.
> - **Inferred**: once upstream ships a stable `.13` or newer, that button would push a
>   **single-CAN firmware** to a dual-board device, and a single click on "Install update"
>   would install it, losing the PARTY_ONLY topology and the board-capability gating.
>
> Upgrade the dual-board build with the panel's **Upload an Arduino application .bin**, or with the
> `FLASH-*.bat` scripts in the package. To point the updater at this repository, define
> `T2CAN_FW_REPO="zeenwee/waveshare-2plus1can-EAP"` in the build flags.

---

## Flashing

```
flashing\FLASH-WS2CH.bat COM3       # board 1
flashing\FLASH-RS485CAN.bat COM3    # board 2 (reads and gates on the partition table)
```

Both scripts write **only the app0 partition (0x10000)** and leave bootloader / partitions / NVS
untouched, so your vehicle profile, topology and danger-zone switches survive.

> **Read board 2's own partition table before the first flash.**
> `FLASH-RS485CAN.bat` reads `0x8000` back and runs `tools/verify_partition.py` to check that
> `app0` sits at `0x10000` and is ≥ 1.82 MB — it **aborts automatically** if the check fails.
> The RS485-CAN board is a different Waveshare product line and may not share the 2CH layout.

### Panel setup

- **Board 2**: Settings → Wiring → Topology → **Party only**
- **Board 1**: Settings → Wiring → Topology → **Body + Chassis**
- The "single CAN mode" toggle is unavailable on board 2 (it has no CAN A; the API returns 409)
- If board 1 had "single CAN mode" on, turn it **off and reboot** to restore dual CAN — no
  reflash needed

---

## Building

Needs Arduino CLI 1.5+, `esp32:esp32@3.3.12`, `autowp-mcp2515@1.3.1`, Python 3 with zopfli.
See [docs/BUILD.md](docs/BUILD.md).

```powershell
# board 2: single-bus Party
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board rs485can

# board 1: dual CAN
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board ws2ch
```

The script builds the English and Chinese dashboards and publishes the artifacts to `Final-Build/`.
When only one side of the UI changed, `-Language zh-CN` (or `en`) rebuilds just that side;
the artifact file names stay the same:

```powershell
.\Compile-T2CAN-Variants.ps1 -ProjectPath . -Board rs485can -Language zh-CN
```

### Tests

```powershell
python device_read/run_tests.py .
```

The suite has 205 cases. **On a machine without a C++ compiler** every C++ host case fails with
`FileNotFoundError` — that is an environment limit, not a code defect, so regressions must be
judged by **set comparison against the baseline** (this change: baseline 204/46/158 →
205/47/158, zero new failures).

The new `tests/test_party_only_topology_static.py` parses the **real role table** out of
`vehicle_profile.h` and evaluates the truth table on top of it, covering the role table, topology
families, board capability gating, "every Chassis/Body feature is false under PARTY_ONLY", and the
unchanged behaviour of board 1's three legacy topologies.

---

## Repository layout

```
T2CAN-Universal-v3.30.3-LP_YL.ino   main sketch
pin_config.h                        board selection / CAN controller capability set / pins
vehicle_profile.h                   topology role table (single source of truth) + board gating
can_core.h / can_runtime.h          slot-parameterised NAG engine and CAN runtime
vehicle_logic.h / web_api.h         feature gates and the web API
dashboard_source.html               English dashboard source
zh-CN/                              Chinese dashboard source
flashing/                           flashing scripts and partition-table verifier
docs/                               wiring, build, changelog, dual-board plan and spec
tests/                              test suite
tools/                              dashboard build, release helpers
```

---

## Relationship to upstream

This repository is **based on** the following GPL-3.0 projects and adds the dual-board,
topology-driven refactor on top:

- [HalfBilt/t2can-waveshare-2ch](https://github.com/HalfBilt/t2can-waveshare-2ch) — direct origin of this repo (single-board dual-CAN version)
- [06066060606060/t2can-universal-unlock](https://github.com/06066060606060/t2can-universal-unlock) v3.30.3 (commit `7463e08`) — base upstream
- [baicyber/t2can-no-reboot](https://github.com/baicyber/t2can-no-reboot) — 0x331 no-reboot module
- [YemaoLuo/t2can-universal-unlock](https://github.com/YemaoLuo/t2can-universal-unlock) PR #34 — Waveshare pin support
- Hardware: [waveshareteam/ESP32-S3-CAN-2CH](https://github.com/waveshareteam/ESP32-S3-CAN-2CH)

The full upstream single-board documentation is preserved in
[README.upstream.md](README.upstream.md) (also [English](README.upstream.en.md) ·
[Français](README.upstream.fr.md) · [中文](README.upstream.zh-CN.md)).

### Credits & license

- Upstream: [06066060606060/t2can-universal-unlock](https://github.com/06066060606060/t2can-universal-unlock) (GPL-3.0)
- No-reboot: [baicyber/t2can-no-reboot](https://github.com/baicyber/t2can-no-reboot)
- Waveshare support: [YemaoLuo/t2can-universal-unlock](https://github.com/YemaoLuo/t2can-universal-unlock) PR #34
- Hardware: [waveshareteam/ESP32-S3-CAN-2CH](https://github.com/waveshareteam/ESP32-S3-CAN-2CH)

**Distributed under GPL-3.0; upstream `LICENSE.txt` and notices are kept.**
This repository is a derivative work of the upstream GPL-3.0 project and is distributed under the
same license.

---

## Disclaimer and scope

This project is for **CAN protocol research, embedded study and bench validation only** — on a
closed course, a test bench, or your own car. Source, firmware, docs and the installer are provided
**AS IS**, without warranty of any kind.

- **Not for road use.** Never use it on public roads, in traffic, or anywhere a fault could
  endanger people or property, and never on rental, fleet, shared or third-party vehicles.
- **Not a cracking tool.** It exists for interoperability research. It does not provide, condone
  or support bypassing manufacturer security, paid feature licensing, regional restrictions or
  regulation, and no unlocking service is offered.
- **You own the risk.** Driver assistance and vehicle control are safety-critical. Any non-OEM
  firmware that injects CAN frames can leave the car in an unexpected state. You are responsible
  for every frame your installation puts on the bus.
- **Never operate the console while driving.** Not the panel, not the USB logger, not the
  terminal.

The complete upstream disclaimer is in
[README.upstream.md](README.upstream.md#disclaimer-and-scope).

---

## Two questions settled

### Board 2's partition table — measured, identical to board 1's

The partition table inside the official Waveshare factory image `ESP32-S3-RS485-CAN.bin` (a full-flash
image) is byte-identical to the table measured on board 1:

```
otadata @ 0x9000 (0x5000)      app0 @ 0x10000 (3 MB, subtype 16)
nvs     @ 0xE000 (0x2000)      app1 @ 0x310000 (3 MB, subtype 17)
spiffs  @ 0x610000 (0x9E0000)  dump @ 0xFF0000 (0x10000)
```

So board 2 can safely be flashed whole-flash; the release ships a factory image for it. The flash
script's read-back gate stays in place (reads `0x8000`, checks `app0` is at `0x10000` and ≥ 1.82 MB,
aborts if it isn't).

### Which bus carries `0x370` — Party

Board 2's only feature is torque NAG, driven by `0x370` on the Party bus. There is now evidence:

- Upstream t2can's feature matrix: the NAG torque method reads and writes `0x370`, `0x257` and
  `0x399` on **CAN A (Party)** (read → modify → send)
- Upstream t2can's CHANGELOG records a real-car capture: `0x399 DAS_status` and
  `0x370 EPAS_sysStatus` both present on Party CAN
- The community project `flipper-tesla-fsd` measured that `0x370` shows on 13/14 Chassis at 100 Hz
  with full counter continuity (not a gateway-forwarded subset), while also stating that the nag
  killer should tap **Party (2/3)** — with a working dual-CAN T-2CAN setup on 2/3

The two aren't in conflict: `0x370` is native on Chassis and gateway-forwarded onto Party, and the
firmware rewrites the Party copy. Upstream's `apStateOnThisSlot` explicitly handles the "single-bus
Party layout", which is exactly this repository's PARTY_ONLY topology.

**Conclusion: board 2 has the complete data source for torque NAG** — the target frame `0x370`,
the AP-state frame and the steering frame `0x257` all sit on the same Party wire, so the loop closes
inside board 2 without cross-board communication. The AP-state frame ID (`0x399` vs `0x39B`) is a
LAB parameter (AP STATE ID) on the panel, not a topology question.

---

## Still to be validated on a car

The dual-board combination has not been validated on a vehicle. It compiles, and the regression suite
passes (205 cases, zero new failures), but real-car behaviour still needs checking: wire board 1 to
13/14 + 9/10 and board 2 to 2/3, then confirm that torque NAG actually works on board 2, that
Advanced EAP works on board 1, and that NVS settings survive the flash.
