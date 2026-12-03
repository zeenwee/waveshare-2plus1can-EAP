#!/usr/bin/env python3
"""Assemble the GitHub Pages tree (web/) from the installer, showcase and demo.

`web/` is published to the `gh-pages` branch and is also served from the
repository root of that branch, so every link here is relative:
  /            installer (ESP Web Tools)
  /demo/       feature showcase (index.html)
  /demo/dashboard.html  offline dashboard mock
"""
from __future__ import annotations

import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
WEB = ROOT / "web"
DEMO = WEB / "demo"


def run(script: str, *args: str) -> None:
    subprocess.run([sys.executable, str(ROOT / "tools" / script), *args],
                   check=True, cwd=ROOT)


def main() -> None:
    run("build_showcase.py")
    run("build_demo_preview.py", str(DEMO / "dashboard.html"))
    # docs/ can be published on its own; its entry point must work without web/.
    shutil.copyfile(DEMO / "dashboard.html", ROOT / "docs" / "index.html")


if __name__ == "__main__":
    main()
