#!/usr/bin/env python3
"""Build the Chinese Waveshare 2CH application, factory image and manifest.

Everything is reproducible from the checked-in sources:
  1. regenerate index_html.h from dashboard_source.html with build_dashboard.py
  2. compile the staged Chinese sketch for the Waveshare 2CH FQBN
  3. merge bootloader + partitions + boot_app0 + app into a single 16 MB image
  4. write SHA-256 for every artifact

No step here touches the vehicle; the output is only verified for size,
segment integrity (esptool image-info) and the presence of the Waveshare pin
map / Wi-Fi STA symbols in the linked ELF map.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tools" / "build_dashboard.py"


def firmware_version() -> str:
    """Read the version from the sketch: one source of truth for every artifact."""
    ino = next(ROOT.glob("*.ino"))
    m = re.search(r'#define\s+FW_VERSION\s+"v([^"]+)"',
                  ino.read_text(encoding="utf-8"))
    if not m:
        raise SystemExit(f"FW_VERSION not found in {ino.name}")
    return m.group(1)


VERSION = firmware_version()
RELEASE_TAG = f"v{VERSION}"
FQBN = (
    "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,"
    "USBMode=hwcdc,CDCOnBoot=cdc,PSRAM=opi,LoopCore=1,EventsCore=1"
)
# HTTP_MAX_SEND_WAIT bounds how long one stuck dashboard send can hold the web
# task (default 5 s, which a phone that left the hotspot can burn through on
# every pass). CLOSE/DATA stays generous enough for a slow but working phone.
EXTRA_FLAGS = (
    "-DBOARD_WAVESHARE_S3_CAN_2CH "
    "-DHTTP_MAX_SEND_WAIT=1500 -DHTTP_MAX_CLOSE_WAIT=1500 -DHTTP_MAX_DATA_WAIT=4000"
)
APP_OFFSET = "0x10000"


def run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    print("+", " ".join(str(c) for c in cmd))
    return subprocess.run([str(c) for c in cmd], check=True, text=True, **kw)


def compile_firmware(cli: Path, out_dir: Path, config_dir: Path | None = None) -> Path:
    """Regenerate the Chinese dashboard and compile the isolated sketch."""
    # Arduino CLI requires the sketch directory to be named after the .ino file.
    ino = next(ROOT.glob("*.ino"))
    stage = out_dir / ino.stem
    shutil.copytree(
        ROOT, stage,
        ignore=shutil.ignore_patterns(
            ".git", "build*", "Final-Build", "__pycache__", "dist",
            "node_modules", "*.pyc", "web", "flashing",
        ),
    )
    # The tracked build_opt.h turns C++ exceptions off for the sketch. The
    # "build*" ignore pattern above also swallows that file, which silently
    # produced a different (about 100 KiB larger) image than the canonical
    # build script. Copy it explicitly so both paths agree.
    if (ROOT / "build_opt.h").is_file():
        shutil.copyfile(ROOT / "build_opt.h", stage / "build_opt.h")
    run([sys.executable, BUILD, "--source", stage / "dashboard_source.html",
         "--header", stage / "index_html.h"], cwd=ROOT)
    build = out_dir / "build-zh-CN"
    cmd = [cli]
    if config_dir is not None:
        cmd += ["--config-dir", config_dir]
    cmd += [
        "compile",
        "--fqbn", FQBN,
        "--build-property", f"compiler.cpp.extra_flags={EXTRA_FLAGS}",
        "--output-dir", build,
        stage,
    ]
    run(cmd)
    apps = list(build.glob("*.ino.bin"))
    if len(apps) != 1:
        raise SystemExit(f"expected exactly one app .bin, got {apps}")
    return apps[0]


def merge_factory(app: Path, esptool: Path, boot_app0: Path, dest: Path) -> None:
    boot = app.parent / app.name.replace(".ino.bin", ".ino.bootloader.bin")
    parts = app.parent / app.name.replace(".ino.bin", ".ino.partitions.bin")
    for required in (boot, parts, boot_app0):
        if not required.is_file():
            raise SystemExit(f"missing {required}")
    run([
        esptool, "--chip", "esp32s3", "merge-bin",
        "-o", dest,
        "--flash-mode", "dio", "--flash-freq", "80m", "--flash-size", "16MB",
        "0x0", boot,
        "0x8000", parts,
        "0xe000", boot_app0,
        APP_OFFSET, app,
    ])
    run([esptool, "--chip", "esp32s3", "image-info", dest], stdout=subprocess.DEVNULL)


# Functions that are called from more than one place must exist as real bodies.
REQUIRED_SYMBOLS = (
    "httpWifiStaApply",
    "httpNotFound",
    "tlsNrPersistFrame",
    "otaRollbackConfirm",
)

# A single-call-site static helper is legitimately inlined away, so it has no
# symbol at all. Prove those features by a string that only their code emits.
REQUIRED_STRINGS = (
    b"<BODY>Success</BODY>",     # captive_portal.h Apple probe body
    b"/hotspot-detect.html",     # captive portal probe path
    b"t2can",                    # mDNS hostname
    b"wifista",                  # STA NVS namespace
    b"/api/wifi/sta/apply",      # STA route registered
    b"331replay",                # 0x331 replay NVS key
    b"/api/tlssc-replay/status", # replay diagnostics route
    b"pending-verify",           # OTA rollback state machine
    b"webLoopMaxGapMs",          # web task loop-health diagnostics
    b"/api/fwupdate/status",     # update-check route registered
    b"too many redirects",       # release-asset redirect chain is followed
    f"v{VERSION}".encode(),      # this release's version string
)


def verify_image(build: Path, app: Path) -> None:
    """Fail unless each feature is present as real code, not just a literal."""
    maps = list(build.glob("*.map"))
    if len(maps) != 1:
        raise SystemExit("expected one .map file")
    text = maps[0].read_text(encoding="utf-8", errors="ignore")
    missing = [sym for sym in REQUIRED_SYMBOLS
               if f".text._ZL{len(sym)}{sym}" not in text
               and f".text.{sym}" not in text]
    if missing:
        raise SystemExit(f"missing emitted function bodies: {missing}")

    blob = app.read_bytes()
    absent = [s.decode() for s in REQUIRED_STRINGS if s not in blob]
    if absent:
        raise SystemExit(f"missing feature strings in {app.name}: {absent}")
    print(f"  verified {app.name}: {len(blob)} bytes, all feature markers present")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--arduino-cli", required=True)
    ap.add_argument("--esptool", required=True)
    ap.add_argument("--boot-app0", required=True)
    ap.add_argument("--arduino-config-dir", default=None)
    ap.add_argument("--out", default=str(ROOT / "dist"))
    args = ap.parse_args()

    cli = Path(args.arduino_cli).resolve()
    esptool = Path(args.esptool).resolve()
    boot_app0 = Path(args.boot_app0).resolve()
    config_dir = (Path(args.arduino_config_dir).resolve()
                  if args.arduino_config_dir else None)
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)

    manifest: dict[str, object] = {
        "tag": RELEASE_TAG,
        "version": VERSION,
        "board": "Waveshare ESP32-S3-CAN-2CH (and -2CH-U)",
        "fqbn": FQBN,
        "arduino_core": "esp32:esp32@3.3.12",
        "library": "autowp-mcp2515@1.3.1",
        "flash_size": "16MB",
        "app_partition": "0x10000 (3MB, dual OTA)",
        "files": {},
    }

    # Only this invocation's two named images belong to its manifest. Other
    # files already in the output directory are archives from earlier builds.
    with tempfile.TemporaryDirectory(prefix="t2can-build-") as tmp:
        app = compile_firmware(cli, Path(tmp), config_dir)
        verify_image(app.parent, app)
        app_dest = out / f"T2CAN-ws2ch-v{VERSION}-zh.app.bin"
        factory_dest = out / f"T2CAN-ws2ch-v{VERSION}-zh.factory.bin"
        factory = Path(tmp) / factory_dest.name
        merge_factory(app, esptool, boot_app0, factory)
        shutil.copyfile(app, app_dest)
        shutil.copyfile(factory, factory_dest)
        for f in (app_dest, factory_dest):
            manifest["files"][f.name] = {
                "bytes": f.stat().st_size,
                "sha256": sha256(f),
                "purpose": ("网页 OTA / Upload firmware" if f is app_dest
                            else "首次烧录或救砖 / First flash or recovery (0x0)"),
                "offset": (APP_OFFSET if f is app_dest else "0x0"),
            }

    manifest_path = out / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
