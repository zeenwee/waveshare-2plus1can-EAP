"""Contract for the DND scroll waveform upgrade.

The nag snapshot ("nag"/"snapshot") keeps its own copy of the scroll
waveform and nagCfgLoad() restores that copy after the features blob has
been read. An upgrade that only writes the features blob is therefore
undone by the next load and the unit silently keeps the old waveform.
"""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
LOGIC = (ROOT / "vehicle_logic.h").read_text(encoding="utf-8")
CORE = (ROOT / "can_core.h").read_text(encoding="utf-8")
WEB = (ROOT / "web_api.h").read_text(encoding="utf-8")
SKETCH = next(ROOT.glob("*.ino")).read_text(encoding="utf-8")


def body_of(text, signature, end_marker):
    start = text.index(signature)
    return text[start:text.index(end_marker, start)]


class ScrollWaveformMigration(unittest.TestCase):
    def test_features_loader_no_longer_owns_the_upgrade(self):
        loader = body_of(LOGIC, "static void featureCfgLoad() {",
                         "static bool blinkerTxModePersist")
        self.assertNotIn("rsPatMig", loader)
        self.assertNotIn("NAG_RIGHT_SCROLL_PATTERN_DOWN_UP", loader)

    def test_migration_publishes_into_the_store_the_runtime_reads(self):
        migration = body_of(LOGIC, "static void nagRightScrollWaveformMigration() {",
                            "static void summonCfgLoad() {")
        self.assertIn('p.getBool("rsOwn", false)', migration)
        self.assertIn("NAG_RIGHT_SCROLL_PATTERN_DOWN_UP", migration)
        # The nag snapshot is the store nagCfgLoad() restores from.
        self.assertIn("nagCfgSaveCandidateWithScroll(nagCfg, scroll)", migration)
        self.assertIn("scroll.torquePattern = NAG_RIGHT_SCROLL_PATTERN_DOWN_UP", migration)

    def test_migration_runs_after_the_nag_restore(self):
        self.assertLess(SKETCH.index("nagCfgLoad();"),
                        SKETCH.index("nagRightScrollWaveformMigration();"))
        restore = CORE.index("nagScrollRuntimeRestore(stored.scroll);")
        self.assertGreater(restore, CORE.index("static void nagCfgLoad() {"))

    def test_owner_choice_stops_the_default_forcing_itself(self):
        web = body_of(WEB, "static void httpNagUpdate() {", "static void httpNagReset() {")
        self.assertIn("nagRightScrollOwnerChoicePersist()", web)
        self.assertIn("torqueRightScrollPattern != previousTorqueRightScrollPattern", web)
        persist = body_of(LOGIC, "static bool nagRightScrollOwnerChoicePersist() {",
                          "static bool driverMonitoringControlApply")
        self.assertIn('p.putBool("rsOwn", true)', persist)

    def test_pattern_values_stay_distinct(self):
        self.assertRegex(LOGIC, r"NAG_RIGHT_SCROLL_PATTERN_DOWN_UP\s*=\s*2u")
        self.assertRegex(LOGIC, r"NAG_RIGHT_SCROLL_PATTERN_PAIR\s*=\s*1u")
        # The panel API has to accept the third waveform value.
        self.assertIn('raw != "0" && raw != "1" && raw != "2"', WEB)


if __name__ == "__main__":
    unittest.main()
