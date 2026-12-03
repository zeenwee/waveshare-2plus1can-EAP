#pragma once

// CAN TASKS / RECOVERY SUPERVISOR
// Kept in the same translation unit to preserve proven runtime behavior.

// ═══════════════════════════════════════════════════════════════
// CAN TASKS
// ═══════════════════════════════════════════════════════════════

// Recovery invalidates only observations owned by the controller that reset.
// A new global epoch still cancels in-flight TX, while freshness for an
// unaffected, physically-live bus may cross the local recovery boundary.
static uint8_t canPhysicalFreshMaskNow(uint32_t now) {
  uint8_t mask = SUMMON_BUS_NONE;
  const uint32_t lastA = lastCanAFrameMs;
  const uint32_t lastB = lastCanBFrameMs;
  if (lastA != 0 && (uint32_t)(now - lastA) <= RECOVERY_BUS_FRESH_MS)
    mask = (uint8_t)(mask | SUMMON_BUS_A);
  if (lastB != 0 && (uint32_t)(now - lastB) <= RECOVERY_BUS_FRESH_MS)
    mask = (uint8_t)(mask | SUMMON_BUS_B);
  return mask;
}

static void invalidateCanTxStateInternal(uint8_t invalidatedBusMask) {
  const uint32_t now = (uint32_t)millis();
  const uint8_t physicalFreshMask = canPhysicalFreshMaskNow(now);
  const bool barrierLocked = canTxBarrierMutex &&
                             xSemaphoreTake(canTxBarrierMutex, portMAX_DELAY) == pdTRUE;
  if (barrierLocked) {
    if (invalidatedBusMask & SUMMON_BUS_A) canTxLastValidAUs = 0;
    if (invalidatedBusMask & SUMMON_BUS_B) canTxLastValidBUs = 0;
    const uint8_t preserved = canTxPreservedFreshMaskPure(
        canTxBarrierState.freshMask, invalidatedBusMask, physicalFreshMask);
    canTxBarrierInvalidatePreservePure(canTxBarrierState, preserved);
    __atomic_store_n(&canTxFreshMaskFast, preserved, __ATOMIC_RELEASE);
  }

  const SummonRoutePure route = activeSummonRoute();
  const SummonInvalidationPure inv =
      summonInvalidationPure(route, invalidatedBusMask);

  portENTER_CRITICAL(&stateMux);
  if (inv.invalidateDas || inv.invalidateTemplate) {
    r79ApGateSession = {};
    __atomic_add_fetch(&r79ApGateGeneration, 1u, __ATOMIC_ACQ_REL);
  }
  if (inv.invalidateDas) {
    gateAPActive = false;
    gateNOAActive = false;
    dasAutopilotStateValid = false;
    dasAutopilotState4 = 0xFF;
    dasAutoLaneChangeState = 0xFF;
    dasAutoLaneChangeStateValid = false;
    lastDASStatusMillis = 0;
  }
  if (inv.invalidateGear) {
    // Recovery clears fresh gear evidence. v3.6 R79 remains default-on until
    // a new valid D/R + manual state positively proves manual driving.
    gateParked = true;
    lastAca = false;
    acaValid = false;
    lastAcaMillis = 0;
    last280Millis = 0;
    gear118State = -1;
    gear186State = -1;
    gear118Raw = TESLA_GEAR_INVALID;
    gear186Raw = TESLA_GEAR_INVALID;
    gear118Ms = 0;
    gear186Ms = 0;
    summonGearSource = SUMMON_GEAR_NONE;
    summonGearObservedMs = 0;
  }
  if (inv.invalidateSpr) {
    sprSeen = false;
    sprValid = false;
    lastSprRaw = 0;
    lastSprMillis = 0;
  }
  if (inv.invalidateGear || inv.invalidateSpr) {
    gateSummoning = false;
  }
  if (inv.invalidateGear || inv.invalidateDas) {
    // Recovery of the signals that prove manual driving fails R79 back ON.
    r79ManualSuppression = {};
  }
  // Keep Summon monitor and the R79 manual latch coherent after source reset.
  refreshSummonDerivedStateLocked(now, barrierLocked);
  portEXIT_CRITICAL(&stateMux);

  if (inv.invalidateDas) {
    portENTER_CRITICAL(&nagTsl9Mux);
    nagTsl9State = {};
    portEXIT_CRITICAL(&nagTsl9Mux);
  }

  if (inv.invalidateTemplate) {
    portENTER_CRITICAL(&r79LabMux);
    r79LabStockValid = false;
    r79LabLastStockMs = 0;
    r79FixedQuietState = {};
    r79Mode2DelayedState = {};
    r79RetryPending = false;
    r79RetryIndex = 0;
    r79RetryOriginKind = R79LAB_TX_NONE;
    r79RetryDueMs = 0;
    r79RetryGeneration = 0u;
    r79LabLastTxValid = false;
    memset(r79LabLastStockRaw, 0, sizeof(r79LabLastStockRaw));
    portEXIT_CRITICAL(&r79LabMux);
  }
  // Keep an owned CENTER cleanup pending across controller recovery. The
  // scheduler will retry only after a fresh route-local MUX1 template arrives.
  tsl9InputRequestCancel(TSL9_INPUT_FAILURE_CAN_UNAVAILABLE_PURE, true);
  continuousApResetForEpoch(barrierLocked ? canTxBarrierState.epoch : 0u);
  driverWindowLabResetRuntimeUnderTxBarrier();
  preheatRuntimeResetUnderTxBarrier();

  // These transient feature requests are inexpensive to restart and are cleared
  // at either controller recovery so they cannot cross a changed CAN epoch.
  portENTER_CRITICAL(&blinkAMux);
  autoBlinkerNoaSessionResetPure(autoBlinkerNoaSessionState);
  autoBlinkerCancelPauseResetPure(autoBlinkerCancelPauseState);
  autoBlinkerClearPendingLocked();
  oneShotTurn = STALK_IDLE;
  oneShotDirect = false;
  oneShotSource = BLINKER_TX_SOURCE_NONE_PURE;
  oneShotUntil = 0;
  oneShotReleaseAt = 0;
  blinkerTxRequestState = {};
  activeTurn = STALK_IDLE;
  lastReqDir = 0;
  autoRequestLastSeenMs = 0;
  autoRetryCount = 0;
  visualBehaviorType = 0;
  visualDebugLastMs = 0;
  seen249 = false;
  modelS238Valid = false;
  modelS238LastMs = 0;
  realDlc = 0;
  cksumSelfTest = false;
  memset(realRaw249, 0, sizeof(realRaw249));
  portEXIT_CRITICAL(&blinkAMux);

  portENTER_CRITICAL(&ulcSnoozeMux);
  ulcSnoozePending = false;
  ulcSnoozeExpireMs = 0;
  portEXIT_CRITICAL(&ulcSnoozeMux);

  portENTER_CRITICAL(&s3xyMux);
  s3xyClearPendingActionsLocked(S3XY_PENDING_CAN_RECOVERY);
  portEXIT_CRITICAL(&s3xyMux);

  portENTER_CRITICAL(&pedalMapMux);
  pedalMapStockValid = false;
  pedalMapStockDataValid = false;
  pedalMapStockRaw = PEDAL_MAP_RAW_STOCK;
  pedalMapStockMs = 0;
  memset(pedalMapStockData, 0, sizeof(pedalMapStockData));
  // Keep the user-selected drive-session target across a transient CAN
  // recovery. The next fresh 0x334 re-establishes the template; confirmed
  // Park, explicit STOCK, or reboot owns session release.
  portEXIT_CRITICAL(&pedalMapMux);

  if ((invalidatedBusMask & SUMMON_BUS_A) != 0) {
    portENTER_CRITICAL(&autoLc293Mux);
    uiAutoLaneChangeStockAValid = false;
    uiAutoLaneChangeStockAMs = 0;
    portEXIT_CRITICAL(&autoLc293Mux);
  }
  if ((invalidatedBusMask & SUMMON_BUS_B) != 0) {
    portENTER_CRITICAL(&autoLc293Mux);
    uiAutoLaneChangeStockBValid = false;
    uiAutoLaneChangeStockBMs = 0;
    portEXIT_CRITICAL(&autoLc293Mux);
  }
  if ((invalidatedBusMask & (activeProfileIsModelS2017() ? SUMMON_BUS_A : SUMMON_BUS_B)) != 0) {
    portENTER_CRITICAL(&lab3f8Mux);
    if (activeProfileIsModelS2017()) lab3f8CanBValid = false;
    uiDriverAssistLastRxMs = 0;
    uiUlcBlindSpotConfig = 0;
    uiAlcOffHighwayEnable = false;
    portEXIT_CRITICAL(&lab3f8Mux);
  }

  if ((invalidatedBusMask & SUMMON_BUS_B) != 0) {
    portENTER_CRITICAL(&fsdLabMux);
    fsdLabSignals[0].stockValid = fsdLabSignals[1].stockValid = false;
    portEXIT_CRITICAL(&fsdLabMux);
  }
  if (barrierLocked) xSemaphoreGive(canTxBarrierMutex);
}

static void invalidateNagPartySpeedState() {
  portENTER_CRITICAL(&nagCtxMux);
  nagCtx.vehicleSpeedRaw = 0;
  nagCtx.vehicleSpeedValid = false;
  nagCtx.lastVehicleSpeedMs = 0;
  portEXIT_CRITICAL(&nagCtxMux);
}

static void invalidateCanTxStateForCanARecovery() {
  invalidateNagPartySpeedState();
  invalidateCanTxStateInternal(SUMMON_BUS_A);
  if (nagTsl9Body39BSelected()) {
    portENTER_CRITICAL(&nagTsl9Mux);
    nagTsl9State = {};
    portEXIT_CRITICAL(&nagTsl9Mux);
  }
  nagExactEchoReset();
  nagHumanRuntimeReset(true);
}

static void invalidateCanTxStateForCanBRecovery() {
  const bool invalidatesNagGate = activeProfileNagGateDependsOnCanB();
  invalidateCanTxStateInternal(SUMMON_BUS_B);
  if (invalidatesNagGate) {
    nagExactEchoReset();
    nagHumanRuntimeReset(true);
  }
}

static void invalidateCanTxStateForFullRecovery() {
  invalidateNagPartySpeedState();
  invalidateCanTxStateInternal(SUMMON_BUS_BOTH);
  nagExactEchoReset();
  nagHumanRuntimeReset(true);
}

static void recordTwaiBusOffSnapshot(const twai_status_info_t &st, uint32_t now) {
  CanTwaiRecoverySnapshot snap = {};
  snap.valid = true;
  snap.state = (uint8_t)st.state;
  snap.capturedMs = now;
  const uint32_t lastB = lastCanBFrameMs;
  snap.rxGapMs = lastB ? (uint32_t)(now - lastB) : 0;
  snap.msgsToTx = st.msgs_to_tx;
  snap.msgsToRx = st.msgs_to_rx;
  snap.txErrorCounter = st.tx_error_counter;
  snap.rxErrorCounter = st.rx_error_counter;
  snap.txFailedCount = st.tx_failed_count;
  snap.rxMissedCount = st.rx_missed_count;
  snap.rxOverrunCount = st.rx_overrun_count;
  snap.arbLostCount = st.arb_lost_count;
  snap.busErrorCount = st.bus_error_count;
  portENTER_CRITICAL(&canRecoveryMux);
  if (canTwaiBusOffAlertEvidence.valid) {
    snap.alertSeenMask = canTwaiBusOffAlertEvidence.seenMask;
    snap.alertBatchMask = canTwaiBusOffAlertEvidence.batchMask;
    snap.txFailedAlertAgeMs = canTwaiBusOffAlertEvidence.txFailedAgeMs;
    snap.errPassAlertAgeMs = canTwaiBusOffAlertEvidence.errPassAgeMs;
    snap.busErrorAlertAgeMs = canTwaiBusOffAlertEvidence.busErrorAgeMs;
  }
  canTwaiLastBusOffSnapshot = snap;
  portEXIT_CRITICAL(&canRecoveryMux);
}

static void canTwaiResetErrorAlertWindow() {
  portENTER_CRITICAL(&canRecoveryMux);
  canTwaiErrorAlertWindow = {};
  portEXIT_CRITICAL(&canRecoveryMux);
}

static void canTwaiObserveErrorAlerts(uint32_t errorMask, bool busOff,
                                      uint32_t now) {
  portENTER_CRITICAL(&canRecoveryMux);
  canTwaiErrorAlertWindow.seenMask |= errorMask;
  if (errorMask & TWAI_ALERT_TX_FAILED)
    canTwaiErrorAlertWindow.lastTxFailedMs = now;
  if (errorMask & TWAI_ALERT_ERR_PASS)
    canTwaiErrorAlertWindow.lastErrPassMs = now;
  if (errorMask & TWAI_ALERT_BUS_ERROR)
    canTwaiErrorAlertWindow.lastBusErrorMs = now;
  if (busOff) {
    canTwaiBusOffAlertEvidence.valid = true;
    canTwaiBusOffAlertEvidence.seenMask = canTwaiErrorAlertWindow.seenMask;
    canTwaiBusOffAlertEvidence.batchMask = errorMask;
    canTwaiBusOffAlertEvidence.txFailedAgeMs =
        (canTwaiErrorAlertWindow.seenMask & TWAI_ALERT_TX_FAILED)
            ? (uint32_t)(now - canTwaiErrorAlertWindow.lastTxFailedMs)
            : 999999UL;
    canTwaiBusOffAlertEvidence.errPassAgeMs =
        (canTwaiErrorAlertWindow.seenMask & TWAI_ALERT_ERR_PASS)
            ? (uint32_t)(now - canTwaiErrorAlertWindow.lastErrPassMs)
            : 999999UL;
    canTwaiBusOffAlertEvidence.busErrorAgeMs =
        (canTwaiErrorAlertWindow.seenMask & TWAI_ALERT_BUS_ERROR)
            ? (uint32_t)(now - canTwaiErrorAlertWindow.lastBusErrorMs)
            : 999999UL;
  }
  portEXIT_CRITICAL(&canRecoveryMux);
}

static void canBTraceFreezeBusOff(uint32_t now) {
  portENTER_CRITICAL(&canBTxTraceMux);
  const uint8_t count = canBTxTraceLiveCount;
  const uint8_t start = (uint8_t)((canBTxTraceLiveHead + CAN_B_TX_TRACE_CAPACITY - count) % CAN_B_TX_TRACE_CAPACITY);
  for (uint8_t i = 0; i < count; i++)
    canBTxTraceFrozen[i] = canBTxTraceLive[(uint8_t)((start + i) % CAN_B_TX_TRACE_CAPACITY)];
  for (uint8_t i = count; i < CAN_B_TX_TRACE_CAPACITY; i++) canBTxTraceFrozen[i] = {};
  canBTxTraceFrozenCount = count;
  canBTxTraceFrozenMs = now;
  canBTxTraceFrozenBusOffOrdinal = canTwaiBusOffCount + 1U;
  portEXIT_CRITICAL(&canBTxTraceMux);
}

static void canATraceFreezeBusOff(uint32_t now, uint8_t eflg, uint8_t txFailConsecutive) {
  uint32_t overflowCount = 0, overflowLastMs = 0;
  uint8_t overflowFlags = 0;
  mcpRxOverflowSnapshot(overflowCount, overflowLastMs, overflowFlags);
  (void)overflowLastMs;
  (void)overflowFlags;
  const uint32_t ordinal = __atomic_add_fetch(&canAMcpBusOffCount, 1U, __ATOMIC_RELAXED);
  const uint32_t lastA = lastCanAFrameMs;

  portENTER_CRITICAL(&canATxTraceMux);
  const uint8_t count = canATxTraceLiveCount;
  const uint8_t start = (uint8_t)((canATxTraceLiveHead + CAN_A_TX_TRACE_CAPACITY - count) % CAN_A_TX_TRACE_CAPACITY);
  for (uint8_t i = 0; i < count; i++)
    canATxTraceFrozen[i] = canATxTraceLive[(uint8_t)((start + i) % CAN_A_TX_TRACE_CAPACITY)];
  for (uint8_t i = count; i < CAN_A_TX_TRACE_CAPACITY; i++) canATxTraceFrozen[i] = {};
  canATxTraceFrozenCount = count;
  canATxTraceFrozenMs = now;
  canATxTraceFrozenBusOffOrdinal = ordinal;
  canALastBusOffSnapshot.valid = true;
  canALastBusOffSnapshot.capturedMs = now;
  canALastBusOffSnapshot.eflg = eflg;
  canALastBusOffSnapshot.txFailConsecutive = txFailConsecutive;
  canALastBusOffSnapshot.rxAgeMs = lastA ? (uint32_t)(now - lastA) : 0;
  canALastBusOffSnapshot.rxOverflowCount = overflowCount;
  canALastBusOffSnapshot.txOk = mcpTxOk;
  canALastBusOffSnapshot.txFail = mcpTxFail;
  portEXIT_CRITICAL(&canATxTraceMux);
  canBusOffPersistenceMarkDirty(CAN_BUS_OFF_BUS_A_PURE);
}

// Initialize the MCP2515 and publish readiness only after every stage succeeds.
// All setup/recovery paths use the same checked sequence and MCP_CLOCK.
static bool mcpInitChecked() {
  mcpReady = false;
  const MCP2515::ERROR resetErr = Can_A.reset();
  delay(2); // conservative margin beyond MCP2515 128-cycle oscillator startup
  const MCP2515::ERROR rateErr = (resetErr == MCP2515::ERROR_OK)
                                   ? Can_A.setBitrate(CAN_500KBPS, MCP_CLOCK)
                                   : resetErr;
  const MCP2515::ERROR modeErr = (rateErr == MCP2515::ERROR_OK)
                                   ? (canUsbPassive() ? Can_A.setListenOnlyMode() : Can_A.setNormalMode())
                                   : rateErr;
  const bool ok = resetErr == MCP2515::ERROR_OK &&
                  rateErr == MCP2515::ERROR_OK &&
                  modeErr == MCP2515::ERROR_OK;
  mcpReady = ok;
  if (ok) {
    mcpTxFailConsecutive = 0;
    mcpState = 0;
  } else {
    mcpState = 2;
    T2CAN_SERIAL_PRINTF("[CAN A] init failed: reset=%d bitrate=%d mode=%d\n",
                  (int)resetErr, (int)rateErr, (int)modeErr);
  }
  return ok;
}

static bool mcpReinit() {
  return mcpInitChecked();
}

static void canTwaiHandleAlerts() {
  uint32_t twaiAlerts = 0;
  if (twai_read_alerts(&twaiAlerts, 0) != ESP_OK || twaiAlerts == 0) return;
  const uint32_t errorAlerts = twaiAlerts &
      (TWAI_ALERT_TX_FAILED | TWAI_ALERT_ERR_PASS | TWAI_ALERT_BUS_ERROR);
  const bool busOff = (twaiAlerts & TWAI_ALERT_BUS_OFF) != 0;
  if (!(errorAlerts || busOff)) return;
  const uint32_t alertNow = (uint32_t)millis();
  canTwaiObserveErrorAlerts(errorAlerts, busOff, alertNow);
  if (busOff) {
    twai_status_info_t alertSt = {};
    canBTraceFreezeBusOff(alertNow);
    if (twai_get_status_info(&alertSt) == ESP_OK)
      recordTwaiBusOffSnapshot(alertSt, alertNow);
  }
}

static void canTaskMcp(void* arg) {
  T2CAN_SERIAL_PRINTLN("[CAN A] MCP2515 task started");
  canTaskDiagnosticsResetPure(canTaskMcpDiagnostics);
  for (;;) {
    const uint32_t loopStartMs = (uint32_t)millis();
    canTaskMcpHeartbeatMs = loopStartMs;
    canTaskDiagnosticsHeartbeatPure(canTaskMcpDiagnostics, loopStartMs,
                                    (uint32_t)micros());
    if ((canTaskStopToken() & 1U) || canMaintenanceActive()) {
      canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                       CAN_TASK_STAGE_QUIESCE,
                                       (uint32_t)millis());
      canWaitForTaskResume(canTaskMcpStopAck);
      continue;
    }
    // ── BOUNDED READ LOOP ──
    // Process each MCP2515 frame before reading the next. The 32-frame yield
    // budget and task priority remain unchanged; saved settings cannot batch RX.
    static constexpr uint8_t MCP_PREFETCH_CAPACITY = canARxReadBatchBudgetPure();
    const uint8_t readBatchBudget = canARxReadBatchBudgetPure();
    struct can_frame prefetched[MCP_PREFETCH_CAPACITY];
    uint32_t prefetchedRxMs[MCP_PREFETCH_CAPACITY];
    uint8_t processed = 0;
    bool noMoreFrames = false;
    canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                     CAN_TASK_STAGE_RECEIVE,
                                     (uint32_t)millis());
    while (processed < MCP_RX_BUDGET && !noMoreFrames) {
      const uint32_t countryRxEpoch = canTxEpochSnapshot();
      const int64_t batchStartUs = ws2chDualRxRequired ? esp_timer_get_time() : 0;
      uint8_t batch = 0;
      while (batch < readBatchBudget &&
             processed + batch < MCP_RX_BUDGET &&
             Can_A.readMessage(&prefetched[batch]) == MCP2515::ERROR_OK) {
        prefetchedRxMs[batch] = (uint32_t)millis();
        const struct can_frame &raw = prefetched[batch];
        if (ws2chDualRxRequired && !canUsbPassive() &&
            (raw.can_id & ~0x7FFUL) == 0 && raw.can_dlc > 0 && raw.can_dlc <= 8)
          canTxObservePhysicalRx(CAN_TX_FRESH_PARTY, countryRxEpoch, batchStartUs);
        canUsbObserve(0, raw.can_id & ((raw.can_id & 0x80000000UL) ? 0x1FFFFFFFUL : 0x7FFUL),
            ((raw.can_id & 0x80000000UL) ? 1 : 0) | ((raw.can_id & 0x40000000UL) ? 2 : 0),
            raw.can_dlc, raw.data);
        batch++;
      }
      if (batch == 0) break;
      noMoreFrames = batch < readBatchBudget;
      for (uint8_t bi = 0; bi < batch; ++bi) {
      canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                       CAN_TASK_STAGE_PROCESS,
                                       (uint32_t)millis());
      const struct can_frame &rxf = prefetched[bi];
      processed++;
      const uint32_t frameNow = (uint32_t)millis();
      lastCanAFrameMs = frameNow;
      mcpRxCount++;
      canRxObserve(CAN_RX_BUS_PARTY, frameNow);
      if ((rxf.can_id & 0xC0000000UL) == 0) preheatRuntimeIngestCanA(rxf);
      if (canUsbPassive()) continue;
      // All downstream Model YL decoders and TX decisions expect standard
      // 11-bit DATA frames. Aggregate telemetry still counts rejected frames.
      if ((rxf.can_id & 0xC0000000UL) != 0) continue;
      const uint16_t partyId = (uint16_t)(rxf.can_id & 0x7FF);
      if (!activeProfileIsModelS2017()) continuousApObserveStock(0, partyId, rxf.data, rxf.can_dlc, countryRxEpoch, prefetchedRxMs[bi]);
      if (activeProfileIsModelS2017() && partyId == 0x045u && rxf.can_dlc == 8u)
        tsl9ModelSObserveRightStock(0u, rxf.data, rxf.can_dlc);
      canTxMarkFresh(CAN_TX_FRESH_PARTY); // physical CAN A fresh in this recovery epoch
      bootCaptureObservePartyFrame(partyId, rxf.can_dlc, rxf.data);
      researchCaptureObserveParty(partyId, rxf.can_dlc, rxf.data);
      driverMonitorCaptureObserve(DRIVER_MONITOR_BUS_A, partyId, rxf.can_dlc, rxf.data);
      if (partyId == (activeProfileIsModelS2017() ? 0x218u : UI_CHASSIS_CONTROL_ID) && rxf.can_dlc >= 8)
        uiAutoLaneChangeObserveAndInjectCanA(rxf);
      if (activeProfileUsesYlTopology() && partyId == 0x331u && rxf.can_dlc == 8u) {
        twai_message_t stock = {}; // Payload container; Restore TX uses CAN A.
        stock.identifier = 0x331u;
        stock.data_length_code = 8u;
        memcpy(stock.data, rxf.data, 8u);
        doInjectTlsscRestore(stock);
      }
      if (partyId == 0x7FF && rxf.can_dlc == 8)
        countryOverrideObserve7ffCanA(rxf, countryRxEpoch);
      if (partyId == 0x238 && rxf.can_dlc == 8)
        countryOverrideObserve238CanA(rxf, countryRxEpoch);
      if (activeProfileIsModelS2017() && partyId == 0x3E8u && rxf.can_dlc == 8u) {
        twai_message_t stock = {}; // Payload container only; TX remains on CAN A.
        stock.identifier = 0x3E8u;
        stock.data_length_code = 8u;
        memcpy(stock.data, rxf.data, 8u);
        handle1016(stock.data, 8u);
        lab3f8FrameRxMs = prefetchedRxMs[bi];
        lab3f8FrameRxEpoch = countryRxEpoch;
        injectDriverAssistControl(stock);
      }
      if (activeProfileIsModelS2017() && partyId == 0x045u && rxf.can_dlc == 8u)
        handle249OnCanA(rxf.data, rxf.can_dlc);
      if (activeProfileIsModelS2017() && partyId == 0x3EEu && rxf.can_dlc == 8u) {
        // Reuse payload policies; all 3EE transmit helpers select physical CAN A.
        twai_message_t stock = {};
        stock.identifier = partyId;
        stock.data_length_code = 8u;
        memcpy(stock.data, rxf.data, 8u);
        const uint8_t mux = readMuxID(stock.data);
        if (mux == 1u)
          visionControlCacheStock(VISION_CONTROL_CHASSIS_PURE, stock.data, countryRxEpoch, prefetchedRxMs[bi]);
        const bool claimed = r79ProcessStockFrame(stock, mux, frameNow);
        if (mux == 1u) {
          r79LabObserve3fdMux1(stock.data, 8u);
          const bool ulcClaimed = injectUlcSnooze3fdMux1(stock);
          visionControlObserveStock(stock, countryRxEpoch, claimed || ulcClaimed, prefetchedRxMs[bi]);
        } else if (mux == 0u) injectTLSSC(stock);
      }
      if (!activeProfileIsModelS2017() && partyId == 0x3FD && rxf.can_dlc == 8)
        visionControlObserveBody(rxf, countryRxEpoch, prefetchedRxMs[bi]);
      if (activeCanAIsParty()) {
        // Party CAN on CAN A: Nag Killer is topology-gated. Keep YL-only
        // DAS/Summon/visual-debug behavior explicitly model-gated so selecting
        // Party + Chassis on Standard 3/Y cannot accidentally enable YL paths.
        nagProcessMcpFrame(rxf);
        if (activeProfileUsesYlTopology() && partyId == (activeProfileIsModelS2017() ? 0x249u : VISUAL_DEBUG_ID) && rxf.can_dlc >= 8) {
          visualBehaviorType = (uint8_t)readBitsLE(rxf.data, 56, 2);
          visualDebugRxCount++;
          visualDebugLastMs = frameNow;
          evaluateAutoBlinker();
        }
      } else if (activeCanAIsBody()) {
        // Standard 3/Y Body CAN: physical turn controls and front-interior
        // door-open switch used by the optional lane-change cancel action.
        if (nagTsl9Body39BSelected())
          (void)nagProcessTsl9Mcp(rxf);
        if (partyId == UI_POWERTRAIN_ID && rxf.can_dlc == 8 && activeProfilePedalMapSupported())
          handlePedalMap334OnCanA(rxf);
        if (partyId == LEFTSTALK_ID && rxf.can_dlc >= 3 && activeTurnSignalVariant == TURN_SIGNAL_STALK)
          handle249OnCanA(rxf.data, rxf.can_dlc);
        if (partyId == VCLEFT_SWITCH_ID && rxf.can_dlc >= 8 && activeTurnSignalVariant == TURN_SIGNAL_STALKLESS)
          handle3C2OnCanA(rxf);
        if (partyId == VCLEFT_SWITCH_ID && rxf.can_dlc >= 8 &&
            activeProfileTsl9InputOnBodyCanA()) {
          tsl9InputObserveCanA(rxf);
        }
        if (partyId == DOOR_SWITCH_ID && rxf.can_dlc >= 4)
          handle102LaneChangeCancel(rxf.data, rxf.can_dlc);
      }
      }
      canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                       CAN_TASK_STAGE_RECEIVE,
                                       (uint32_t)millis());
    }

    canARxDiagnosticsCompleteLoopPure(canARxDiagnostics, processed,
                                      MCP_RX_BUDGET);
    canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                     CAN_TASK_STAGE_SERVICE,
                                     (uint32_t)millis());
    if (activeProfileIsModelS2017()) r79TransportTick();
    continuousApService(ContApRoute::BodyA);
    tsl9InputServiceCanA();

    // ── STATUS CHECK / RECOVERY (1 Hz) ──
    canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                     CAN_TASK_STAGE_STATUS,
                                     (uint32_t)millis());
    unsigned long now = millis();
    if (now - lastMcpStatusMs >= 1000) {
      lastMcpStatusMs = now;

      // Read the REAL MCP2515 error flags (EFLG register).
      uint8_t eflg = Can_A.getErrorFlags();
      mcpLastErrorFlags = eflg;
      mcpLastErrorFlagsMs = (uint32_t)now;

      // 1) RX overflow: MUST be cleared, otherwise the controller stops
      //    receiving in this buffer and the Nag Killer appears frozen.
      if (eflg & (MCP2515::EFLG_RX0OVR | MCP2515::EFLG_RX1OVR)) {
        mcpRxOverflowObserve((uint32_t)now, eflg);
        canARxDiagnosticsObserveOverflowPure(
            canARxDiagnostics, (uint32_t)now, eflg,
            (eflg & MCP2515::EFLG_RX0OVR) != 0,
            (eflg & MCP2515::EFLG_RX1OVR) != 0);
        Can_A.clearRXnOVR();
        T2CAN_SERIAL_PRINTLN("[CAN A] RX overflow flags cleared");
      }

      // Driver enqueue failures are warnings. Only the controller can report bus-off.
      const uint8_t consecutive = mcpTxFailConsecutive;
      const bool busOff = (eflg & MCP2515::EFLG_TXBO) != 0;

      if (busOff) {
        const bool newlyObservedBusOff = mcpState != 2;
        if (newlyObservedBusOff) canATraceFreezeBusOff((uint32_t)now, eflg, consecutive);
        mcpState = 2; // BUS-OFF
        if (now - lastMcpRecoverMs > 3000) {
          lastMcpRecoverMs = now;
          T2CAN_SERIAL_PRINTF("[CAN A] MCP2515 bus-off (eflg=0x%02X txFailSeq=%u), reset...\n",
                        eflg, consecutive);
          invalidateCanTxStateForCanARecovery();
          if (!mcpReinit()) requestCanSubsystemRestart(CAN_SUP_HARD_STALE, CAN_REC_MCP_REINIT_FAIL);
        }
      } else if (consecutive > 0 || (eflg & (MCP2515::EFLG_TXWAR | MCP2515::EFLG_RXWAR))) {
        mcpState = 1; // Warning
      } else {
        mcpState = 0; // OK
      }
    }

    canTaskDiagnosticsEnterStagePure(canTaskMcpDiagnostics,
                                     CAN_TASK_STAGE_DELAY,
                                     (uint32_t)millis());
    canTaskDiagnosticsFinishLoopPure(canTaskMcpDiagnostics,
                                     (uint32_t)micros());
    vTaskDelay(1);
  }
}

static void canTaskTwai(void* arg) {
  T2CAN_SERIAL_PRINTLN("[CAN B] TWAI task started");
  unsigned long lastTwaiStatusMs = 0;
  unsigned long lastNoCanWarn = 0;
  uint32_t lastQueueStatusMs = 0;

  canTaskDiagnosticsResetPure(canTaskTwaiDiagnostics);
  for (;;) {
    const uint32_t loopStartMs = (uint32_t)millis();
    canTaskTwaiHeartbeatMs = loopStartMs;
    canTaskDiagnosticsHeartbeatPure(canTaskTwaiDiagnostics, loopStartMs,
                                    (uint32_t)micros());
    if ((canTaskStopToken() & 1U) || canMaintenanceActive()) {
      canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                       CAN_TASK_STAGE_QUIESCE,
                                       (uint32_t)millis());
      canWaitForTaskResume(canTaskTwaiStopAck);
      continue;
    }
    // Drain completion/error alerts before the potentially busy RX batch so
    // TX_SUCCESS observation latency stays bounded by one task loop.
    canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                     CAN_TASK_STAGE_ALERTS,
                                     (uint32_t)millis());
    canTwaiHandleAlerts();
    twai_message_t f;
    uint8_t rxBudget = 0;
    canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                     CAN_TASK_STAGE_RECEIVE,
                                     (uint32_t)millis());
    uint32_t countryRxEpoch = canTxEpochSnapshot();
    int64_t rxStartUs = ws2chDualRxRequired ? esp_timer_get_time() : 0;
    esp_err_t rxResult = twai_receive(&f, pdMS_TO_TICKS(2));
    uint32_t stockRxMs = (uint32_t)millis();
    while (rxBudget < TWAI_RX_DRAIN_BUDGET && rxResult == ESP_OK) {
      rxBudget++;
      if (ws2chDualRxRequired && !canUsbPassive() && !f.extd && !f.rtr &&
          f.identifier <= 0x7FFu && f.data_length_code > 0 && f.data_length_code <= 8)
        canTxObservePhysicalRx(CAN_TX_FRESH_VH, countryRxEpoch, rxStartUs);
      canUsbObserve(1, f.identifier, (f.extd ? 1 : 0) | (f.rtr ? 2 : 0),
                    f.data_length_code, f.data);
      canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                       CAN_TASK_STAGE_PROCESS,
                                       (uint32_t)millis());
      // v3.6d2 R79 fast path: this is deliberately before millis(), RX-gap
      // accounting, capture, and normal decoding. Preserve the existing d1
      // fail-open/manual-latch authorization policy inside the fast function.
      if (!activeProfileIsModelS2017() && !canUsbPassive() && !f.extd && !f.rtr)
        continuousApObserveStock(1, (uint16_t)f.identifier, f.data, f.data_length_code, countryRxEpoch, stockRxMs);
      bool mux1StockClaimed = false;
      if (!activeProfileIsModelS2017() && !canUsbPassive() && !f.extd && !f.rtr && f.identifier == 0x3FD && f.data_length_code >= 8) {
        const uint8_t timingMux = readMuxID(f.data);
        if (f.data_length_code == 8u && timingMux == 1u)
          visionControlCacheStock(VISION_CONTROL_CHASSIS_PURE, f.data, countryRxEpoch, stockRxMs);
        const uint32_t r79FrameNowMs = (uint32_t)millis();
        mux1StockClaimed = r79ProcessStockFrame(f, timingMux, r79FrameNowMs);
      }
      // Keep the supervisor heartbeat alive even under sustained CAN B traffic.
      const uint32_t frameNow = (uint32_t)millis();
      canTaskTwaiHeartbeatMs = frameNow;
      canTaskDiagnosticsPulsePure(canTaskTwaiDiagnostics, frameNow);
      const uint32_t previousCanBFrameMs = lastCanBFrameMs;
      if (previousCanBFrameMs != 0) {
        const uint32_t rxGapMs = (uint32_t)(frameNow - previousCanBFrameMs);
        canBLastRxGapMs = rxGapMs;
        if (rxGapMs > canBMaxRxGapMs) canBMaxRxGapMs = rxGapMs;
      }
      lastCanBFrameMs = frameNow;
      canRxObserve(CAN_RX_BUS_VH, frameNow);
      if (!f.extd && !f.rtr) preheatRuntimeIngestCanB(f);
      // Only standard 11-bit DATA frames may reach Tesla decoders or TX paths.
      if (!canUsbPassive() && !f.extd && !f.rtr) {
        canTxMarkFresh(CAN_TX_FRESH_VH);
        // Party traffic on the TWAI slot: the single-bus Party layout runs the
        // NAG engine from CAN B instead of CAN A.
        if (activeCanBIsParty()) nagProcessTwaiFrame(f);
        bootCaptureObserveVhFrame(f.identifier, f.data_length_code);
        researchCaptureObserveVh((uint16_t)f.identifier, f.data_length_code, f.data);
        driverMonitorCaptureObserve(DRIVER_MONITOR_BUS_B, (uint16_t)f.identifier, f.data_length_code, f.data);
        switch (f.identifier) {
        case UI_CHASSIS_CONTROL_ID:
          uiAutoLaneChangeObserveAndInjectCanB(f);
          break;
        case UI_POWERTRAIN_ID:
          // Model Y L carries the pedal-map frame on VH / CAN B. Standard 3/Y
          // Body+Chassis uses the CAN-A Body copy instead and must ignore any
          // numeric 0x334 that happens to exist on Chassis CAN.
          if (activeProfileUsesYlTopology() && activeProfilePedalMapSupported()) handlePedalMap334OnCanB(f);
          break;
        case LEFTSTALK_ID:
          if (activeProfileIsYl() && activeTurnSignalVariant == TURN_SIGNAL_STALK && f.data_length_code >= 3)
            handle249OnCanB(f.data, f.data_length_code);
          break;
        case VCLEFT_SWITCH_ID:
          if (activeProfileIsYl() && f.data_length_code >= 8)
            handleDriverWindowLab3C2CanB(f);
          if (activeProfileTsl9InputSupported() &&
              !activeProfileTsl9InputOnBodyCanA() && f.data_length_code >= 8) {
            tsl9InputObserveCanB(f);
          }
          break;
        case DOOR_SWITCH_ID:
          if (activeProfileUsesYlTopology() && f.data_length_code >= 4)
            handle102LaneChangeCancel(f.data, f.data_length_code);
          break;
        case VISUAL_DEBUG_ID:
          if (activeCanBIsChassis() && f.data_length_code >= 8) {
            visualBehaviorType = (uint8_t)readBitsLE(f.data, 56, 2);
            visualDebugRxCount++;
            visualDebugLastMs = frameNow;
            if (activeProfileAdvancedEapSupported()) evaluateAutoBlinker();
          }
          break;
        case 280:
          if (activeCanBIsChassis() && f.data_length_code >= 7) handle280(f.data);
          break;
        case 390:
          if (activeCanBIsChassis() && f.data_length_code >= 8) handle390(f.data);
          break;
        case 921:
          if (activeCanBIsChassis() && f.data_length_code >= 6) {
            (void)nagProcessTsl9Twai399(f);
            handle921(f.data, f.data_length_code);
          }
          break;
        case 0x331:
          if (activeCanBIsChassis()) {
            doInjectTlsscRestore(f);
            // TLSSC 0x331 补发：记录车端在发 + 缓存补丁后载荷（只写 RAM）。
            // 关着 TLSSC restore 也缓存，开启时不会白等一轮上电。
            tlsNrObserve331(f);
          }
          break;
        // Model YL/public-DBC reference: UI_driverAssistMapData road context.
        case 0x238:
          if (activeProfileIsModelS2017() && f.data_length_code == 8u)
            tsl9ModelSObserveRightStock(1u, f.data, f.data_length_code);
          if (activeProfileIsModelS2017() && activeTurnSignalVariant == TURN_SIGNAL_STALK)
            handleModelS238OnCanB(f.data, f.data_length_code);
          if (f.data_length_code >= 5) handleRoadContext238(f.data, f.data_length_code);
          countryOverrideObserve238CanB(f, countryRxEpoch);
          break;
        case 0x7FF:
          countryOverrideObserve7ffCanB(f, countryRxEpoch);
          break;

        // 1016 (SPR) is read on CAN B for both models.
        case DRIVER_ASSIST_ID:
          if (activeProfileIsModelS2017()) break;
          // Always retain stock telemetry before applying the production/research overlay.
          handle1016(f.data, f.data_length_code);
          lab3f8FrameRxMs = stockRxMs;
          lab3f8FrameRxEpoch = countryRxEpoch;
          injectDriverAssistControl(f);
          break;
        case 1021:
          if (!activeProfileIsModelS2017() && f.data_length_code >= 8) {
            uint8_t mux = readMuxID(f.data);
            if (mux == 1) {
              r79LabObserve3fdMux1(f.data, f.data_length_code);
              const bool ulcCloneClaimed = injectUlcSnooze3fdMux1(f);
              visionControlObserveStock(f, countryRxEpoch, mux1StockClaimed || ulcCloneClaimed, stockRxMs);
            } else if (mux == 0) injectTLSSC(f);
            else if (mux == 2) fsdLabEchoMux2(f, countryRxEpoch);
          }
          break;

        default:
          break;
        }
      }
      canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                       CAN_TASK_STAGE_RECEIVE,
                                       (uint32_t)millis());
      countryRxEpoch = canTxEpochSnapshot();
      rxStartUs = ws2chDualRxRequired ? esp_timer_get_time() : 0;
      rxResult = rxBudget < TWAI_RX_DRAIN_BUDGET ? twai_receive(&f, 0) : ESP_ERR_TIMEOUT;
      stockRxMs = (uint32_t)millis();
    }

    // Refresh Summon evidence before R79 retry/periodic servicing. The 5 s
    // V2.6 PARK fallback remains gate-compatible, but d1 queue priority uses
    // fresh real gear rather than gateParked.
    canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                     CAN_TASK_STAGE_SERVICE,
                                     (uint32_t)millis());
    // TLSSC 0x331 补发优先：放在 R79/AP/TSL9 注入之前，先拿屏障、先入队，
    // 保证车机启动读 DAS 配置的总线上有 SELF_DRIVING 的 0x331。
    //
    // 单 CAN 模式：CAN A 缺席 → 在 TX 屏障里把 CAN A 记为「已新鲜」。
    // 这样 CAN_TX_FRESH_BOTH 的门槛（例如 doInjectTlsscRestore 的 0x331
    // 注入）实际只要求 CAN B 有活帧，与 tlssc_replay 的 VH-only 屏障一致。
    // canTxMarkFresh 内部有原子快速路径，已置位时几乎零开销；
    // 每次恢复失效屏障后，下一轮服务会重新补上这一位。
    //
    // 只有本板真的带 MCP2515 时才需要这个补偿：单总线 Party 板根本没有
    // CAN A，它不代标任何位，于是要求两路都新鲜的注入会被正确挡住。
    if (activeCanAAbsent() && MCP2515_PRESENT) canTxMarkFresh(CAN_TX_FRESH_PARTY);
    tlsNrTick();
    refreshSummonState();
    driverWindowLabServiceTick();
    preheatRuntimeTick();
    if (!activeProfileIsModelS2017()) r79TransportTick();
    // R79 immediate/retry/periodic work always gets first access to the CAN-B
    // TX queue. TSL9 input assistance is intentionally lower priority.
    continuousApService(ContApRoute::ChassisB);
    tsl9InputServiceCanB();
    const uint32_t captureNow = (uint32_t)millis();
    researchCaptureTick(captureNow);
    driverMonitorCaptureTick(captureNow);
    const uint32_t queueNow = (uint32_t)millis();
    if ((uint32_t)(queueNow - lastQueueStatusMs) >= TWAI_QUEUE_TELEMETRY_PERIOD_MS) {
      lastQueueStatusMs = queueNow;
      twaiReadQueueStatus();
    }
    blinkATxTick();

    // Read alerts again after RX/tick work. BUS_OFF snapshot behavior is
    // preserved; d3 additionally consumes TX_IDLE/TX_SUCCESS for diagnostics.
    canTwaiHandleAlerts();

    // TWAI status / recovery. Recovery ends in STOPPED, so explicitly
    // restart the driver instead of leaving CAN B silent after BUS_OFF.
    canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                     CAN_TASK_STAGE_STATUS,
                                     (uint32_t)millis());
    unsigned long now = millis();
    if (now - lastTwaiStatusMs >= 1000) {
      lastTwaiStatusMs = now;
      twai_status_info_t st = {};
      if (twai_get_status_info(&st) == ESP_OK) {
        if (st.state == TWAI_STATE_RUNNING) {
          twaiReady = true;
        } else if (st.state == TWAI_STATE_BUS_OFF) {
          twaiReady = false;
          canTwaiBusOffCount++;
          canTwaiLastEventReason = CAN_REC_TWAI_BUS_OFF;
          canTwaiLastEventMs = (uint32_t)now;
          uint32_t frozenOrdinal = 0, frozenMs = 0;
          portENTER_CRITICAL(&canBTxTraceMux);
          frozenOrdinal = canBTxTraceFrozenBusOffOrdinal;
          frozenMs = canBTxTraceFrozenMs;
          portEXIT_CRITICAL(&canBTxTraceMux);
          bool snapshotValid = false;
          uint32_t snapshotCapturedMs = 0;
          portENTER_CRITICAL(&canRecoveryMux);
          snapshotValid = canTwaiLastBusOffSnapshot.valid;
          snapshotCapturedMs = canTwaiLastBusOffSnapshot.capturedMs;
          portEXIT_CRITICAL(&canRecoveryMux);
          bool snapshotMatchesFrozen = snapshotValid &&
              snapshotCapturedMs == frozenMs &&
              frozenOrdinal == canTwaiBusOffCount;
          if (frozenOrdinal != canTwaiBusOffCount) {
            // Alert delivery is normally immediate. If it was missed, preserve
            // the old poll-based behavior as a fail-safe and freeze now.
            canTwaiObserveErrorAlerts(0u, true, (uint32_t)now);
            canBTraceFreezeBusOff((uint32_t)now);
            frozenMs = (uint32_t)now;
            snapshotMatchesFrozen = false;
          }
          if (!snapshotMatchesFrozen) {
            // The alert path may have frozen trace/evidence while its immediate
            // status read failed. Complete that snapshot from this poll.
            recordTwaiBusOffSnapshot(st, frozenMs);
          }
          canBusOffPersistenceMarkDirty(CAN_BUS_OFF_BUS_B_PURE);
          T2CAN_SERIAL_PRINTLN("[CAN B] TWAI bus-off -> recovery started");
          invalidateCanTxStateForCanBRecovery();
          const esp_err_t recoveryErr = twai_initiate_recovery();
          if (recoveryErr == ESP_OK) {
            canTwaiLocalRecoveryStartCount++;
          } else {
            canTwaiRecoveryStartFailCount++;
            canTwaiLastEventReason = CAN_REC_TWAI_RECOVERY_FAIL;
            canTwaiLastEventMs = (uint32_t)now;
            T2CAN_SERIAL_PRINTF("[CAN B] TWAI recovery start failed: %s\n", esp_err_to_name(recoveryErr));
            requestCanSubsystemRestart(CAN_SUP_HARD_STALE, CAN_REC_TWAI_RECOVERY_FAIL);
          }
        } else if (st.state == TWAI_STATE_STOPPED) {
          twaiReady = false;
          canTwaiStoppedCount++;
          if (canTwaiLastEventReason == CAN_REC_NONE) {
            canTwaiLastEventReason = CAN_REC_TWAI_STOPPED;
            canTwaiLastEventMs = (uint32_t)now;
          }
          invalidateCanTxStateForCanBRecovery();
          esp_err_t rs = twai_start();
          if (rs == ESP_OK) {
            canTwaiRestartOkCount++;
            canTwaiResetErrorAlertWindow();
            twaiReady = true;
            T2CAN_SERIAL_PRINTLN("[CAN B] TWAI recovery complete -> restarted");
          } else {
            canTwaiRestartFailCount++;
            canTwaiLastEventReason = CAN_REC_TWAI_RESTART_FAIL;
            canTwaiLastEventMs = (uint32_t)now;
            T2CAN_SERIAL_PRINTF("[CAN B] TWAI restart failed: %s\n", esp_err_to_name(rs));
            requestCanSubsystemRestart(CAN_SUP_HARD_STALE, CAN_REC_TWAI_RESTART_FAIL);
          }
        } else {
          twaiReady = false;
        }
      }
    }

    // No-CAN warning (shared counter)
    if ((millis() - bootTime) > 20000 && canRxTotal() == 0) {
      if (millis() - lastNoCanWarn > 5000) {
        T2CAN_SERIAL_PRINTLN("No CAN frames yet on either bus, staying alive.");
        lastNoCanWarn = millis();
      }
    }

    canTaskDiagnosticsEnterStagePure(canTaskTwaiDiagnostics,
                                     CAN_TASK_STAGE_DELAY,
                                     (uint32_t)millis());
    canTaskDiagnosticsFinishLoopPure(canTaskTwaiDiagnostics,
                                     (uint32_t)micros());
    vTaskDelay(1);
  }
}


// ═══════════════════════════════════════════════════════════════
// RECOVERY-ONLY CAN SUBSYSTEM SUPERVISOR
// ═══════════════════════════════════════════════════════════════

static inline bool recoveryFresh(uint32_t now, uint32_t ts, uint32_t timeoutMs) {
  return ts != 0 && (uint32_t)(now - ts) <= timeoutMs;
}

static void recordCanTaskHeartbeatTimeout(uint32_t now, bool aDead, bool bDead) {
  const uint8_t cause = aDead
      ? (bDead ? CAN_TASK_HEARTBEAT_BOTH : CAN_TASK_HEARTBEAT_A)
      : (bDead ? CAN_TASK_HEARTBEAT_B : CAN_TASK_HEARTBEAT_NONE);
  if (cause == CAN_TASK_HEARTBEAT_NONE) return;
  const uint8_t stateA = canTaskStateCode(canTaskMcpHandle);
  const uint8_t stateB = canTaskStateCode(canTaskTwaiHandle);
  const uint32_t stackA = canTaskMcpHandle
      ? (uint32_t)uxTaskGetStackHighWaterMark(canTaskMcpHandle) : 0u;
  const uint32_t stackB = canTaskTwaiHandle
      ? (uint32_t)uxTaskGetStackHighWaterMark(canTaskTwaiHandle) : 0u;
  const CanTaskTimeoutSnapshotPure snapshotA = canTaskDiagnosticsSnapshotPure(
      canTaskMcpDiagnostics, now, stateA, stackA);
  const CanTaskTimeoutSnapshotPure snapshotB = canTaskDiagnosticsSnapshotPure(
      canTaskTwaiDiagnostics, now, stateB, stackB);
  portENTER_CRITICAL(&canRecoveryMux);
  // Snapshot once for the restart request that is about to be queued. The
  // supervisor may loop again before reinitialization starts.
  if (canSupervisorCommand < CAN_SUP_HARD_STALE) {
    canTaskHeartbeatLastCause = cause;
    canTaskHeartbeatLastAgeAms = snapshotA.heartbeatAgeMs;
    canTaskHeartbeatLastAgeBms = snapshotB.heartbeatAgeMs;
    canTaskHeartbeatLastSnapshotA = snapshotA;
    canTaskHeartbeatLastSnapshotB = snapshotB;
    if (cause == CAN_TASK_HEARTBEAT_A) canTaskHeartbeatTimeoutCountA++;
    else if (cause == CAN_TASK_HEARTBEAT_B) canTaskHeartbeatTimeoutCountB++;
    else canTaskHeartbeatTimeoutCountBoth++;
  }
  portEXIT_CRITICAL(&canRecoveryMux);
}

static void requestCanSubsystemRestart(uint8_t reason, uint8_t diagReason) {
  portENTER_CRITICAL(&canRecoveryMux);
  // Keep the first cause at a given supervisor priority. A higher-priority
  // request (for example MANUAL over STALE) replaces both command and cause.
  if (reason > canSupervisorCommand) {
    canSupervisorCommand = reason;
    canPendingHardDiagReason = diagReason;
  }
  portEXIT_CRITICAL(&canRecoveryMux);
}

// 单 CAN 模式：CAN A 物理缺席。把 MCP2515 停在 configuration 模式
//（只做 SPI reset，不设 bitrate / 不进 normal mode），收发器因此
//  - RX 不使能：不会从悬空的 9/10 收到假帧
//  - TX 保持 recessive：不会因为浮空噪声而往总线上打错误帧
// mcpReady 保持 false：所有走 CAN A 的注入路径自动被挡住。
static bool mcpParkForAbsentBus() {
  mcpReady = false;
#if MCP2515_PRESENT
  const MCP2515::ERROR resetErr = Can_A.reset();
  delay(2);
  mcpState = 0;
  if (resetErr != MCP2515::ERROR_OK) {
    T2CAN_SERIAL_PRINTF("[CAN A] absent-bus park failed: reset=%d\n", (int)resetErr);
    return false;
  }
  T2CAN_SERIAL_PRINTLN("[CAN A] absent-bus mode: MCP2515 parked, CAN A silent");
  return true;
#else
  // This board has no SPI CAN controller at all (Waveshare ESP32-S3-RS485-CAN):
  // there is nothing to park and nothing that could drive a bus. CAN A is
  // absent by construction, not by wiring.
  mcpState = 0;
  T2CAN_SERIAL_PRINTLN("[CAN A] no SPI CAN controller on this board: CAN A absent by construction");
  return true;
#endif
}

static bool recoveryMcpColdInit() {
  if (activeCanAAbsent()) {
    // CAN A 缺席：不做冷初始化，也不要碰 SPI 之外的任何东西。
    return mcpParkForAbsentBus();
  }
  mcpReady = false;
  if (mcpSpiStarted) {
    SPI.end();
    mcpSpiStarted = false;
    delay(20);
  }

  pinMode(MCP2515_CS, OUTPUT);
  digitalWrite(MCP2515_CS, HIGH);
#if MCP2515_RST >= 0
  pinMode(MCP2515_RST, OUTPUT);
  digitalWrite(MCP2515_RST, HIGH);
  delay(1);
  digitalWrite(MCP2515_RST, LOW);
  delay(2);
  digitalWrite(MCP2515_RST, HIGH);
  delay(2);
#endif
  // No reset pin: mcpInitChecked() performs the SPI reset instead.

#if MCP2515_PRESENT
  SPI.begin(MCP2515_SCLK, MCP2515_MISO, MCP2515_MOSI, MCP2515_CS);
  mcpSpiStarted = true;
  delay(20);

  return mcpInitChecked();
#else
  // No SPI CAN controller on this board: CAN A cannot become ready.
  return false;
#endif
}

static bool recoveryTwaiInstallFresh() {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
      (gpio_num_t)CAN_TX, (gpio_num_t)CAN_RX,
      canUsbPassive() ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 256;
  g.tx_queue_len = TWAI_TX_QUEUE_LEN;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  esp_err_t ie = twai_driver_install(&g, &t, &f);
  if (ie != ESP_OK) {
    twaiReady = false;
    T2CAN_SERIAL_PRINTF("[CAN B] fresh install failed: %s\n", esp_err_to_name(ie));
    return false;
  }
  esp_err_t se = twai_start();
  if (se != ESP_OK) {
    twaiReady = false;
    T2CAN_SERIAL_PRINTF("[CAN B] fresh start failed: %s\n", esp_err_to_name(se));
    twai_driver_uninstall();
    return false;
  }
  uint32_t alerts = TWAI_ALERT_TX_FAILED | TWAI_ALERT_ERR_PASS |
                    TWAI_ALERT_BUS_ERROR | TWAI_ALERT_BUS_OFF |
                    TWAI_ALERT_RX_DATA | TWAI_ALERT_RX_QUEUE_FULL;
  twai_reconfigure_alerts(alerts, NULL);
  canTwaiResetErrorAlertWindow();
  twaiReady = true;
  __atomic_fetch_add(&canUsbControllerEpoch, 1U, __ATOMIC_RELAXED);
  return true;
}

static bool recoveryTwaiFullReinit() {
  twaiReady = false;
  twai_status_info_t st = {};
  esp_err_t gs = twai_get_status_info(&st);

  if (gs == ESP_OK) {
    if (st.state == TWAI_STATE_RUNNING) {
      esp_err_t e = twai_stop();
      if (e != ESP_OK) {
        T2CAN_SERIAL_PRINTF("[CAN B] hard stop failed: %s\n", esp_err_to_name(e));
        return false;
      }
    } else if (st.state == TWAI_STATE_BUS_OFF || st.state == TWAI_STATE_RECOVERING) {
      if (st.state == TWAI_STATE_BUS_OFF) {
        esp_err_t e = twai_initiate_recovery();
        if (e != ESP_OK) {
          T2CAN_SERIAL_PRINTF("[CAN B] hard recovery start failed: %s\n", esp_err_to_name(e));
          return false;
        }
      }
      uint32_t start = (uint32_t)millis();
      while ((uint32_t)((uint32_t)millis() - start) < RECOVERY_TWAI_WAIT_MS) {
        twai_status_info_t cur = {};
        if (twai_get_status_info(&cur) != ESP_OK) break;
        if (cur.state == TWAI_STATE_STOPPED) break;
        delay(25);
      }
      twai_status_info_t cur = {};
      if (twai_get_status_info(&cur) == ESP_OK && cur.state != TWAI_STATE_STOPPED) {
        T2CAN_SERIAL_PRINTLN("[CAN B] recovery did not reach STOPPED");
        return false;
      }
    }
  }

  esp_err_t ue = twai_driver_uninstall();
  if (ue != ESP_OK && ue != ESP_ERR_INVALID_STATE) {
    T2CAN_SERIAL_PRINTF("[CAN B] uninstall failed: %s\n", esp_err_to_name(ue));
    return false;
  }

  pinMode(CAN_TX, INPUT);
  pinMode(CAN_RX, INPUT);
  delay(50);
  return recoveryTwaiInstallFresh();
}

// Maintenance never deletes tasks while they may own SPI/state locks and never
// starts a controller. OTA must not touch flash until every owner has parked.
static bool prepareCanForMaintenance() {
  __atomic_store_n(&canMaintenanceRequested, true, __ATOMIC_RELEASE);
  const bool supervisorSelf = canSupervisorHandle &&
      xTaskGetCurrentTaskHandle() == canSupervisorHandle;
  if (supervisorSelf)
    __atomic_store_n(&canMaintenanceSupervisorParked, true, __ATOMIC_RELEASE);
  bool expected = false;
  if (!__atomic_compare_exchange_n(&canMaintenancePreparing, &expected, true,
                                  false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return false;
  const auto finish = [](bool ok) {
    __atomic_store_n(&canMaintenancePreparing, false, __ATOMIC_RELEASE);
    return ok;
  };
  if (__atomic_load_n(&canMaintenanceStopped, __ATOMIC_ACQUIRE)) return finish(true);
  canMaintenanceObservedCanRuntime = canMaintenanceObservedCanRuntime ||
      mcpReady || twaiReady || canSupervisorHandle ||
      canTaskMcpHandle || canTaskTwaiHandle;
  // Publish the hold first; then drain any sender that already owns the barrier.
  canTxAdministrativeHold = true;
  if (canTxBarrierMutex) {
    if (xSemaphoreTake(canTxBarrierMutex, pdMS_TO_TICKS(500)) != pdTRUE) return finish(false);
    canTxAdministrativeHold = true;
    xSemaphoreGive(canTxBarrierMutex);
  }
  uint32_t started = (uint32_t)millis();
  while (canSupervisorHandle &&
         !__atomic_load_n(&canMaintenanceSupervisorParked, __ATOMIC_ACQUIRE)) {
    if ((uint32_t)((uint32_t)millis() - started) >= 2000u) return finish(false);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  started = (uint32_t)millis();
  const uint32_t stopToken = canRequestTaskStop();
  while (!canAllTasksParked(stopToken)) {
    if ((uint32_t)((uint32_t)millis() - started) >= 500u) return finish(false);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  // Web-only setup never starts CAN. Capture this before clearing readiness:
  // ESP-IDF 5.5.5 returns INVALID_ARG for the legacy TWAI API's null driver
  // handle, whereas earlier drivers report INVALID_STATE. Do not extend this
  // exception to configured operation or a partially initialized controller.
  const bool setupOnly = !canMaintenanceObservedCanRuntime &&
      (vehicleProfileSetupMode || vehicleProfileNvsError) &&
      !canSupervisorHandle && !canTaskMcpHandle && !canTaskTwaiHandle &&
      !mcpReady && !twaiReady;
  // All CAN owners are parked; reset holds CAN A inactive and discards TX buffers.
  mcpReady = false;
#if MCP2515_RST >= 0
  pinMode(MCP2515_RST, OUTPUT);
  digitalWrite(MCP2515_RST, LOW);
#elif MCP2515_PRESENT
  // No reset pin: the SPI reset leaves the XL2515 in Configuration mode, off
  // the bus with its TX buffers discarded - the same inactive hold as a
  // hardware reset. Without this the controller keeps listening/driving
  // through the whole OTA window.
  (void)Can_A.reset();
#endif
  twaiReady = false;
  twai_status_info_t st = {};
  const esp_err_t status = twai_get_status_info(&st);
  if (status == ESP_OK) {
    if (st.state == TWAI_STATE_RUNNING && twai_stop() != ESP_OK) return finish(false);
    if (st.state == TWAI_STATE_RECOVERING) return finish(false);
    // Uninstall is legal in STOPPED or BUS_OFF; no bus recovery/start is needed.
    if (twai_driver_uninstall() != ESP_OK) return finish(false);
  } else if (status != ESP_ERR_INVALID_STATE &&
             !(setupOnly && status == ESP_ERR_INVALID_ARG)) {
    return finish(false);
  }
  // Driver uninstall discards both queues and disables the peripheral.
  pinMode(CAN_TX, INPUT);
  pinMode(CAN_RX, INPUT);
  invalidateCanTxStateForFullRecovery();
  __atomic_store_n(&canMaintenanceStopped, true, __ATOMIC_RELEASE);
  return finish(true);
}

static void restartT2CanSafely() {
  // A failed handshake never falls through to an uncoordinated reboot.
  while (!prepareCanForMaintenance()) vTaskDelay(pdMS_TO_TICKS(100));
  // A reset while the running image is still PENDING_VERIFY would ask the
  // bootloader to roll back a firmware that is in fact fine.
  otaRollbackConfirm("deliberate restart");
  ESP.restart();
}

static bool recoveryStopCanTasks() {
  const uint32_t stopToken = canRequestTaskStop();
  const uint32_t start = (uint32_t)millis();
  while (!canAllTasksParked(stopToken)) {
    if ((uint32_t)((uint32_t)millis() - start) >= 300U) return false;
    vTaskDelay(pdMS_TO_TICKS(5));
  }

  TaskHandle_t a = canTaskMcpHandle;
  TaskHandle_t b = canTaskTwaiHandle;
  canTaskMcpHandle = nullptr;
  canTaskTwaiHandle = nullptr;
  if (a) vTaskDelete(a);
  if (b) vTaskDelete(b);

  canTaskMcpHeartbeatMs = 0;
  canTaskTwaiHeartbeatMs = 0;
  canTaskDiagnosticsResetPure(canTaskMcpDiagnostics);
  canTaskDiagnosticsResetPure(canTaskTwaiDiagnostics);
  vTaskDelay(pdMS_TO_TICKS(RECOVERY_TASK_STOP_SETTLE_MS));
  return true;
}

static bool recoveryStartCanTasks() {
  // 单 CAN 模式：CAN A 缺席 → 不创建 CAN A 采集任务。
  if (!activeCanAAbsent()) {
    BaseType_t a = xTaskCreatePinnedToCore(canTaskMcp, "canA", 8192, nullptr, 5, &canTaskMcpHandle, 1);
    if (a != pdPASS) {
      canTaskMcpHandle = nullptr;
      return false;
    }
  } else {
    canTaskMcpHandle = nullptr;
  }
  BaseType_t b = xTaskCreatePinnedToCore(canTaskTwai, "canB", 8192, nullptr, 4, &canTaskTwaiHandle, 1);
  if (b != pdPASS) {
    // Keep any newly created A owner reachable for the stop handshake.
    canRequestTaskStop();
    canTaskTwaiHandle = nullptr;
    return false;
  }
  return true;
}

static bool recoveryHardReinitialize(uint8_t reason, uint8_t diagReason) {
  if (canSubsystemBusy) return false;
  canSubsystemBusy = true;
  const int8_t bootCapHardIdx = bootCaptureHardStart(reason);
  canLastHardReinitReason = reason;
  canLastHardDiagReason = diagReason;
  canHardReinitCount++;
  T2CAN_SERIAL_PRINTF("[CAN SUP] hard CAN reinitialize #%lu reason=%u diag=%s\n",
                (unsigned long)canHardReinitCount, (unsigned)reason,
                canRecoveryDiagnosticReasonName(diagReason));

  if (!recoveryStopCanTasks()) {
    // A non-acknowledging task may still own SPI, the TX barrier, or a driver
    // lock. Keep it alive, inhibit further application TX and leave diagnostics
    // accessible. The supervisor parks on the sticky maintenance request.
    __atomic_store_n(&canMaintenanceRequested, true, __ATOMIC_RELEASE);
    canTxAdministrativeHold = true;
    canLastHardDiagReason = CAN_REC_TASK_QUIESCE_TIMEOUT;
    canHardReinitFailCount++;
    canSubsystemBusy = false;
    bootCaptureHardFinish(bootCapHardIdx, false);
    T2CAN_SERIAL_PRINTLN("[CAN SUP] CAN task stop timed out; TX held");
    return false;
  }

  // Preserve only the dashboard presentation. invalidateCanTxStateForFullRecovery()
  // still closes every functional AP/NOA gate before the controllers restart.
  portENTER_CRITICAL(&stateMux);
  apDisplayBeginHardInitPure(apDisplayHold, (uint32_t)millis());
  portEXIT_CRITICAL(&stateMux);

  invalidateCanTxStateForFullRecovery();
  bool aOk = recoveryMcpColdInit();
  bool bOk = recoveryTwaiFullReinit();
  bool tasksOk = aOk && bOk && recoveryStartCanTasks();

  lastCanAFrameMs = 0;
  lastCanBFrameMs = 0;
  canInitTime = millis();
  recoveryOneBusStaleStartMs = 0;
  recoveryWakeAcquireStartMs = (reason == CAN_SUP_HARD_ACQUIRE || recoveryEverBothActive)
                                 ? (uint32_t)millis() : 0;
  if (tasksOk) canReleaseTaskStop();
  canSubsystemBusy = false;

  if (!(aOk && bOk && tasksOk)) {
    bootCaptureHardFinish(bootCapHardIdx, false);
    canHardReinitFailCount++;
    T2CAN_SERIAL_PRINTF("[CAN SUP] hard CAN reinitialize FAILED A=%u B=%u tasks=%u\n",
                  aOk ? 1 : 0, bOk ? 1 : 0, tasksOk ? 1 : 0);
    return false;
  }
  bootCaptureHardFinish(bootCapHardIdx, true);
  T2CAN_SERIAL_PRINTLN("[CAN SUP] hard CAN reinitialize complete");
  return true;
}

static void canRecoverySupervisorTick(uint32_t now) {
  canBusOffPersistenceService(now);
}

// Hardware mode changes have one owner: the CAN supervisor. USB waits for the
// acknowledgement and starts a capture only after both controllers are ready.
static void canUsbModeService() {
  if (!__atomic_exchange_n(&canUsbModePending, false, __ATOMIC_ACQ_REL)) return;
  bool ok = false;
  if (!canMaintenanceActive() && !canSubsystemBusy) {
    canSubsystemBusy = true;
    const uint32_t stopToken = canRequestTaskStop();
    const uint32_t started = (uint32_t)millis();
    while (!canAllTasksParked(stopToken) &&
           (uint32_t)((uint32_t)millis() - started) < 1000U)
      vTaskDelay(pdMS_TO_TICKS(5));
    // Never delete a task that may still own SPI or touch the TWAI driver.
    if (canAllTasksParked(stopToken)) {
      if (canTaskMcpHandle) vTaskDelete(canTaskMcpHandle);
      if (canTaskTwaiHandle) vTaskDelete(canTaskTwaiHandle);
      canTaskMcpHandle = canTaskTwaiHandle = nullptr;
      invalidateCanTxStateForFullRecovery();
      const bool aOk = recoveryMcpColdInit();
      const bool bOk = recoveryTwaiFullReinit();
      lastCanAFrameMs = lastCanBFrameMs = 0;
      canInitTime = (uint32_t)millis();
      ok = aOk && bOk && recoveryStartCanTasks();
      if (ok) canReleaseTaskStop();
      // Leaving PASSIVE is persisted only after the hardware transition succeeds.
      if (ok && !canUsbPassive()) ok = canUsbSaveMode(false);
    }
    canSubsystemBusy = false;
  }
  if (ok && canTxBarrierMutex && xSemaphoreTake(canTxBarrierMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
    __atomic_store_n(&canUsbTransitionHeld, false, __ATOMIC_RELEASE);
    canTxAdministrativeHold = canTxAdministrativeRequested ||
                              canMaintenanceActive() || canUsbTxHeld();
    xSemaphoreGive(canTxBarrierMutex);
  } else ok = false;
  __atomic_store_n(&canUsbModeResult, ok, __ATOMIC_RELEASE);
  __atomic_store_n(&canUsbModeFinished, true, __ATOMIC_RELEASE);
}

static bool canUsbRequestMode(bool passive) {
  if (canMaintenanceActive() || !mcpReady || !twaiReady || !canSupervisorHandle ||
      !canTaskMcpHandle || !canTaskTwaiHandle ||
      __atomic_load_n(&canUsbModePending, __ATOMIC_ACQUIRE)) return false;
  if (passive == canUsbPassive() &&
      !__atomic_load_n(&canUsbTransitionHeld, __ATOMIC_ACQUIRE)) return true;
  if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, pdMS_TO_TICKS(500)) != pdTRUE)
    return false;
  __atomic_store_n(&canUsbTransitionHeld, true, __ATOMIC_RELEASE);
  canTxAdministrativeHold = true;
  xSemaphoreGive(canTxBarrierMutex);
  if (passive && !canUsbSaveMode(true)) return false;
  __atomic_store_n(&canUsbPassiveMode, passive, __ATOMIC_RELEASE);
  __atomic_store_n(&canUsbModeFinished, false, __ATOMIC_RELEASE);
  __atomic_store_n(&canUsbModeResult, false, __ATOMIC_RELEASE);
  __atomic_store_n(&canUsbModePending, true, __ATOMIC_RELEASE);
  const uint32_t start = (uint32_t)millis();
  while (!__atomic_load_n(&canUsbModeFinished, __ATOMIC_ACQUIRE) &&
         (uint32_t)((uint32_t)millis() - start) < 5000U)
    vTaskDelay(pdMS_TO_TICKS(10));
  return __atomic_load_n(&canUsbModeFinished, __ATOMIC_ACQUIRE) &&
         __atomic_load_n(&canUsbModeResult, __ATOMIC_ACQUIRE);
}

static void canSupervisorTask(void* arg) {
  T2CAN_SERIAL_PRINTLN("[CAN SUP] recovery-only supervisor started");
  for (;;) {
    uint32_t now = (uint32_t)millis();
    if (canMaintenanceActive()) {
      __atomic_store_n(&canMaintenanceSupervisorParked, true, __ATOMIC_RELEASE);
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    canUsbModeService();
    if (__atomic_load_n(&canUsbTransitionHeld, __ATOMIC_ACQUIRE)) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    canRecoverySupervisorTick(now);

    // BUS-OFF persistence performs synchronous NVS write/read-back work.
    // Re-sample time afterwards, then use half-range age handling so a
    // concurrently published heartbeat can never look almost 2^32 ms old.
    now = (uint32_t)millis();

    if (!canSubsystemBusy) {
      // Independent task heartbeat: still advances while the vehicle is asleep.
      // Therefore silence on the CAN wires is not confused with a wedged task.
      bool graceDone = (uint32_t)(now - canInitTime) >= RECOVERY_TASK_START_GRACE_MS;
      bool aTaskDead = canTaskMcpHandle && graceDone &&
                       canTaskHeartbeatTimedOutPure(
                           now, canTaskMcpHeartbeatMs,
                           RECOVERY_TASK_HEARTBEAT_TIMEOUT_MS);
      bool bTaskDead = canTaskTwaiHandle && graceDone &&
                       canTaskHeartbeatTimedOutPure(
                           now, canTaskTwaiHeartbeatMs,
                           RECOVERY_TASK_HEARTBEAT_TIMEOUT_MS);
      if (aTaskDead || bTaskDead) {
        T2CAN_SERIAL_PRINTF("[CAN SUP] task heartbeat stale A=%u B=%u\n", aTaskDead ? 1 : 0, bTaskDead ? 1 : 0);
        recordCanTaskHeartbeatTimeout(now, aTaskDead, bTaskDead);
        requestCanSubsystemRestart(CAN_SUP_HARD_STALE, CAN_REC_TASK_HEARTBEAT_TIMEOUT);
      }

      const uint32_t lastA = lastCanAFrameMs;
      const uint32_t lastB = lastCanBFrameMs;
      const uint32_t sampledAt = (uint32_t)millis();
      const bool aFresh = recoveryFresh(sampledAt, lastA, RECOVERY_BUS_FRESH_MS);
      const bool bFresh = recoveryFresh(sampledAt, lastB, RECOVERY_BUS_FRESH_MS);
      const bool bothFresh = aFresh && bFresh;
      const bool anyFresh = aFresh || bFresh;
#if defined(BOARD_WAVESHARE_S3_CAN_2CH)
      // Silence is a traffic observation. Keep both RX tasks running; the
      // controller error and task-heartbeat paths own hardware recovery.
      if (!canUsbPassive() && !activeCanAAbsent()) {
        if (bothFresh) recoveryEverBothActive = true;
        if (anyFresh && recoverySleeping) {
          recoverySleeping = false;
          // Preserve the existing wake-acquire event only for a partial wake.
          if (!bothFresh) canRecoveryWakeCount++;
        } else if (!anyFresh && recoveryEverBothActive && !recoverySleeping &&
                   !recoveryFresh(sampledAt, lastA, RECOVERY_SLEEP_QUIET_MS) &&
                   !recoveryFresh(sampledAt, lastB, RECOVERY_SLEEP_QUIET_MS)) {
          recoverySleeping = true;
          canRecoverySleepCount++;
        }
      }
#else
      // CAN A 已启用但这一轮恢复里从未收到过一帧。
      const bool canASilentSinceBoot = (lastA == 0);

      if (canUsbPassive()) {
        // A single connected bus or sleeping vehicle is normal in survey mode.
        recoveryOneBusStaleStartMs = 0;
        recoveryWakeAcquireStartMs = 0;
      } else if (activeCanAAbsent()) {
        // 单 CAN 模式：CAN A 物理缺席是合法状态，不是故障。
        //
        // 关键后果：本分支排在 bothFresh 之前，所以单 CAN 永远不会进入
        // cold-acquire 分支，也就永远不会触发
        // CAN_SUP_HARD_ACQUIRE / CAN_REC_COLD_ACQUIRE_TIMEOUT。
        // 这正是「CAN B 一直有活帧 + CAN A 永远收不到」时那种
        // 每 11~15 秒硬拆一次 TWAI（CAN B 盲 ~163 ms）的根因。
        recoveryOneBusStaleStartMs = 0;
        recoveryWakeAcquireStartMs = 0;
      } else if (canASilentSinceBoot && anyFresh) {
        // CAN A 已启用，却一帧都没收到，而 CAN B 一直有活帧：CAN_2 很可能
        // 没接到有流量的总线上（没接线，或该车型这条总线本来就不跑流量）。
        //
        // 这种状态不是故障：CAN A 的采集任务照常在跑，第一帧到达就自动回到
        // 正常路径；CAN A 上的发送由 TX 屏障按新鲜度挡住，不影响 CAN B。
        // 关键是不能像以前那样每隔几秒硬拆一次控制器 —— 那会把 CAN B 一起
        // 弄瞎，正是「车机每 11~15 秒硬重启一次」的来源。
        recoveryOneBusStaleStartMs = 0;
        recoveryWakeAcquireStartMs = 0;
      } else if (bothFresh) {
        if (!recoveryEverBothActive || recoverySleeping || recoveryWakeAcquireStartMs != 0) {
          T2CAN_SERIAL_PRINTLN("[CAN SUP] CAN A+B active");
        }
        recoveryEverBothActive = true;
        recoverySleeping = false;
        recoveryWakeAcquireStartMs = 0;
        recoveryOneBusStaleStartMs = 0;
        recoveryLastBothActiveMs = now;
        recoveryColdRetryCount = 0;
        recoveryColdRetriesExhausted = false;
      } else if (recoveryEverBothActive) {
        // Once a real active session has been observed, both buses going quiet
        // together is treated as normal Tesla sleep, never as a CAN failure.
        if (!anyFresh) {
          recoveryOneBusStaleStartMs = 0;
          if (!recoverySleeping && recoveryLastBothActiveMs != 0 &&
              (uint32_t)(now - recoveryLastBothActiveMs) >= RECOVERY_SLEEP_QUIET_MS) {
            recoverySleeping = true;
            recoveryWakeAcquireStartMs = 0;
            canRecoverySleepCount++;
            T2CAN_SERIAL_PRINTF("[CAN SUP] vehicle CAN sleep #%lu -> passive wait\n",
                          (unsigned long)canRecoverySleepCount);
          }
        } else {
          if (recoverySleeping) {
            recoverySleeping = false;
            recoveryWakeAcquireStartMs = now;
            canRecoveryWakeCount++;
            T2CAN_SERIAL_PRINTF("[CAN SUP] vehicle CAN wake #%lu -> acquire other bus\n",
                          (unsigned long)canRecoveryWakeCount);
          }

          if (recoveryWakeAcquireStartMs == 0) {
            if (recoveryOneBusStaleStartMs == 0) recoveryOneBusStaleStartMs = now;
            if ((uint32_t)(now - recoveryOneBusStaleStartMs) >= RECOVERY_ONE_BUS_STALE_MS &&
                (recoveryLastHardRequestMs == 0 ||
                 (uint32_t)(now - recoveryLastHardRequestMs) >= RECOVERY_HARD_COOLDOWN_MS)) {
              recoveryLastHardRequestMs = now;
              recoveryOneBusStaleStartMs = 0;
              requestCanSubsystemRestart(CAN_SUP_HARD_STALE, CAN_REC_ONE_BUS_STALE);
            }
          }
        }

        if (!recoverySleeping && recoveryWakeAcquireStartMs != 0 &&
            (uint32_t)(now - recoveryWakeAcquireStartMs) >= RECOVERY_WAKE_ACQUIRE_MS &&
            (recoveryLastHardRequestMs == 0 ||
             (uint32_t)(now - recoveryLastHardRequestMs) >= RECOVERY_HARD_COOLDOWN_MS)) {
          recoveryLastHardRequestMs = now;
          recoveryWakeAcquireStartMs = now;
          requestCanSubsystemRestart(CAN_SUP_HARD_ACQUIRE, CAN_REC_WAKE_ACQUIRE_TIMEOUT);
        }
      } else {
        // Cold boot / T-2CAN reset before a full A+B acquisition.
        // Retry hard initialization only a bounded number of times. If the
        // vehicle is simply asleep, stop tearing controllers down and wait for
        // a real CAN frame to wake the acquisition path.
        if (anyFresh && recoveryWakeAcquireStartMs == 0) recoveryWakeAcquireStartMs = now;

        uint32_t sinceInit = (uint32_t)(now - canInitTime);
        bool acquisitionTimedOut = (recoveryWakeAcquireStartMs != 0)
          ? ((uint32_t)(now - recoveryWakeAcquireStartMs) >= RECOVERY_COLD_FIRST_ACQUIRE_MS)
          : (sinceInit >= RECOVERY_COLD_FIRST_ACQUIRE_MS);

        uint32_t interval = (recoveryColdRetryCount == 0)
          ? RECOVERY_COLD_FIRST_ACQUIRE_MS : RECOVERY_COLD_RETRY_INTERVAL_MS;
        bool intervalPassed = (recoveryLastHardRequestMs == 0) ||
                              ((uint32_t)(now - recoveryLastHardRequestMs) >= interval);

        if (acquisitionTimedOut && intervalPassed &&
            recoveryColdRetryCount < RECOVERY_COLD_MAX_RETRIES) {
          recoveryColdRetryCount++;
          recoveryLastHardRequestMs = now;
          recoveryWakeAcquireStartMs = 0;
          T2CAN_SERIAL_PRINTF("[CAN SUP] cold acquire retry %u/%u\n",
                        (unsigned)recoveryColdRetryCount,
                        (unsigned)RECOVERY_COLD_MAX_RETRIES);
          requestCanSubsystemRestart(CAN_SUP_HARD_ACQUIRE, CAN_REC_COLD_ACQUIRE_TIMEOUT);
        } else if (recoveryColdRetryCount >= RECOVERY_COLD_MAX_RETRIES &&
                   !recoveryColdRetriesExhausted) {
          recoveryColdRetriesExhausted = true;
          recoverySleeping = true;
          T2CAN_SERIAL_PRINTLN("[CAN SUP] no RX after bounded retries -> passive sleep/wake wait");
        }

        // If a real frame arrives after passive wait, resume bounded acquisition.
        if (recoveryColdRetriesExhausted && anyFresh) {
          recoveryColdRetriesExhausted = false;
          recoverySleeping = false;
          recoveryColdRetryCount = 0;
          recoveryWakeAcquireStartMs = now;
        }
      }
#endif
    }

    uint8_t cmd = CAN_SUP_NONE;
    uint8_t diagReason = CAN_REC_NONE;
    portENTER_CRITICAL(&canRecoveryMux);
    cmd = canSupervisorCommand;
    diagReason = canPendingHardDiagReason;
    canSupervisorCommand = CAN_SUP_NONE;
    canPendingHardDiagReason = CAN_REC_NONE;
    portEXIT_CRITICAL(&canRecoveryMux);

    if (cmd != CAN_SUP_NONE && !canSubsystemBusy) {
      if (!recoveryHardReinitialize(cmd, diagReason) && !canMaintenanceActive()) {
        T2CAN_SERIAL_PRINTLN("[CAN SUP] subsystem recovery failed -> reboot T-2CAN");
        restartT2CanSafely();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ═══════════════════════════════════════════════════════════════
// SETUP / LOOP
// ═══════════════════════════════════════════════════════════════
