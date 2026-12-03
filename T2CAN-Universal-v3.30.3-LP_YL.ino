// T2CAN Universal v3.30.3-ws2ch.12 - Model 3/Y / Model YL firmware
// Dual-board build: the same source produces the Waveshare ESP32-S3-CAN-2CH
// (dual CAN) and the Waveshare ESP32-S3-RS485-CAN (single-bus Party) image.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <esp_netif.h>
#include "dhcpserver/dhcpserver.h"
#include "dhcpserver/dhcpserver_options.h"
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include <Update.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLESecurity.h>
#if defined(CONFIG_BLUEDROID_ENABLED)
#include <esp_gap_ble_api.h>
#elif defined(CONFIG_NIMBLE_ENABLED)
#include <host/ble_gap.h>
#include <host/ble_store.h>
#endif
#include "driver/twai.h"
#include "pin_config.h"
#include <mcp2515.h>
#include <SPI.h>

#ifndef T2CAN_SERIAL_DIAGNOSTICS
#define T2CAN_SERIAL_DIAGNOSTICS 0
#endif
#include "serial_diag.h"
#if T2CAN_SERIAL_DIAGNOSTICS
#error "USB CAN logger requires diagnostics disabled to preserve protocol framing"
#endif
#if !ARDUINO_USB_MODE || !ARDUINO_USB_CDC_ON_BOOT
#error "USB CAN logger requires Hardware CDC and JTAG with CDC on boot"
#endif
#include "index_html.h"
#include "fw_lang.h"
#include "dashboard_icon.h"
#include "vehicle_profile.h"
#include "summon_state_pure.h"
#include "auto_blinker_pure.h"
#include "preheat_pure.h"
#include "runtime_gate_pure.h"
#include "can_task_diagnostics_pure.h"
#include "can_research_capture_pure.h"
#include "das_status_pure.h"
#include "ap_display_hold_pure.h"
#include "mode_h_pure.h"
#include "pedal_map_session_pure.h"
#include "ulc_compositor_pure.h"
#include "feature_config_migration_pure.h"
#include "can_busoff_persistence_pure.h"
#include "auto_lane_change_enable_pure.h"
#include "country_override_pure.h"
#include "nvs_keep_ble_reset_pure.h"
#include "tsl9_input_scheduler_pure.h"
#include "driver_window_lab_pure.h"
#include "driver_monitor_capture_pure.h"
#include "r79_fixed_policy_pure.h"
#include "r79_dms_composition_pure.h"
#include "tsl9_hands_on_0x399_pure.h"
#include "fixed_point_pure.h"
#include "text_format_arduino.h"
#include "json_writer_arduino.h"
#include "wifi_boot_window_pure.h"

#define FW_VERSION "v3.30.3-ws2ch.14"

#include "continuous_ap_fsm_pure.h"
#include "ota_rollback.h"
#include "t2can_core_state.h"
#include "t2can_forward.h"
#include "can_usb_logger.h"
#include "can_research_capture.h"
#include "driver_monitor_capture.h"
#include "s3xy_ble.h"
#include "can_core.h"
// TLSSC 0x331 补发（no-reboot）。依赖 can_core.h 的 TX 屏障/发送、
// vehicle_profile.h 的车型门控、can_usb_logger.h 的 canUsbPassive。
#include "tlssc_replay.h"
#include "can_busoff_persistence.h"
#include "vehicle_logic.h"
#include "update_check.h"
#include "continuous_ap_runtime.h"
#include "preheat_runtime.h"
#include "captive_portal.h"
#include "can_runtime.h"
#include "web_api.h"
#include "can_usb_logger_task.h"

void setup() {
  bootTime = millis();
  Serial.begin(115200);
  // Must run before anything can restart the board, so a pending image is
  // never silently confirmed by a later deliberate reboot.
  otaRollbackBegin();
  canUsbLoadMode();
  setCanTxAdministrativeHold(false);
  delay(100); // Boot settle retained for behavior compatibility; CAN startup is not held here

  rtcBootCount++;
#if T2CAN_SERIAL_DIAGNOSTICS
  esp_reset_reason_t reset_reason = esp_reset_reason();
  Serial.printf("\n=== T2CAN Unified BOOT ===\n");
  Serial.printf("Reset reason: %d (%s)\n", reset_reason, resetReasonName(reset_reason));
  Serial.printf("RTC boot count: %lu\n", (unsigned long)rtcBootCount);
  if (reset_reason == ESP_RST_BROWNOUT) {
    Serial.println("WARNING: Brownout detected!");
  }
  Serial.printf("IDF version: %s\n", esp_get_idf_version());
#endif

  // NVS init. Universal v3.x never auto-erases a configured profile because of an
  // initialization error. An explicit first-Universal migration or Factory
  // Reset is the only path that erases the full NVS partition.
  esp_err_t err = nvs_flash_init();
  if (err != ESP_OK) {
    vehicleProfileNvsError = true;
    vehicleProfileSetupMode = true;
    T2CAN_SERIAL_PRINTF("NVS: Init failed %d (%s) -> SAFE SETUP MODE, no CAN/BLE\n",
                  (int)err, esp_err_to_name(err));
  } else {
    bool keepBleResetGuardActive = false;
    const bool keepBleResetGuardReadOk =
        resetNvsKeepBleGuardRead(keepBleResetGuardActive);
    const NvsKeepBleGuardBootActionPure keepBleBootAction =
        nvsKeepBleGuardBootActionPure(
            keepBleResetGuardReadOk, keepBleResetGuardActive);
    if (keepBleBootAction == NVS_KEEP_BLE_GUARD_SAFE_ERROR_PURE) {
      vehicleProfileNvsError = true;
      vehicleProfileSetupMode = true;
      T2CAN_SERIAL_PRINTLN("BLE-preserving reset guard unreadable -> SAFE SETUP MODE");
    } else if (keepBleBootAction == NVS_KEEP_BLE_GUARD_RECOVER_PURE) {
      if (!resetNvsKeepBleRecoverIfNeeded()) {
        vehicleProfileNvsError = true;
        T2CAN_SERIAL_PRINTLN("BLE-preserving reset recovery failed -> SAFE SETUP MODE");
      } else {
        T2CAN_SERIAL_PRINTLN("BLE-preserving reset recovered after interrupted reset");
      }
      vehicleProfileSetupMode = true;
    } else {
      CheckedPreferences profileProbe;
      bool universalInitialized = false;
      uint8_t storedProfile = VEHICLE_PROFILE_NONE;
      const bool profileProbeOpened =
          profileProbe.begin(VEHICLE_PROFILE_NAMESPACE, true);
      if (profileProbeOpened) {
        universalInitialized = profileProbe.getBool(VEHICLE_UNIVERSAL_INIT_KEY, false);
        storedProfile = profileProbe.getUChar(VEHICLE_PROFILE_KEY, VEHICLE_PROFILE_NONE);
        vehicleProfileMigrationNotice = profileProbe.getBool(VEHICLE_MIGRATION_NOTICE_KEY, false);
      }
      const bool profileProbeReadOk = profileProbeOpened && profileProbe.ok();
      profileProbe.end();

      if (!profileProbeReadOk) {
        vehicleProfileNvsError = true;
        vehicleProfileSetupMode = true;
        T2CAN_SERIAL_PRINTLN("Vehicle profile read failed -> SAFE SETUP MODE, preserving NVS");
      } else if (!vehicleProfileValid(storedProfile)) {
        if (!universalInitialized) {
          T2CAN_SERIAL_PRINTLN("Universal first boot: erasing previous NVS configuration...");
          if (nvs_flash_erase() == ESP_OK && nvs_flash_init() == ESP_OK &&
              vehicleProfileWriteBootstrapMarker(true)) {
            vehicleProfileMigrationNotice = true;
          } else {
            vehicleProfileNvsError = true;
            T2CAN_SERIAL_PRINTLN("Universal migration erase/re-init failed -> SAFE SETUP MODE");
          }
        }
        vehicleProfileSetupMode = true;
      } else if (!vehicleProfileLoadFromNvs()) {
        vehicleProfileSetupMode = true;
        T2CAN_SERIAL_PRINTLN("Vehicle profile invalid/incomplete -> SAFE SETUP MODE");
      }
    }
  }

  canTxBarrierMutex = xSemaphoreCreateMutex();
  if (!canTxBarrierMutex) {
    T2CAN_SERIAL_PRINTLN("CAN TX recovery barrier allocation failed! Rebooting...");
    restartT2CanSafely();
  }

  // No valid profile means fail-closed setup mode: Wi-Fi/Web/OTA/profile
  // selection only. CAN controllers, CAN tasks, recovery supervisor and BLE
  // are not initialized.
  if (vehicleProfileSetupMode || vehicleProfileNvsError) {
    T2CAN_SERIAL_PRINTF("PROFILE SETUP MODE profile=%u nvsError=%s migrationNotice=%s\n",
                  (unsigned)activeVehicleProfile, vehicleProfileNvsError ? "YES" : "NO",
                  vehicleProfileMigrationNotice ? "YES" : "NO");
    BaseType_t retWeb = xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 1, &webTaskHandle, 0);
    if (retWeb != pdPASS) {
      T2CAN_SERIAL_PRINTF("Web task creation failed in setup mode: %d\n", retWeb);
      restartT2CanSafely();
    }
    // Setup mode is a valid destination: the web/OTA UI works and no CAN is
    // driven, so a freshly flashed image that lands here may be trusted.
    otaRollbackMarkBootHealthy();
    T2CAN_SERIAL_PRINTLN("BOOT SAFE SETUP MODE");
    return;
  }

  T2CAN_SERIAL_PRINTF("Vehicle Profile=%s CAN A=%s CAN B=%s Turn=%s\n",
                vehicleProfileName(activeVehicleProfile),
                activeProfileCanAName(),
                activeProfileCanBName(),
                turnSignalVariantName(activeTurnSignalVariant));

  // Load configs. Universal v3.x starts from a full fresh NVS on first Universal boot,
  // so only the Universal schema/default interpretation is required here.
  nvsSchemaRead();
  (void)(featureConfigMigrateToSchema2() && featureConfigMigrateToSchema3());
  featureCfgLoad();
  tlsNrLoad();  // TLSSC 0x331 补发：加载上次缓存的 SELF_DRIVING 载荷
  continuousApControlLoad();
  nagCfgLoad();
  // The nag snapshot restores its own copy of the DND scroll waveform, so the
  // DOWN-UP default has to be published after that restore, not before it.
  nagRightScrollWaveformMigration();
  summonCfgLoad();
  ulcCfgLoadAndMigrate();
  retiredLabSpeedSettingsCleanup();
  visionControlCfgLoad();
  autoLaneChangeLabCfgLoadAndMigrate();
  countryOverrideCfgLoad();
  r79CfgLoad();
  s3xyAutoLoadConfig();
  preheatMenuLoad();
  nvsSchemaFinalize();
  canBusOffPersistenceLoad();
  if (labMenuEnabled) {
    researchCaptureInit();
    driverMonitorCaptureInit();
  } else {
    T2CAN_SERIAL_PRINTLN("CAN Research Capture: LAB OFF · resources not allocated");
    T2CAN_SERIAL_PRINTLN("Driver Monitoring Capture: LAB OFF · resources not allocated");
  }

  T2CAN_SERIAL_PRINTF("Nag mode=%u id=0x%03X torqueCount=%u enabled=%u\n",
    nagCfg.mode, nagCfg.targetId, nagCfg.torqueCount, nagCfg.enabled);
  T2CAN_SERIAL_PRINTLN("Summon Monitor=ALWAYS_ON (state/capture/priority only)");
  T2CAN_SERIAL_PRINTF("TLSSC enabled=%s highwayGate=%s (0x3FD mux0 bit38/39)\n",
                tlsscEnabled ? "true" : "false",
                tlsscHighwayGateEnabled ? "true" : "false");
  T2CAN_SERIAL_PRINTF("LAB enabled=%s ULC alcOff=%u blind=%u ulcOff=%u confirmTiming=%u legacyGate=AUTOSTEER policyGate=AP_ACTIVE\n",
                labMenuEnabled ? "ON" : "OFF",
                (unsigned)lab3f8AlcMode, (unsigned)lab3f8UlcBlindMode,
                (unsigned)lab3f8UlcOffHighwayMode, (unsigned)ulcNoConfirmTimingMode);
  T2CAN_SERIAL_PRINTF("R79 mode=%u bit19=0 bit47=%s bit18Mode=%u mode1WaitMode=%u mode1DelayMs=%u mode2Reinject=%u mode2DelayMs=%u policy=DEFAULT_ON_MANUAL_DR_SUSPEND\n",
                (unsigned)r79TransportMode, r79Hw3Active() ? "STOCK" : "1",
                (unsigned)r79Bit18Policy,
                (unsigned)r79Mode1TxWaitMode, (unsigned)r79Mode1DelayMs,
                r79Mode2ReinjectEnabled ? 1u : 0u,
                (unsigned)r79Mode2DelayMs);
  T2CAN_SERIAL_PRINTF("S3XY bluetooth=%s auto-connect=%s registry=%u/%u\n",
                s3xyBluetoothEnabled ? "ON" : "OFF",
                s3xyAutoEnabled ? "true" : "false",
                (unsigned)s3xyRegisteredCount(), (unsigned)S3XY_MAX_DEVICES);

  // Board power-on is treated as the wake signal for RX.
  // Existing per-feature validity gates still control every injection/TX path.
  T2CAN_SERIAL_PRINTLN("Driver-wake power detected. Starting CAN init immediately...");

  // ══ Init CAN A (MCP2515) ══
#if defined(BOARD_WAVESHARE_S3_CAN_2CH)
  ws2chDualRxRequired = !featureCfgReadOk || !activeCanAAbsent();
#endif
#if MCP2515_PRESENT
  T2CAN_SERIAL_PRINTLN("[CAN A] Initializing MCP2515...");
#if MCP2515_RST >= 0
  pinMode(MCP2515_RST, OUTPUT);
  digitalWrite(MCP2515_RST, HIGH);
  delay(1);
  digitalWrite(MCP2515_RST, LOW);
  delay(2);
  digitalWrite(MCP2515_RST, HIGH);
  delay(2);
#endif
  // Boards with no reset pin (Waveshare XL2515) are reset over SPI inside
  // mcpInitChecked(); the hardware reset above is only for MCP2515 boards.

  SPI.begin(MCP2515_SCLK, MCP2515_MISO, MCP2515_MOSI, MCP2515_CS);
  mcpSpiStarted = true;
#endif

  canAConfiguredAbsentAtBoot = activeCanAAbsent();
  canAConfiguredAbsent = canAConfiguredAbsentAtBoot;
  if (activeCanAAbsent()) {
    // 单 CAN 模式：CAN A（丝印 CAN_2）物理缺席。MCP2515 只做 SPI reset，
    // 停在 configuration 模式 —— 收发器不发不收，悬空的 9/10 不会
    // 产生假帧，也不会往总线上打错误帧。
    if (!mcpParkForAbsentBus()) {
      T2CAN_SERIAL_PRINTLN("[CAN A] absent-bus park failed! Rebooting...");
      restartT2CanSafely();
    }
  } else {
    if (!mcpInitChecked()) {
      // CAN A 初始化失败。默认已经是双 CAN，所以这里不能再把板子拖进重启
      // 循环：那样连仪表盘都起不来，也就没人能在面板上改设置、也没人能
      // 刷新固件。退回到「CAN A 缺席」运行：CAN B 照常工作，CAN A 保持
      // 静默（不会往总线上打错误帧），串口留一行明确的错误。下次上电会
      // 再试一次 CAN A —— 换件或修好接线后不用重刷固件也能自愈。
      T2CAN_SERIAL_PRINTLN("[CAN A] MCP2515 init failed -> continuing with CAN A absent");
      canAStartupInitFailed = true;
      canAAbsent = true;
      if (!mcpParkForAbsentBus()) {
        T2CAN_SERIAL_PRINTLN("[CAN A] absent-bus park failed! Rebooting...");
        restartT2CanSafely();
      }
    } else {
      T2CAN_SERIAL_PRINTF("[CAN A] MCP2515 ready (500 kbps, clk=%s)\n",
                    (MCP_CLOCK == MCP_16MHZ) ? "16MHz" :
                    (MCP_CLOCK == MCP_8MHZ)  ? "8MHz" : "20MHz");
    }
  }

  // ══ Init CAN B (TWAI) ══
  T2CAN_SERIAL_PRINTLN("[CAN B] Initializing TWAI...");
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
      (gpio_num_t)CAN_TX, (gpio_num_t)CAN_RX,
      canUsbPassive() ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 256;
  g.tx_queue_len = TWAI_TX_QUEUE_LEN;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  esp_err_t err1 = twai_driver_install(&g, &t, &f);
  esp_err_t err2 = twai_start();
  T2CAN_SERIAL_PRINTF("[CAN B] TWAI: %s / %s\n", esp_err_to_name(err1), esp_err_to_name(err2));

  if (err1 != ESP_OK || err2 != ESP_OK) {
    T2CAN_SERIAL_PRINTLN("[CAN B] TWAI init failed! Rebooting...");
    restartT2CanSafely();
  }

  uint32_t alerts_to_enable = TWAI_ALERT_TX_FAILED | TWAI_ALERT_ERR_PASS |
                              TWAI_ALERT_BUS_ERROR | TWAI_ALERT_BUS_OFF |
                              TWAI_ALERT_RX_DATA | TWAI_ALERT_RX_QUEUE_FULL;
  if (twai_reconfigure_alerts(alerts_to_enable, NULL) == ESP_OK) {
    T2CAN_SERIAL_PRINTLN("[CAN B] TWAI alerts configured");
  }

  canTwaiResetErrorAlertWindow();
  canInitTime = millis();
  twaiReady = true;
  bootCaptureMarkOnce(&bootCapCanInitDoneMs);

  // Start CAN tasks immediately after both controllers are ready/running.
  // 单 CAN 模式：CAN A 缺席 → 不创建 CAN A 采集任务。
  if (!activeCanAAbsent()) {
    BaseType_t retMcp = xTaskCreatePinnedToCore(canTaskMcp, "canA", 8192, nullptr, 5, &canTaskMcpHandle, 1);
    if (retMcp != pdPASS) {
      T2CAN_SERIAL_PRINTF("CAN A task creation failed: %d\n", retMcp);
      restartT2CanSafely();
    }
  } else {
    T2CAN_SERIAL_PRINTLN("[CAN A] absent-bus mode: CAN A RX task not started");
  }

  BaseType_t retTwai = xTaskCreatePinnedToCore(canTaskTwai, "canB", 8192, nullptr, 4, &canTaskTwaiHandle, 1);
  if (retTwai != pdPASS) {
    T2CAN_SERIAL_PRINTF("CAN B task creation failed: %d\n", retTwai);
    restartT2CanSafely();
  }
  bootCaptureMarkOnce(&bootCapCanTasksStartedMs);

  BaseType_t retSup = xTaskCreatePinnedToCore(canSupervisorTask, "canSup", 6144, nullptr, 3, &canSupervisorHandle, 0);
  if (retSup != pdPASS) {
    T2CAN_SERIAL_PRINTF("CAN supervisor task creation failed: %d\n", retSup);
    restartT2CanSafely();
  }

  T2CAN_SERIAL_PRINTF("[BOOT] CAN RX tasks started at %lu ms\n", (unsigned long)(millis() - bootTime));

  // Start Wi-Fi/web after the CAN receive path is live.
  BaseType_t retWeb = xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 1, &webTaskHandle, 0);
  if (retWeb != pdPASS) {
    T2CAN_SERIAL_PRINTF("Web task creation failed: %d\n", retWeb);
    restartT2CanSafely();
  }

  // S3XY BLE task runs independently on core 0. If Bluetooth Master is OFF it
  // never initializes BLEDevice at all. If ON, the mapper remains lazy with no
  // saved target and auto-initializes for saved targets or explicit commands.
  if (s3xyBluetoothEnabled) {
    BaseType_t retS3xy = xTaskCreatePinnedToCore(s3xyMapperTask, "s3xyMap", 8192, nullptr, 1, &s3xyTaskHandle, 0);
    if (retS3xy != pdPASS) {
      T2CAN_SERIAL_PRINTF("S3XY mapper task creation failed: %d\n", retS3xy);
      // Mapping is diagnostic only; do not reboot or disturb proven CAN logic.
    }
  } else {
    s3xyTaskHandle = nullptr;
    T2CAN_SERIAL_PRINTLN("S3XY: OFF · BLE task not started");
  }

  T2CAN_SERIAL_PRINTLN("BOOT OK");
  // CAN init, the RX path, the supervisor and the web task are all live: this
  // image is doing real work, so the rollback guard may confirm it.
  otaRollbackMarkBootHealthy();
  canUsbStartTask();
  __atomic_fetch_add(&canUsbControllerEpoch, 1U, __ATOMIC_RELAXED);
}

void loop() {
  otaRollbackTick();
#if T2CAN_SERIAL_DIAGNOSTICS
  static unsigned long lastBeatLog = 0;
  static uint32_t loopBeat = 0;
  loopBeat++;
  const unsigned long now = millis();

  if (now - lastBeatLog >= 5000) {
    lastBeatLog = now;
    const unsigned long canAgeMs = (lastCanFrameMs == 0) ? 999999 : (now - lastCanFrameMs);
    Serial.printf(
      "[BEAT] uptime=%lu loop=%lu canBeat=%lu canRxTotal=%lu webBeat=%lu canFrames=%lu canAgeMs=%lu mcpTxOk=%lu mcpTxFail=%lu sumTxOk=%lu sumTxFail=%lu heap=%u\n",
      now / 1000,
      (unsigned long)loopBeat,
      (unsigned long)canBeat,
      (unsigned long)canRxTotal(),
      (unsigned long)webBeat,
      (unsigned long)canRxTotal(),
      canAgeMs,
      (unsigned long)mcpTxOk,
      (unsigned long)mcpTxFail,
      (unsigned long)sumTxOk,
      (unsigned long)sumTxFail,
      ESP.getFreeHeap()
    );
  }
#endif
  vTaskDelay(pdMS_TO_TICKS(1000));
}
