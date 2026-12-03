"""Regression guards for a saved Model S/X media-volume selection."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
LOGIC = (ROOT / "vehicle_logic.h").read_text(encoding="utf-8")
API = (ROOT / "web_api.h").read_text(encoding="utf-8")


class UnsupportedVolumeTarget(unittest.TestCase):
    def test_saved_volume_returns_with_output_disabled(self):
        self.assertIn("target != NAG_RIGHT_SCROLL_TARGET_VOLUME || !activeProfileIsModelS2017()", LOGIC)
        block = LOGIC.split("static Tsl9InputInputsPure tsl9InputInputsSnapshot(", 1)[1].split("\n}", 1)[0]
        init = block.index("Tsl9InputInputsPure in = {};")
        guard = block.index("method == NAG_METHOD_TORQUE_PURE && !nagTorqueScrollTargetSupported(torqueTarget)")
        stop = block.index("return in;", guard)
        self.assertLess(init, guard)
        self.assertLess(stop, block.index("in.enabled ="))
        self.assertLess(stop, block.index("in.txAllowed ="))
        self.assertNotIn("torqueMode = TSL9_INPUT_MODE_RIGHT_SPEED_PURE;", block)

    def test_rejection_precedes_changes_and_allows_explicit_disable(self):
        update = API.split("static void httpNagUpdate() {", 1)[1].split("\n}", 1)[0]
        guard = update.index("if (!nagTorqueScrollTargetSupported(torqueRightScrollTarget)")
        reject = update.index("server.send(409,", guard)
        self.assertIn('server.hasArg("torqueRightScrollTarget") ||', update[guard:reject])
        self.assertIn('server.hasArg("torqueRightScrollEnabled") && torqueRightScrollEnabled', update[guard:reject])
        self.assertLess(reject, update.index("tsl9InputQuiesceForConfig()"))
        self.assertLess(reject, update.index("nagCfgSaveCandidateWithScroll("))
        self.assertIn('jw.u32("torqueRightScrollTarget", torqueRightScrollTarget);', API)


if __name__ == "__main__":
    unittest.main()
