"""Contract tests for the boot-window radio policy and the DND scroll target.

Covers the two features added on top of v3.30.3-ws2ch.12:

* the Wi-Fi radio may only stay visible for a configurable number of minutes
  after the board powered on, and
* the DND (NAG) scroll gesture can drive the volume knob or the speed knob and
  may use the "down once, one second, up once" waveform.

The pure C++ helpers are mirrored here so the rules can be checked without a
host C++ toolchain; the wiring is checked against the real sources.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BootWindowPureTest(unittest.TestCase):
    """Mirror of wifi_boot_window_pure.h."""

    MAX_MINUTES = 240
    DEFAULT_MINUTES = 10
    UNLIMITED = 0

    @staticmethod
    def sanitize(minutes: int) -> int:
        return minutes if minutes <= BootWindowPureTest.MAX_MINUTES \
            else BootWindowPureTest.DEFAULT_MINUTES

    @staticmethod
    def expired(now_ms: int, boot_ms: int, minutes: int) -> bool:
        if minutes == BootWindowPureTest.UNLIMITED:
            return False
        return (now_ms - boot_ms) >= minutes * 60000

    @staticmethod
    def remaining_sec(now_ms: int, boot_ms: int, minutes: int) -> int:
        if minutes == BootWindowPureTest.UNLIMITED:
            return 0
        elapsed = now_ms - boot_ms
        window = minutes * 60000
        if elapsed >= window:
            return 0
        return (window - elapsed + 999) // 1000

    def test_pure_header_matches_the_mirrored_rules(self):
        pure = (ROOT / "wifi_boot_window_pure.h").read_text(encoding="utf-8")
        self.assertIn("WIFI_BOOT_WINDOW_MAX_MINUTES_PURE = 240u", pure)
        self.assertIn("WIFI_BOOT_WINDOW_DEFAULT_MINUTES_PURE = 10u", pure)
        self.assertIn("WIFI_BOOT_WINDOW_UNLIMITED_PURE = 0u", pure)
        self.assertIn("minutes <= WIFI_BOOT_WINDOW_MAX_MINUTES_PURE", pure)
        self.assertIn("if (minutes == WIFI_BOOT_WINDOW_UNLIMITED_PURE) return false;",
                      pure)
        self.assertIn("(uint32_t)minutes * 60000UL", pure)

    def test_window_expiry_and_remaining_time(self):
        # The window is expressed in minutes; the pure helper works in ms.
        self.assertFalse(self.expired(59 * 1000, 0, 1))
        self.assertTrue(self.expired(60 * 1000, 0, 1))
        self.assertFalse(self.expired(10 * 3600 * 1000, 0, 0))
        self.assertEqual(self.remaining_sec(0, 0, 10), 600)
        self.assertEqual(self.remaining_sec(30 * 1000, 0, 10), 570)
        self.assertEqual(self.remaining_sec(600 * 1000, 0, 10), 0)
        self.assertEqual(self.remaining_sec(0, 0, 0), 0)
        self.assertEqual(self.sanitize(241), self.DEFAULT_MINUTES)
        self.assertEqual(self.sanitize(240), 240)
        self.assertEqual(self.sanitize(0), 0)

    def test_window_is_measured_from_boot_not_from_now(self):
        # Refresh and late edits keep the boot origin, even after millis wraps.
        self.assertTrue(self.expired(61 * 1000, 0, 1))
        self.assertTrue(self.expired((1 << 32) + 500, 0, 1))
        self.assertFalse(self.expired(500, 0, 1))  # a new MCU boot


class BootWindowWiringTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.api = (ROOT / "web_api.h").read_text(encoding="utf-8")
        cls.ino = next(ROOT.glob("*.ino")).read_text(encoding="utf-8")
        cls.dashboard = (ROOT / "dashboard_source.html").read_text(encoding="utf-8")

    def test_pure_header_is_included(self):
        self.assertIn('#include "wifi_boot_window_pure.h"', self.ino)

    def test_endpoint_route_and_nvs_key(self):
        self.assertIn('server.on("/api/wifi/boot-window", HTTP_POST, '
                      'httpWifiBootWindowApply);', self.api)
        self.assertIn("static void httpWifiBootWindowApply()", self.api)
        self.assertIn('p.putUShort("bootwin", minutes)', self.api)
        self.assertIn('p.getUShort(\n      "bootwin"', self.api)
        self.assertIn("WIFI_BOOT_WINDOW_MAX_MINUTES_PURE, minutes)", self.api)

    def test_radio_is_switched_off_when_the_window_closes(self):
        service = self.api[self.api.index("static bool wifiBootWindowService() {"):
                            self.api.index("static void wifiStaService()")]
        self.assertIn("wifiBootWindowExpiredPure(now, bootTime", service)
        self.assertIn("wifiLastStopAttemptMs < 1000u", service)
        self.assertIn("const bool stopped = WiFi.mode(WIFI_OFF);", service)
        self.assertLess(service.index("wifiWindowState = WifiWindowState::Closing"),
                        service.index("WiFi.mode(WIFI_OFF)"))
        self.assertLess(service.index("esp_wifi_get_mode(&mode)"),
                        service.index("wifiWindowState = WifiWindowState::Closed"))
        self.assertIn("if (stopped && (result == ESP_ERR_WIFI_NOT_INIT", service)
        self.assertIn("result == ESP_OK && mode == WIFI_MODE_NULL", service)
        self.assertNotIn("vehicleProfileSetupMode", service)
        self.assertNotIn("vehicleProfileNvsError", service)

    def test_startup_retries_and_http_observe_same_boot_window(self):
        startup = self.api.split("static bool wifiStartForBoot() {", 1)[1].split(
            "static void webTask(void *arg)", 1)[0]
        self.assertLess(startup.index("wifiBootWindowLoad()"),
                        startup.index("if (!wifiBootWindowService()) return false;"))
        retry = startup.index("while (!wifiApActivate")
        self.assertLess(startup.index("if (!wifiBootWindowService()) return false;", retry),
                        startup.index("WiFi.mode(WIFI_AP_STA);", retry))
        self.assertIn("if (wifiBootWindowService()) server.handleClient();", self.api)
        self.assertIn("if (!wifiBootWindowService()) return;", self.api)
        self.assertIn("bootTime = millis();", self.ino)

    def test_status_reports_the_window(self):
        for key in ("bootWindowMinutes", "bootWindowRemainingSec",
                    "bootWindowUnlimited", "wifiRadioClosing", "wifiRadioClosed"):
            self.assertIn(f'"{key}"', self.api)

    def test_scan_cannot_restart_sta_after_ap_resume_reports_expiry(self):
        scan = self.api.split("static void httpWifiScan() {", 1)[1]
        resumed = scan.index("wifiApResume();")
        gate = scan.index("if (!wifiBootWindowService()) return;", resumed)
        self.assertLess(gate, scan.index("WiFi.scanNetworks("))
        parked = scan.index("WiFi.softAPdisconnect(true);")
        self.assertLess(scan.index("if (!wifiBootWindowService()) return;", parked),
                        scan.index("WiFi.mode(WIFI_STA);", parked))

    def test_firmware_transfers_check_the_window_between_chunks(self):
        upload = self.api.split("up.status == UPLOAD_FILE_WRITE", 1)[1]
        self.assertLess(upload.index("!wifiBootWindowService()"), upload.index("Update.write("))
        self.assertLess(upload.index("Update.abort()"), upload.index("Update.write("))
        updater = (ROOT / "update_check.h").read_text(encoding="utf-8")
        body = updater.split("fwUpdateInstallBytes = 0;\n  while (client.connected()", 1)[1]
        self.assertLess(body.index("!wifiBootWindowService()"), body.index("Update.write("))

    def test_dashboard_exposes_the_control(self):
        self.assertIn("wifiBootWindowMinutes", self.dashboard)
        self.assertIn("/api/wifi/boot-window?minutes=", self.dashboard)
        self.assertIn("bootWindowRemainingSec", self.dashboard)


class DndScrollTargetTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.logic = (ROOT / "vehicle_logic.h").read_text(encoding="utf-8")
        cls.scheduler = (ROOT / "tsl9_input_scheduler_pure.h").read_text(
            encoding="utf-8")
        cls.api = (ROOT / "web_api.h").read_text(encoding="utf-8")
        cls.dashboard = (ROOT / "dashboard_source.html").read_text(encoding="utf-8")

    def test_pattern_and_target_constants(self):
        self.assertIn("NAG_RIGHT_SCROLL_PATTERN_DOWN_UP = 2u", self.logic)
        self.assertIn("NAG_RIGHT_SCROLL_TARGET_VOLUME = 0u", self.logic)
        self.assertIn("NAG_RIGHT_SCROLL_TARGET_SPEED = 1u", self.logic)
        self.assertIn("nagRightScrollTargetSanitize", self.logic)
        self.assertIn("nagTorqueRightScrollTarget", self.logic)

    def test_pattern_sanitizer_keeps_the_three_waveforms(self):
        block = self.logic[self.logic.index("static inline uint8_t "
                                            "nagRightScrollPatternSanitize"):
                            self.logic.index("static inline uint8_t "
                                             "nagRightScrollTargetSanitize")]
        self.assertIn("NAG_RIGHT_SCROLL_PATTERN_FOUR_STEP", block)
        self.assertIn("NAG_RIGHT_SCROLL_PATTERN_PAIR", block)
        self.assertIn("NAG_RIGHT_SCROLL_PATTERN_DOWN_UP", block)

    def test_down_up_waveform_is_one_second_apart(self):
        self.assertIn("TSL9_INPUT_PATTERN_DOWN_UP_PURE = 2u", self.scheduler)
        self.assertIn("TSL9_INPUT_DOWN_UP_GAP_MS_PURE = 1000u", self.scheduler)
        self.assertIn("tsl9InputStepGapMsPure", self.scheduler)
        # The down tick comes first, the up tick second.
        self.assertIn("static constexpr int8_t downUpTicks[2] = {-1, 1};",
                      self.scheduler)
        # A cancelled gesture must not leave the knob one notch off.
        self.assertIn("cleanupBalanceTickPure", self.scheduler)

    def test_torque_mode_can_drive_either_knob(self):
        snapshot = self.logic[self.logic.index(
            "static Tsl9InputInputsPure tsl9InputInputsSnapshot"):
            self.logic.index("static bool tsl9InputSendCanA")]
        self.assertIn("NAG_RIGHT_SCROLL_TARGET_VOLUME", snapshot)
        self.assertIn("TSL9_INPUT_MODE_LEFT_VOLUME_PURE", snapshot)
        self.assertIn("TSL9_INPUT_MODE_RIGHT_SPEED_PURE", snapshot)
        self.assertIn("TSL9_INPUT_PATTERN_DOWN_UP_PURE", snapshot)

    def test_target_is_stored_outside_the_versioned_blob(self):
        # The feature blob must keep its size, otherwise every stored setting
        # on an existing unit is rejected on the next boot.
        self.assertIn('p.putUChar("rsTarget", value)', self.logic)
        self.assertIn('prefs.getUChar(\n        "rsTarget"', self.logic)
        blob = re.search(r"const uint8_t bytes\[(\d+)\] = \{1u, \(uint8_t\)v\.lab",
                          self.logic)
        self.assertIsNotNone(blob)
        self.assertEqual(int(blob.group(1)), 14)

    def test_api_accepts_target_and_new_pattern(self):
        self.assertIn('server.hasArg("torqueRightScrollTarget")', self.api)
        self.assertIn("torqueRightScrollTarget must be 0 (volume) or 1 (speed)",
                      self.api)
        self.assertIn('server.hasArg("torqueRightScrollPattern")', self.api)
        self.assertIn("torqueRightScrollPattern must be 0, 1 or 2", self.api)
        self.assertIn('jw.u32("torqueRightScrollTarget"', self.api)

    def test_dashboard_exposes_target_and_waveform(self):
        self.assertIn("torqueRightScrollTarget", self.dashboard)
        self.assertIn("torqueRightScrollPattern", self.dashboard)
        self.assertIn('value="2"', self.dashboard)
        self.assertIn("updateNagValue('torqueRightScrollTarget'", self.dashboard)


class DualCanDefaultTest(unittest.TestCase):
    """The firmware comes up in dual-CAN mode again (CAN_2 wired)."""

    @classmethod
    def setUpClass(cls):
        cls.logic = (ROOT / "vehicle_logic.h").read_text(encoding="utf-8")
        cls.runtime = (ROOT / "can_runtime.h").read_text(encoding="utf-8")

    def test_missing_flag_defaults_to_can_a_present(self):
        # A board with an MCP2515 (dual CAN) starts with CAN A present; the
        # RS485 board has no MCP2515 and stays absent.
        self.assertIn('prefs.getBool("canAAbsent", !MCP2515_PRESENT)', self.logic)
        self.assertIn("canAAbsent = MCP2515_PRESENT ? persistedCanAAbsent : true;",
                      self.logic)

    def test_stored_absent_flag_is_flipped_exactly_once(self):
        self.assertIn('prefs.getBool("canADefMig", false)', self.logic)
        self.assertIn('featureBoolPersist("canAAbsent", false)', self.logic)
        self.assertIn('marker.putBool("canADefMig", true)', self.logic)
        self.assertIn("if (MCP2515_PRESENT && !canADefaultMigrated && canAAbsent)",
                      self.logic)

    def test_silent_can_a_does_not_tear_can_b_down(self):
        # CAN A enabled but never delivering a frame while CAN B is alive must
        # not trigger the hard reinit storm (the old every-11-to-15-seconds
        # reboot that blinded CAN B).
        self.assertIn("canASilentSinceBoot", self.runtime)
        self.assertIn("} else if (canASilentSinceBoot && anyFresh) {", self.runtime)
        supervisor = self.runtime[self.runtime.index("static void canSupervisorTask"):
                                   self.runtime.index("// ═══════════════════════════════════════════════════════════════\n// SETUP / LOOP")]
        guard = supervisor[supervisor.index("} else if (canASilentSinceBoot && anyFresh) {"):
                           supervisor.index("} else if (bothFresh) {")]
        self.assertIn("recoveryOneBusStaleStartMs = 0;", guard)
        self.assertIn("recoveryWakeAcquireStartMs = 0;", guard)
        self.assertNotIn("requestCanSubsystemRestart", guard)


    def test_mcp2515_init_failure_degrades_instead_of_rebooting(self):
        # With dual CAN as the default a broken MCP2515 must not put the unit
        # into a reboot loop: the dashboard would never come up and nothing
        # could be changed or reflashed.
        ino = next(ROOT.glob("*.ino")).read_text(encoding="utf-8")
        self.assertIn("[CAN A] MCP2515 init failed -> continuing with CAN A absent",
                      ino)
        branch = ino[ino.index("if (!mcpInitChecked()) {"):
                     ino.index('T2CAN_SERIAL_PRINTF("[CAN A] MCP2515 ready')]
        self.assertIn("canAAbsent = true;", branch)
        self.assertIn("mcpParkForAbsentBus()", branch)
        self.assertNotIn("[CAN A] MCP2515 init failed! Rebooting...", branch)


if __name__ == "__main__":
    unittest.main()
