"""Verify which dashboard language and which features are inside a built image.

Checks the staged sources and the generated header, then confirms the app
image carries the same gzip payload that the header describes.
"""
import gzip
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
STAGE = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO
SKETCH = next(STAGE.glob("*.ino"))
APP = (Path(sys.argv[2]) if len(sys.argv) > 2 else
       REPO / "Final-Build" / f"{SKETCH.stem}.ws2ch.zh-CN.OTA.bin")

failures = []


def check(ok, label, detail=""):
    print(("PASS  " if ok else "FAIL  ") + label + ((" :: " + detail) if detail else ""))
    if not ok:
        failures.append(label)


staged_dashboard = STAGE / "dashboard_source.html"
check(staged_dashboard.read_bytes() == (REPO / "dashboard_source.html").read_bytes(),
      "staged dashboard is the zh-CN source")

header = (STAGE / "index_html.h").read_text(encoding="utf-8")
match = re.search(r"INDEX_HTML_GZ\[\].*?=\s*\{(.*?)\};", header, re.S)
check(match is not None, "index_html.h contains the gzip payload")
if match is None:
    sys.exit(1)
blob = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", match.group(1)))
html = gzip.decompress(blob).decode("utf-8")

check("开机后 Wi-Fi 有效时长" in html, "embedded dashboard carries the Chinese boot-window control")
check("WIFI ACTIVE AFTER POWER-ON" not in html, "embedded dashboard carries no English boot-window label")
check("torqueRightScrollTarget" in html, "embedded dashboard carries the scroll-target selector")
check("torqueRightScrollPattern" in html, "embedded dashboard carries the scroll-waveform selector")
check("&#8722;1" in html or "−1" in html, "embedded dashboard carries the down-up waveform option")
check("/api/wifi/boot-window" in html, "embedded dashboard posts to the boot-window endpoint")
check("updateNagValue('torqueRightScrollTarget'" in html, "embedded dashboard saves the scroll target")

lang = (STAGE / "fw_lang.h").read_text(encoding="utf-8")
check('FW_LANG_SUFFIX "zh"' in lang, "firmware language suffix is zh")

app = APP.read_bytes()
gzip_marker = blob[:2]
check(gzip_marker == b"\x1f\x8b", "embedded payload is a gzip stream")
check(blob in app, "app image contains the staged Chinese dashboard")
check(len(app) > 1_700_000, "app image size looks like a full application build",
      f"{len(app)} bytes")
version = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', SKETCH.read_text(encoding="utf-8"))
check(version is not None and version[1].encode() in app, "app image contains the staged firmware version")

print()
print("FAILURES:", failures if failures else "none")
sys.exit(1 if failures else 0)

