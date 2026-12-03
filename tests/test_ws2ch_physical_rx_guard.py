"""Source-only checks for fail-closed WS2CH application TX admission."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


class PhysicalRxGuard(unittest.TestCase):
    def test_every_hardware_enqueue_checks_physical_inputs(self):
        driver = re.compile(r"\b(?:twai_transmit|Can_A\.sendMessage)\s*\(")
        seen = set()
        for path in (*ROOT.glob("*.h"), *ROOT.glob("*.ino")):
            if path.name.startswith("index_html"):
                continue
            source = path.read_text(encoding="utf-8")
            for call in driver.finditer(source):
                before = source[:call.start()]
                if "//" in before.rsplit("\n", 1)[-1]:
                    continue
                function = before[before.rfind("\nstatic "):]
                self.assertIn("canTxPhysicalInputsReadyLocked()", function, path.name)
                seen.add(path.name)
        self.assertEqual(seen, {"can_core.h", "vehicle_logic.h", "tlssc_replay.h"})

    def test_only_physical_rx_sets_evidence_in_current_epoch(self):
        core = (ROOT / "can_core.h").read_text(encoding="utf-8")
        runtime = (ROOT / "can_runtime.h").read_text(encoding="utf-8")
        self.assertEqual(runtime.count("canTxObservePhysicalRx("), 2)
        self.assertIn("(raw.can_id & ~0x7FFUL) == 0 && raw.can_dlc > 0 && raw.can_dlc <= 8", runtime)
        self.assertIn("!f.extd && !f.rtr &&", runtime)
        self.assertIn("f.identifier <= 0x7FFu && f.data_length_code > 0 && f.data_length_code <= 8", runtime)
        self.assertIn("rxEpoch == canTxBarrierState.epoch", core)
        for bus in ("A", "B"):
            self.assertIn(f"if (invalidatedBusMask & SUMMON_BUS_{bus}) canTxLastValid{bus}Us = 0;", runtime)
            self.assertIn(f"canTxLastValid{bus}Us > 0 && nowUs - canTxLastValid{bus}Us <= limitUs", core)

    def test_boot_configuration_is_latched_before_init(self):
        sketch = next(ROOT.glob("*.ino")).read_text(encoding="utf-8")
        latch = "ws2chDualRxRequired = !featureCfgReadOk || !activeCanAAbsent()"
        self.assertLess(sketch.index(latch), sketch.index("if (!mcpInitChecked())"))
        core = (ROOT / "can_core.h").read_text(encoding="utf-8")
        self.assertIn("canAStartupInitFailed || !mcpReady || !twaiReady", core)

    def test_stop_applies_before_the_single_channel_exemption(self):
        core = (ROOT / "can_core.h").read_text(encoding="utf-8")
        admission = core.split("static bool canTxPhysicalInputsReadyLocked() {", 1)[1].split("}", 1)[0]
        self.assertLess(admission.index("canTaskStopToken() & 1U"),
                        admission.index("if (!ws2chDualRxRequired) return true;"))


if __name__ == "__main__":
    unittest.main()
