"""Source contract for the hard-recovery stop handshake. No compiler or hardware."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
RUNTIME = (ROOT / "can_runtime.h").read_text(encoding="utf-8")
CORE = (ROOT / "can_core.h").read_text(encoding="utf-8")


class HardRecoveryStop(unittest.TestCase):
    def test_stop_request_and_acknowledgement_share_a_generation(self):
        self.assertIn("const uint32_t next = (canTaskStopToken() + 2U) | 1U;", CORE)
        self.assertIn("__atomic_store_n(&canTaskStopSequence, next, __ATOMIC_RELEASE)", CORE)
        self.assertIn("__atomic_store_n(&ack, token, __ATOMIC_RELEASE)", CORE)
        self.assertIn("__atomic_load_n(&canTaskStopSequence, __ATOMIC_ACQUIRE)", CORE)
        for owner in ("prepareCanForMaintenance", "recoveryStopCanTasks", "canUsbModeService"):
            start = RUNTIME.index(f"{owner}() {{")
            body = RUNTIME[start:RUNTIME.index("\n}", start)]
            self.assertLess(body.index("stopToken = canRequestTaskStop()"),
                            body.index("canAllTasksParked(stopToken)"))

    def test_waits_for_every_live_owner_before_deletion(self):
        stop = RUNTIME.split("static bool recoveryStopCanTasks() {", 1)[1].split(
            "static bool recoveryStartCanTasks()", 1
        )[0]
        wait = stop.split("stopToken = canRequestTaskStop();", 1)[1].split("TaskHandle_t a =", 1)[0]
        self.assertIn("while (!canAllTasksParked(stopToken))", wait)
        for task in ("Mcp", "Twai"):
            self.assertIn(
                f"!canTask{task}Handle || __atomic_load_n(&canTask{task}StopAck, __ATOMIC_ACQUIRE) == token", CORE
            )
            self.assertIn(f"canWaitForTaskResume(canTask{task}StopAck)", RUNTIME)
        self.assertIn(">= 300U) return false;", wait)
        self.assertNotIn("vTaskDelete", wait)
        self.assertNotIn("canReleaseTaskStop()", stop)

    def test_timeout_latches_without_driver_or_restart_access(self):
        hard = RUNTIME.split("static bool recoveryHardReinitialize(", 1)[1].split(
            "static void canRecoverySupervisorTick(", 1
        )[0]
        timeout = hard.split("if (!recoveryStopCanTasks()) {", 1)[1].split("return false;", 1)[0]
        self.assertIn("__atomic_store_n(&canMaintenanceRequested, true", timeout)
        self.assertIn("canTxAdministrativeHold = true", timeout)
        self.assertIn("CAN_REC_TASK_QUIESCE_TIMEOUT", timeout)
        self.assertIn("canHardReinitFailCount++", timeout)
        for call in ("invalidateCanTxState", "vTaskDelete", "restartT2Can", "xSemaphoreTake"):
            self.assertNotIn(call, timeout)
        self.assertIn('return "TASK_QUIESCE_TIMEOUT";', CORE)
        self.assertIn("!recoveryHardReinitialize(cmd, diagReason) && !canMaintenanceActive()", RUNTIME)

    def test_partial_creation_preserves_task_for_the_handshake(self):
        start = RUNTIME.split("static bool recoveryStartCanTasks() {", 1)[1].split(
            "static bool recoveryHardReinitialize(", 1
        )[0]
        failure = start.split("if (b != pdPASS) {", 1)[1].split("return false;", 1)[0]
        self.assertIn("canRequestTaskStop();", failure)
        self.assertNotIn("vTaskDelete", failure)
        self.assertNotIn("canTaskMcpHandle = nullptr", failure)


if __name__ == "__main__":
    unittest.main()
