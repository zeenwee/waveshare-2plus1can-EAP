"""Exercise language selection and release membership without a toolchain."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import release


class ChineseReleaseTests(unittest.TestCase):
    def test_english_source_cannot_replace_existing_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "dashboard.html"
            header = Path(tmp) / "header.h"
            header.write_text("original", encoding="utf-8")
            source.write_text('<html lang="en"></html>', encoding="utf-8")
            result = subprocess.run([sys.executable, TOOLS / "build_dashboard.py",
                                     "--source", source, "--header", header],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("zh-CN", result.stderr)
            self.assertEqual(header.read_text(encoding="utf-8"), "original")

    def test_manifest_excludes_archived_images(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            out.mkdir()
            archived = out / "T2CAN-ws2ch-previous-en.app.bin"
            archived.write_bytes(b"archive fixture")
            fixture = Path(tmp) / "application"
            fixture.write_bytes(b"application fixture")
            args = ["release.py", "--out", str(out), "--arduino-cli", "unused",
                    "--esptool", "unused", "--boot-app0", "unused"]
            with patch.object(sys, "argv", args), \
                 patch.object(release, "compile_firmware", return_value=fixture), \
                 patch.object(release, "verify_image"), \
                 patch.object(release, "merge_factory", side_effect=lambda *a: a[-1].write_bytes(b"factory fixture")), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(release.main(), 0)
            files = json.loads((out / "manifest.json").read_text(encoding="utf-8"))["files"]
            prefix = f"T2CAN-ws2ch-v{release.VERSION}-zh."
            self.assertEqual(set(files), {prefix + "app.bin", prefix + "factory.bin"})
            self.assertEqual(archived.read_bytes(), b"archive fixture")


if __name__ == "__main__":
    unittest.main()
