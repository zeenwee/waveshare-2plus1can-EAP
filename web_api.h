#pragma once
#include "text_format_arduino.h"
#include <ESPmDNS.h>
#include <esp_wifi.h>

// WEB API / OTA / DASHBOARD SERVICE
// Kept in the same translation unit to preserve proven runtime behavior.

// ═══════════════════════════════════════════════════════════════
// WEB SERVER
// ═══════════════════════════════════════════════════════════════


static void httpPedalMapStats(){server.send(200,"application/json",pedalMapStatsJson());}

static void httpPedalMapSet() {
  if (!activeProfilePedalMapSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"PedalMap is unavailable for current vehicle/CAN topology\"}");
    return;
  }
  if (!server.hasArg("mode")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing mode\"}");
    return;
  }
  String mode = server.arg("mode");
  mode.toUpperCase();
  uint8_t target = PEDAL_MAP_RAW_STOCK;
  if (mode == "STOCK") target = PEDAL_MAP_RAW_STOCK;
  else if (mode == "CHILL" || mode == "COMFORT" || mode == "0") target = PEDAL_MAP_RAW_CHILL;
  else if (mode == "SPORT" || mode == "1") target = PEDAL_MAP_RAW_SPORT;
  else if (mode == "PERFORMANCE" || mode == "2") target = PEDAL_MAP_RAW_PERFORMANCE;
  else {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid mode\"}");
    return;
  }

  // Deliberately runtime-only. No Preferences/NVS write is allowed here.
  if (!requestPedalMapMode(target, "SETTINGS PedalMap")) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"PedalMap request blocked by live vehicle state\"}");
    return;
  }
  server.send(200, "application/json", pedalMapStatsJson());
}

static String nagCfgToJson() {
  NagConfig c;
  const uint8_t variant = nagHumanVariantSnapshot();
  const ModeHConfigPure humanV4 = modeHRuntimeConfigSnapshot();
  portENTER_CRITICAL(&nagCfgMux);
  c = nagCfg;
  portEXIT_CRITICAL(&nagCfgMux);
  bool torqueRightScrollEnabled, tsl9RightPeriodicEnabled;
  uint16_t torqueRightScrollInterval, tsl9RightPeriodicInterval;
  uint8_t torqueRightScrollPattern, torqueRightScrollTarget;
  portENTER_CRITICAL(&nagRightScrollMux);
  torqueRightScrollEnabled = nagTorqueRightScrollEnabled;
  torqueRightScrollInterval = nagTorqueRightScrollIntervalSeconds;
  torqueRightScrollPattern =
      nagRightScrollPatternSanitize(nagTorqueRightScrollPattern);
  torqueRightScrollTarget =
      nagRightScrollTargetSanitize(nagTorqueRightScrollTarget);
  tsl9RightPeriodicEnabled = nagTsl9RightPeriodicEnabled;
  tsl9RightPeriodicInterval = nagTsl9RightPeriodicIntervalSeconds;
  portEXIT_CRITICAL(&nagRightScrollMux);
  String s;
  s.reserve(820);
  JsonWriterArduino jw(s);
  jw.boolean("enabled", c.enabled);
  jw.boolean("ignoreApState", c.ignoreApState);
  jw.u32("method", nagMethodSanitizePure(c.method));
  jw.string("methodName", nagMethodNamePure(c.method));
  jw.u32("tsl9Sequence", tsl9SequenceSanitizePure(c.tsl9Sequence));
  jw.string("tsl9SequenceName", tsl9SequenceNamePure(c.tsl9Sequence));
  jw.u32("tsl9Window", tsl9DowngradeWindowSanitizePure(
      c.tsl9DowngradeWindow));
  jw.string("tsl9WindowName", tsl9DowngradeWindowNamePure(
      c.tsl9DowngradeWindow));
  jw.u32("tsl9InputMode", tsl9InputModeSanitizePure(c.tsl9InputMode));
  jw.boolean("torqueRightScrollEnabled", torqueRightScrollEnabled);
  jw.u32("torqueRightScrollIntervalSeconds", torqueRightScrollInterval);
  jw.u32("torqueRightScrollPattern", torqueRightScrollPattern);
  jw.u32("torqueRightScrollTarget", torqueRightScrollTarget);
  jw.boolean("tsl9RightPeriodicEnabled", tsl9RightPeriodicEnabled);
  jw.u32("tsl9RightPeriodicIntervalSeconds", tsl9RightPeriodicInterval);
  jw.u32("tsl9LegacyRoute", tsl9LegacyRouteSanitizePure(c.tsl9LegacyRoute));
  jw.boolean("tsl9LegacyRouteSelectable",
      vehicleProfileLegacyTsl9RouteSelectable(
          activeVehicleProfile, activeVehicleTopology));
  jw.string("tsl9EffectiveRoute", activeProfileUsesYlTopology()
      ? "PARTY_0x399" : nagTsl9Body39BSelected()
          ? "BODY_0x39B" : "CHASSIS_0x399");
  jw.boolean("pauseAtZeroSpeed", c.pauseAtZeroSpeed);
  jw.u32("modeHStopBehavior", c.modeHStopBehavior);
  jw.string("modeHStopBehaviorName", nagModeHStopBehaviorNamePure(c.modeHStopBehavior));
  jw.u32("mode", c.mode);
  jw.u32("targetId", c.targetId);
  jw.u32("hoRatePct", c.hoRatePct);
  jw.u32("burstMs", c.burstMs);
  jw.u32("pauseMs", c.pauseMs);
  jw.u32("apStateId", c.apStateId);
  jw.u32("steeringId", c.steeringId);
  jw.u32("humanVariant", variant);
  jw.string("humanVariantCode", nagModeHVariantCodePure(variant));
  jw.string("humanVariantLabel", nagModeHVariantLabelPure(variant));
{
    jw.string("humanPreset", "HUMAN_INTERACTION_OPPOSITE_CARRIER");
    jw.fixed("humanPeakMinNm", (int32_t)humanV4.base.peakMinRaw, 2u);
    jw.fixed("humanPeakMaxNm", (int32_t)humanV4.base.peakMaxRaw, 2u);
    jw.u32("hoPolicy", (uint32_t)humanV4.hoPolicy);
    jw.string("hoPolicyName", modeHHandsOnHoPolicyNamePure(humanV4.hoPolicy));
    jw.fixed("ho1ThresholdNm", (int32_t)humanV4.ho1ThresholdRaw, 2u);
    jw.fixed("ho2ThresholdNm", (int32_t)humanV4.ho2ThresholdRaw, 2u);
    jw.boolean("visualRescueEnabled", humanV4.visualRescueEnabled);
    jw.u32("visualRescueDelayMs", (uint32_t)humanV4.visualRescueDelayMs);
  }
  jw.beginArray("torque");
  for (uint8_t i = 0; i < c.torqueCount; i++) {
    if (i) s += ',';
    JsonWriterArduino tw(s);
    tw.u32("b2", c.torqueB2[i]);
    tw.u32("b3", c.torqueB3[i]);
    const uint16_t raw = ((c.torqueB2[i] & 0x0F) << 8) | c.torqueB3[i];
    const int16_t centiNm = (int16_t)raw - 2050;
    tw.fixed("nm", (int32_t)centiNm, 2u);
    tw.finish();
  }
  jw.endArray();
  jw.finish();
  return s;
}

static void writeCanAStartupDiagnostics(JsonWriterArduino &jw) {
  const char *state = !MCP2515_PRESENT ? "not-present" :
                      canAStartupInitFailed ? "init-failed" :
                      canAConfiguredAbsentAtBoot ? "configured-off" : "started";
  jw.string("canAStartup", state);
}

static String nagStatsToJson() {
  NagContext c;
  portENTER_CRITICAL(&nagCtxMux); c = nagCtx; portEXIT_CRITICAL(&nagCtxMux);
  bool apValid, apActive;
  uint8_t apState4;
  uint32_t dasLast;
  portENTER_CRITICAL(&stateMux);
  apValid = dasAutopilotStateValid;
  apActive = gateAPActive;
  apState4 = dasAutopilotState4;
  dasLast = lastDASStatusMillis;
  portEXIT_CRITICAL(&stateMux);

  uint32_t txOk, txFail, skDisabled, skBoot, skWarmup, skSelf, skHo, skInvalid, skInactive, skDecision, skStopped, skSpeedStale, skApAborting, skDriverTorque, stopCarrierTxOk;
  uint32_t bMutex, bMcp, bEpoch, bFresh, bInvalid, sendErr, lastTx, maxGap, sessStart, sessTx;
  uint8_t lastSkip, lastBlock;
  uint32_t lastSkipMs, lastBlockMs;
  portENTER_CRITICAL(&nagDiagMux);
  txOk=nagTxOk; txFail=nagTxFail;
  skDisabled=nagSkipDisabled; skBoot=nagSkipBootDelay; skWarmup=nagSkipWarmup; skSelf=nagSkipSelfFrame;
  skHo=nagSkipHandsOn; skInvalid=nagSkipApInvalid; skInactive=nagSkipApInactive; skDecision=nagSkipDecision; skStopped=nagSkipStopped; skSpeedStale=nagSkipSpeedStale; skApAborting=nagSkipApAborting; skDriverTorque=nagSkipDriverTorque; stopCarrierTxOk=nagStopCarrierTxOk;
  bMutex=nagBlockMutex; bMcp=nagBlockMcpNotReady; bEpoch=nagBlockEpoch; bFresh=nagBlockFreshMask;
  bInvalid=nagBlockInvalidMsg; sendErr=nagSendError;
  lastTx=nagLastTxOkMs; maxGap=nagMaxTxGapMs; sessStart=nagSessionStartMs; sessTx=nagSessionTxOk;
  lastSkip=nagLastSkipReason; lastSkipMs=nagLastSkipMs; lastBlock=nagLastTxBlockReason; lastBlockMs=nagLastTxBlockMs;
  portEXIT_CRITICAL(&nagDiagMux);

  const uint32_t now = (uint32_t)millis();
  bool pauseAtZero = false;
  uint8_t nagModeNow = MODE_A;
  uint8_t nagMethodNow = NAG_METHOD_DEFAULT_PURE;
  uint8_t tsl9SequenceNow = TSL9_SEQUENCE_DEFAULT_PURE;
  uint8_t tsl9WindowNow = TSL9_DOWNGRADE_WINDOW_DEFAULT_PURE;
  uint8_t modeHStopBehavior = nagModeHDefaultStopBehaviorPure();
  portENTER_CRITICAL(&nagCfgMux);
  pauseAtZero = nagCfg.pauseAtZeroSpeed;
  nagModeNow = nagCfg.mode;
  nagMethodNow = nagMethodSanitizePure(nagCfg.method);
  tsl9SequenceNow = tsl9SequenceSanitizePure(nagCfg.tsl9Sequence);
  tsl9WindowNow = tsl9DowngradeWindowSanitizePure(
      nagCfg.tsl9DowngradeWindow);
  modeHStopBehavior = nagModeHStopBehaviorValidPure(nagCfg.modeHStopBehavior)
      ? nagCfg.modeHStopBehavior : nagModeHDefaultStopBehaviorPure();
  portEXIT_CRITICAL(&nagCfgMux);
  const uint32_t speedAgeMs = c.lastVehicleSpeedMs == 0 ? 999999UL : (uint32_t)(now - c.lastVehicleSpeedMs);
  const bool speedFresh = c.vehicleSpeedValid && c.lastVehicleSpeedMs != 0 && speedAgeMs <= NAG_SPEED_FRESH_MS;
  const int32_t speedKphX100 = !c.vehicleSpeedValid ? 0 : activeProfileIsModelS2017()
      ? nagModelSSpeedKphX100Pure(c.vehicleSpeedRaw)
      : (uint16_t)nagPartySpeedKphX100Pure(c.vehicleSpeedRaw);
  const bool humanMode = nagModeNow == MODE_H;
  const uint8_t humanVariant = nagHumanVariantSnapshot();
  const ModeHStatePure humanV4 = humanMode ? modeHRuntimeSnapshot() : ModeHStatePure{};
  const ModeHConfigPure humanV4Config = modeHRuntimeConfigSnapshot();
  const bool humanPaused = humanMode && humanV4.base.phase == MH_PAUSED_STOPPED;
  const bool stoppedGate = nagPauseAtZeroBlocksPure(pauseAtZero, c.vehicleSpeedValid, speedFresh, c.vehicleSpeedRaw) || humanPaused;
  uint32_t tsl9Rx, tsl9Modified, tsl9HandsOnModified;
  uint32_t tsl9TxOk, tsl9TxFail;
  portENTER_CRITICAL(&nagTsl9Mux);
  tsl9Rx = nagTsl9Rx;
  tsl9Modified = nagTsl9Modified;
  tsl9HandsOnModified = nagTsl9HandsOnModified;
  tsl9TxOk = nagTsl9TxOk;
  tsl9TxFail = nagTsl9TxFail;
  portEXIT_CRITICAL(&nagTsl9Mux);
  Tsl9InputSnapshotPure tsl9Input = {};
  bool tsl9InputTemplateValid = false;
  uint32_t tsl9InputTemplateMs = 0;
  uint32_t tsl9InputMux1Count, tsl9InputOk, tsl9InputFail, tsl9InputCleanup, tsl9InputPartialFail;
  portENTER_CRITICAL(&tsl9InputMux);
  tsl9Input = tsl9InputScheduler.snapshot(now);
  if (activeProfileIsModelS2017() && nagMethodNow == NAG_METHOD_TSL9_PURE &&
      tsl9Input.mode == TSL9_INPUT_MODE_RIGHT_SPEED_PURE) {
    const auto &a = modelSRightScrollStock[0];
    const auto &b = modelSRightScrollStock[1];
    tsl9InputTemplateValid = a.valid || b.valid;
    tsl9InputTemplateMs = !b.valid || (a.valid &&
        (uint32_t)(now - a.rxMs) <= (uint32_t)(now - b.rxMs)) ? a.rxMs : b.rxMs;
  } else if (activeProfileTsl9InputOnBodyCanA()) {
    tsl9InputTemplateValid = tsl9InputCanATemplateValid;
    tsl9InputTemplateMs = tsl9InputCanATemplateMs;
  } else {
    tsl9InputTemplateValid = tsl9InputCanBTemplateValid;
    tsl9InputTemplateMs = tsl9InputCanBTemplateMs;
  }
  tsl9InputMux1Count = tsl9InputMux1Rx;
  tsl9InputOk = tsl9InputTxOk;
  tsl9InputFail = tsl9InputTxFail;
  tsl9InputPartialFail = tsl9InputPartialTxFail;
  tsl9InputCleanup = tsl9InputCleanupTx;
  portEXIT_CRITICAL(&tsl9InputMux);
  const uint16_t humanOutputRaw = humanV4.base.outputRaw != 0u ? humanV4.base.outputRaw : MODE_H_BASE_TORQUE_CENTER_RAW;
  const int16_t humanOutputCenti = (int16_t)humanOutputRaw - 2050;

  String s;
  s.reserve(1750);
  JsonWriterArduino jw(s);
  jw.u32("method", nagMethodNow);
  jw.string("methodName", nagMethodNamePure(nagMethodNow));
  jw.u32("tsl9Sequence", tsl9SequenceNow);
  jw.string("tsl9SequenceName", tsl9SequenceNamePure(tsl9SequenceNow));
  jw.u32("tsl9Window", tsl9WindowNow);
  jw.string("tsl9WindowName", tsl9DowngradeWindowNamePure(tsl9WindowNow));
  jw.u32("tsl9Rx", tsl9Rx);
  jw.u32("tsl9Modified", tsl9Modified);
  jw.u32("tsl9HandsOnModified", tsl9HandsOnModified);
  jw.u32("tsl9TxOk", tsl9TxOk);
  jw.u32("tsl9TxFail", tsl9TxFail);
  jw.boolean("tsl9InputActive", tsl9Input.active);
  jw.boolean("tsl9InputRetryPending", tsl9Input.retryPending);
  jw.boolean("tsl9InputCleanupPending", tsl9Input.cleanupPending);
  jw.u32("tsl9InputMode", tsl9Input.mode);
  jw.u32("tsl9InputStep", tsl9Input.step);
  jw.u32("tsl9InputIntervalMs", tsl9Input.currentIntervalMs);
  jw.u32("tsl9InputNextMs", tsl9Input.nextActionInMs);
  jw.u32("tsl9InputTriggers", tsl9Input.triggerCount);
  jw.u32("tsl9InputSuccess", tsl9Input.successCount);
  jw.u32("tsl9InputCanceled", tsl9Input.failureCancelCount);
  jw.u32("tsl9InputManualDeferrals", tsl9Input.manualDeferralCount);
  jw.u32("tsl9InputLastFailure", tsl9Input.lastFailure);
  jw.boolean("tsl9InputTemplateValid", tsl9InputTemplateValid);
  jw.u32("tsl9InputTemplateAgeMs", tsl9InputTemplateValid
      ? (uint32_t)(now - tsl9InputTemplateMs) : 999999UL);
  jw.u32("tsl9InputMux1Rx", tsl9InputMux1Count);
  jw.u32("tsl9InputTxOk", tsl9InputOk);
  jw.u32("tsl9InputTxFail", tsl9InputFail);
  jw.u32("tsl9InputPartialTxFail", tsl9InputPartialFail);
  jw.u32("tsl9InputCleanupTx", tsl9InputCleanup);
  jw.u32("rx", nagRxFrames);
  jw.u32("echo", nagEchoCount);
  jw.u32("txOk", txOk);
  jw.u32("txFail", txFail);
  jw.u32("mcpTxOkTotal", mcpTxOk);
  jw.u32("mcpTxFailTotal", mcpTxFail);
  jw.u32("latUs", nagEchoLatUs);
  jw.u32("ho", nagRealHo);
  jw.fixed("torque", (int32_t)nagRealTorqueCenti, 2u);
  jw.u32("injHo", nagLastInjectedHo);
  jw.fixed("injNm", (int32_t)nagLastInjectedCenti, 2u);
  jw.u32("uptimeS", (uint32_t)((millis() - bootTime) / 1000));
  jw.u32("apState", c.apState);
  jw.u32("dasState", (uint32_t)(apState4));
  jw.boolean("dasStateValid", apValid);
  jw.u32("handsOnState", c.handsOnState);
  jw.fixed("steeringDeg", (int32_t)c.steeringAngleDeciDeg, 1u);
  jw.fixed("vehicleSpeedKph", (int32_t)speedKphX100, 2u);
  jw.u32("vehicleSpeedRaw", (uint32_t)(c.vehicleSpeedRaw));
  jw.boolean("vehicleSpeedValid", c.vehicleSpeedValid);
  jw.boolean("vehicleSpeedFresh", speedFresh);
  jw.u32("vehicleSpeedAgeMs", speedAgeMs);
  jw.boolean("pauseAtZeroSpeed", pauseAtZero);
  jw.boolean("stoppedGate", stoppedGate);
  jw.boolean("humanMode", humanMode);
  jw.u32("humanVariant", (uint32_t)(humanVariant));
  jw.string("humanVariantCode", nagModeHVariantCodePure(humanVariant));
  jw.string("humanVariantLabel", nagModeHVariantLabelPure(humanVariant));
{
    jw.string("humanPreset", "HUMAN_INTERACTION_OPPOSITE_CARRIER");
    jw.fixed("humanPeakMinNm", (int32_t)humanV4Config.base.peakMinRaw, 2u);
    jw.fixed("humanPeakMaxNm", (int32_t)humanV4Config.base.peakMaxRaw, 2u);
    jw.boolean("visualRescueEnabled", humanV4Config.visualRescueEnabled);
    jw.u32("visualRescueDelayMs", (uint32_t)humanV4Config.visualRescueDelayMs);
    jw.boolean("visualRescuePending", humanV4.visualRescuePending);
    jw.u32("visualRescueCount", humanV4.visualRescueCount);
    jw.string("humanPhase", modeHBasePhaseNamePure(humanV4.base.phase));
    jw.string("humanMotion", modeHBaseMotionNamePure(humanV4.base.motion));
    jw.string("humanEventType", modeHBaseEventTypeNamePure(humanV4.base.event.type));
    jw.u32("humanEventCount", (uint32_t)(humanV4.base.eventCount));
    jw.i32("humanDirection", (int32_t)(humanV4.base.event.direction));
    jw.boolean("humanCarrier", humanV4.base.carrier);
    jw.fixed("humanCarrierSampleNm", (int32_t)humanV4.lastCarrierMagnitudeRaw, 2u);
    jw.boolean("humanCarrierApplied", humanV4.lastCarrierApplied);
    jw.u32("humanSessionAgeMs", (uint32_t)((humanV4.base.sessionStartMs ? now-humanV4.base.sessionStartMs : 0UL)));
  }
  jw.fixed("humanOutputNm", (int32_t)humanOutputCenti, 2u);
  jw.boolean("humanPaused", humanPaused);
  jw.u32("modeHStopBehavior", modeHStopBehavior);
  jw.string("modeHStopBehaviorName", nagModeHStopBehaviorNamePure(modeHStopBehavior));
  jw.boolean("stopCarrierActive", humanPaused && modeHStopBehavior == H_STOP_STOCK_CARRIER);
  jw.u32("stopCarrierTxOk", stopCarrierTxOk);
  jw.u32("apStaleMs", (uint32_t)((c.lastApStateMs == 0) ? 999999UL : (now - c.lastApStateMs)));
  jw.u32("dasAgeMs", (uint32_t)((dasLast == 0) ? 999999UL : (uint32_t)(now-dasLast)));
  jw.u32("stStaleMs", (uint32_t)((c.lastSteeringMs == 0) ? 999999UL : (now - c.lastSteeringMs)));
  jw.i32("canAState", (int32_t)(mcpState));
  writeCanAStartupDiagnostics(jw);
  jw.boolean("canAAbsent", canAAbsent);
  jw.boolean("apActive", apValid && apActive);
  jw.u32("lastTxAgeMs", (uint32_t)(lastTx ? (uint32_t)(now-lastTx) : 999999UL));
  jw.u32("maxTxGapMs", maxGap);
  jw.u32("sessionAgeMs", (uint32_t)(sessStart ? (uint32_t)(now-sessStart) : 0UL));
  jw.u32("sessionTxOk", sessTx);
  jw.u32("skipDisabled", skDisabled);
  jw.u32("skipBootDelay", skBoot);
  jw.u32("skipWarmup", skWarmup);
  jw.u32("skipSelfFrame", skSelf);
  jw.u32("skipHandsOn", skHo);
  jw.u32("skipApInvalid", skInvalid);
  jw.u32("skipApInactive", skInactive);
  jw.u32("skipDecision", skDecision);
  jw.u32("skipStopped", skStopped);
  jw.u32("skipSpeedStale", skSpeedStale);
  jw.u32("skipApAborting", skApAborting);
  jw.u32("skipDriverTorque", skDriverTorque);
  jw.u32("blockMutex", bMutex);
  jw.u32("blockMcpNotReady", bMcp);
  jw.u32("blockEpoch", bEpoch);
  jw.u32("blockFreshMask", bFresh);
  jw.u32("blockInvalidMsg", bInvalid);
  jw.u32("sendError", sendErr);
  jw.string("lastSkip", nagSkipReasonName(lastSkip));
  jw.u32("lastSkipAgeMs", (uint32_t)(lastSkipMs ? (uint32_t)(now-lastSkipMs) : 999999UL));
  jw.string("lastTxBlock", nagTxBlockReasonName(lastBlock));
  jw.u32("lastTxBlockAgeMs", (uint32_t)(lastBlockMs ? (uint32_t)(now-lastBlockMs) : 999999UL));
  jw.finish();
  return s;
}

static String summonStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  bool tlssc, tlsscHighwayGate, tlsscNoaBlock, tlsscOwned, tlsscClear, ap, parked, summon, aca, spr;
  bool acaStateValid, sprStateValid, manualLatchActive;
  uint32_t tlsscClearOk, tlsscClearFail;
  uint8_t gearSource, sprRaw, confirmedGearState, confirmedGearSource;
  uint32_t acaObservedMs, sprObservedMs, gearObservedMs;
  uint32_t confirmedGearObservedMs, confirmedGearTransitions;
  uint32_t tok, tfail, r280, r390, r921, r1016;

  portENTER_CRITICAL(&stateMux);
  tlssc = tlsscEnabled;
  tlsscHighwayGate = tlsscHighwayGateEnabled;
  tlsscNoaBlock = tlsscBlockInNoa;
  tlsscOwned = tlsscInjectedActive;
  tlsscClear = tlsscClearPending;
  tlsscClearOk = tlsscClearTxOk;
  tlsscClearFail = tlsscClearTxFail;
  ap = gateAPActive;
  parked = gateParked;
  summon = gateSummoning;
  aca = lastAca;
  spr = sprSeen;
  acaStateValid = acaValid;
  sprStateValid = sprValid;
  acaObservedMs = lastAcaMillis;
  sprObservedMs = lastSprMillis;
  sprRaw = lastSprRaw;
  gearSource = summonGearSource;
  gearObservedMs = summonGearObservedMs;
  confirmedGearState = summonConfirmedGearLatch.state;
  confirmedGearSource = summonConfirmedGearLatch.source;
  confirmedGearObservedMs = summonConfirmedGearLatch.observedMs;
  confirmedGearTransitions = summonConfirmedGearTransitions;
  manualLatchActive = r79ManualSuppression.active;
  tok = sumTxOk;
  tfail = sumTxFail;
  r280 = sumRx280;
  r390 = sumRx390;
  r921 = sumRx921;
  r1016 = sumRx1016;
  portEXIT_CRITICAL(&stateMux);

  const SummonRoutePure route = activeSummonRoute();
  const uint32_t gearAge = gearObservedMs ? (uint32_t)(now - gearObservedMs) : 999999UL;
  const uint32_t confirmedGearAge = confirmedGearObservedMs
      ? (uint32_t)(now - confirmedGearObservedMs) : 999999UL;
  const uint32_t acaAge = acaObservedMs ? (uint32_t)(now - acaObservedMs) : 999999UL;
  const uint32_t sprAge = sprObservedMs ? (uint32_t)(now - sprObservedMs) : 999999UL;
  const bool acaFresh = acaStateValid && summonAgeFreshPure(now, acaObservedMs, SUMMON_ACA_FRESH_MS);
  const bool sprFresh = sprStateValid && summonAgeFreshPure(now, sprObservedMs, SUMMON_SPR_FRESH_MS);
  const bool remoteStartupEvidence = (acaFresh && aca) || (sprFresh && sprRaw != 0);
  const uint8_t priorityState = summonPriorityStateSnapshot(now);
  bool r79RetryPendingLocal;
  uint8_t r79RetryIndexLocal;
  uint32_t r79RetryScheduledLocal, r79RetryOkLocal, r79RetryFailLocal, r79RetryExhaustedLocal;
  uint32_t r79LastRetryMsLocal, r79FlushCountLocal, r79FlushOkLocal, r79FlushFailLocal;
  portENTER_CRITICAL(&r79LabMux);
  r79RetryPendingLocal = r79RetryPending;
  r79RetryIndexLocal = r79RetryIndex;
  r79RetryScheduledLocal = r79RetryScheduled;
  r79RetryOkLocal = r79RetryTxOk;
  r79RetryFailLocal = r79RetryTxFail;
  r79RetryExhaustedLocal = r79RetryExhausted;
  r79LastRetryMsLocal = r79LastRetryMs;
  r79FlushCountLocal = r79EmergencyQueueFlushCount;
  r79FlushOkLocal = r79FlushTriggeredRetryOk;
  r79FlushFailLocal = r79FlushTriggeredRetryFail;
  portEXIT_CRITICAL(&r79LabMux);
  const char *gearBusName = route.gearBusMask == SUMMON_BUS_A
      ? activeProfileCanAName()
      : (route.gearBusMask == SUMMON_BUS_B ? activeProfileCanBName() : "NONE");
  const char *dasBusName = route.dasBusMask == SUMMON_BUS_A
      ? activeProfileCanAName()
      : (route.dasBusMask == SUMMON_BUS_B ? activeProfileCanBName() : "NONE");
  const char *sprBusName = route.sprBusMask == SUMMON_BUS_A
      ? activeProfileCanAName()
      : (route.sprBusMask == SUMMON_BUS_B ? activeProfileCanBName() : "NONE");
  const char *transportBusName = route.transportBusMask == SUMMON_BUS_A
      ? activeProfileCanAName()
      : (route.transportBusMask == SUMMON_BUS_B ? activeProfileCanBName() : "NONE");

  bool roadValid, gpsRoadMatch, navRouteActive, controlledAccess, leftOffRamp, rightOffRamp, highwayConfirmed;
  uint8_t roadClass, highwayPositiveCount, highwayNegativeCount;
  uint32_t roadLast, highwayBlockedCount, highwayTransitions;
  portENTER_CRITICAL(&roadContextMux);
  roadValid = roadContextValid;
  roadClass = roadContextRoadClass;
  gpsRoadMatch = roadContextGpsRoadMatch;
  navRouteActive = roadContextNavRouteActive;
  controlledAccess = roadContextControlledAccess;
  leftOffRamp = roadContextLeftOffRamp;
  rightOffRamp = roadContextRightOffRamp;
  roadLast = roadContextLastRxMs;
  highwayConfirmed = tlsscHighwayHysteresis.confirmed;
  highwayPositiveCount = tlsscHighwayHysteresis.positiveCount;
  highwayNegativeCount = tlsscHighwayHysteresis.negativeCount;
  highwayBlockedCount = tlsscHighwayGateBlockedCount;
  highwayTransitions = tlsscHighwayTransitions;
  portEXIT_CRITICAL(&roadContextMux);
  const uint32_t roadAge = roadLast == 0 ? 999999UL : (uint32_t)(now - roadLast);
  const bool roadFresh = roadValid && roadLast != 0 && roadAge <= ROAD_CONTEXT_FRESH_MS;
  const bool highwayBlocked = tlsscHighwayGateBlocked(now);

  twai_status_info_t st = {};
  const bool twaiStatusOk = (twai_get_status_info(&st) == ESP_OK);

  String out;
  out.reserve(2600);
  JsonWriterArduino jw(out);
  jw.raw("monitoring", "true");
  jw.boolean("tlssc", tlssc);
  jw.boolean("tlsscHighwayGateEnabled", tlsscHighwayGate);
  jw.boolean("tlsscBlockInNoa", tlsscNoaBlock);
  jw.boolean("tlsscInjectedActive", tlsscOwned);
  jw.boolean("tlsscClearPending", tlsscClear);
  jw.u32("tlsscClearTxOk", (uint32_t)(tlsscClearOk));
  jw.u32("tlsscClearTxFail", (uint32_t)(tlsscClearFail));
  jw.boolean("roadContextValid", roadValid);
  jw.boolean("roadContextFresh", roadFresh);
  jw.u32("roadContextAgeMs", (uint32_t)(roadAge));
  jw.i32("roadClass", (int32_t)(roadClass));
  jw.boolean("gpsRoadMatch", gpsRoadMatch);
  jw.boolean("navRouteActive", navRouteActive);
  jw.boolean("controlledAccess", controlledAccess);
  jw.boolean("leftOffRamp", leftOffRamp);
  jw.boolean("rightOffRamp", rightOffRamp);
  jw.boolean("tlsscHighwayConfirmed", highwayConfirmed);
  jw.boolean("tlsscHighwayBlocked", highwayBlocked);
  jw.i32("tlsscHighwayPositiveCount", (int32_t)(highwayPositiveCount));
  jw.i32("tlsscHighwayNegativeCount", (int32_t)(highwayNegativeCount));
  jw.u32("tlsscHighwayBlockedCount", (uint32_t)(highwayBlockedCount));
  jw.u32("tlsscHighwayTransitions", (uint32_t)(highwayTransitions));
  jw.boolean("summonRouteValid", route.valid);
  jw.string("gearBusName", gearBusName);
  jw.string("dasBusName", dasBusName);
  jw.string("sprBusName", sprBusName);
  jw.string("transportBusName", transportBusName);
  jw.boolean("allow186Fallback", route.allow186Fallback);
  jw.u32("gearSource", (uint32_t)(gearSource));
  jw.string("gearSourceName", summonGearSourceNamePure(gearSource));
  jw.u32("gearAgeMs", (uint32_t)(gearAge));
  jw.u32("confirmedGearState", (uint32_t)(confirmedGearState));
  jw.string("confirmedGearStateName", summonConfirmedGearNamePure(confirmedGearState));
  jw.string("confirmedGearSourceName", summonGearSourceNamePure(confirmedGearSource));
  jw.u32("confirmedGearAgeMs", (uint32_t)(confirmedGearAge));
  jw.u32("confirmedGearTransitions", (uint32_t)(confirmedGearTransitions));
  jw.boolean("acaValid", acaStateValid);
  jw.boolean("acaFresh", acaFresh);
  jw.u32("acaAgeMs", (uint32_t)(acaAge));
  jw.boolean("sprValid", sprStateValid);
  jw.u32("sprRaw", (uint32_t)(sprRaw));
  jw.boolean("sprFresh", sprFresh);
  jw.u32("sprAgeMs", (uint32_t)(sprAge));
  jw.boolean("ap", ap);
  jw.boolean("parked", parked);
  jw.boolean("summon", summon);
  jw.boolean("aca", aca);
  jw.boolean("spr", spr);
  jw.boolean("remoteStartupEvidence", remoteStartupEvidence);
  jw.boolean("manualLatchActive", manualLatchActive);
  jw.u32("priorityState", (uint32_t)(priorityState));
  jw.string("priorityStateName", summonPriorityStateName(priorityState));
  jw.boolean("loadSheddingActive", priorityState == SUMMON_PRIORITY_READY || priorityState == SUMMON_PRIORITY_ACTIVE);
  jw.u32("txQueueNow", (uint32_t)(twaiTxQueueNow));
  jw.u32("txQueueMax", (uint32_t)(twaiTxQueueMax));
  jw.u32("nonSummonShed", (uint32_t)(twaiNonSummonShed));
  jw.u32("parkSoftShed", (uint32_t)(twaiParkSoftShed));
  jw.u32("readyShed", (uint32_t)(twaiReadyShed));
  jw.u32("activeShed", (uint32_t)(twaiActiveShed));
  jw.boolean("r79RetryPending", r79RetryPendingLocal);
  jw.u32("r79RetryIndex", (uint32_t)(r79RetryPendingLocal ? r79RetryIndexLocal + 1U : 0U));
  jw.u32("r79RetryScheduled", (uint32_t)(r79RetryScheduledLocal));
  jw.u32("r79RetryTxOk", (uint32_t)(r79RetryOkLocal));
  jw.u32("r79RetryTxFail", (uint32_t)(r79RetryFailLocal));
  jw.u32("r79RetryExhausted", (uint32_t)(r79RetryExhaustedLocal));
  jw.u32("r79LastRetryAgeMs", (uint32_t)(r79LastRetryMsLocal ? now-r79LastRetryMsLocal : 999999UL));
  jw.u32("r79EmergencyQueueFlushCount", (uint32_t)(r79FlushCountLocal));
  jw.u32("r79FlushTriggeredRetryOk", (uint32_t)(r79FlushOkLocal));
  jw.u32("r79FlushTriggeredRetryFail", (uint32_t)(r79FlushFailLocal));
  jw.u32("txOk", tok);
  jw.u32("txFail", tfail);
  jw.u32("rx280", r280);
  jw.u32("rx390", r390);
  jw.u32("rx921", r921);
  jw.u32("rx1016", r1016);
  jw.i32("canState", twaiStatusOk ? (int32_t)st.state : -1);
  jw.string("canStateName", twaiStatusOk ? twaiStateName(st.state) : "UNAVAILABLE");
  jw.u32("uptimeS", (uint32_t)((millis() - bootTime) / 1000));
  jw.finish();
  return out;
}

static const char *autoBlinkerNoaSessionStateName(
    AutoBlinkerNoaPhasePure phase) {
  switch (phase) {
    case AUTO_BLINKER_NOA_STABILIZING_PURE: return "STABILIZATION";
    case AUTO_BLINKER_NOA_READY_PURE: return "READY";
    case AUTO_BLINKER_NOA_EXIT_WAIT_PURE: return "EXIT_WAIT";
    default: return "INACTIVE";
  }
}

static const char *blinkerTxModeName(uint8_t mode) {
  return mode == BLINKER_TX_MODE_LEGACY_PURE
      ? "350ms BURST" : "SINGLE TX";
}

static const char *blinkerTxSourceName(uint8_t source) {
  if (source == BLINKER_TX_SOURCE_AUTO_PURE) return "AUTO_BLINKER";
  if (source == BLINKER_TX_SOURCE_S3XY_PURE) return "S3XY_BUTTON";
  return "NONE";
}

static const char *blinkerTxResultName(uint8_t result) {
  switch (result) {
    case 1: return "PENDING";
    case 2: return "TX_OK";
    case 3: return "TX_FAIL";
    case 4: return "BLOCKED";
    default: return "NONE";
  }
}

static String blinkAStatsToJson() {
  bool en, ap, noaRaw, noaEffective, dasStateValid, alcValid;
  uint8_t dasState4, alcState, noaStabilizationSeconds, cancelPauseSeconds;
  uint8_t curTurn, pending, behavior;
  uint32_t delayMs, remain, retryIn, requestAge, retryCount, txOk, txFail, r249, visualLast;
  uint32_t noaStabilizationRemainingMs, noaExitRemainingMs;
  uint32_t cancelPauseRemainingMs;
  bool armed, seen, selfTest, noaStabilized, cancelPaused;
  AutoBlinkerNoaPhasePure noaSessionState;
  uint8_t txMode, txActiveSource, txLastDirection, txLastSource, txLastResult;
  uint32_t txRequests, txBlocked;
  uint8_t rCnt, rTurn, rCk, rDlc;
  uint8_t raw249[8] = {0};
  portENTER_CRITICAL(&blinkAMux);
  en = blinkAEnabled;
  curTurn = activeTurn;
  pending = autoPendingDir;
  delayMs = blinkADelayMs;
  armed = autoArmed;
  uint32_t now = millis();
  noaStabilizationSeconds = blinkANoaStabilizationSeconds;
  cancelPauseSeconds = blinkACancelPauseSeconds;
  noaSessionState = autoBlinkerNoaPhasePure(
      autoBlinkerNoaSessionState, now);
  noaStabilized = noaSessionState == AUTO_BLINKER_NOA_READY_PURE;
  noaStabilizationRemainingMs =
      autoBlinkerNoaRemainingMsPure(autoBlinkerNoaSessionState, now);
  noaExitRemainingMs =
      autoBlinkerNoaExitRemainingMsPure(autoBlinkerNoaSessionState, now);
  cancelPaused = autoBlinkerPauseActivePure(
      autoBlinkerCancelPauseState, now);
  cancelPauseRemainingMs = autoBlinkerPauseRemainingMsPure(
      autoBlinkerCancelPauseState, now);
  remain = (autoArmed && (int32_t)(autoFireAt - now) > 0) ? (autoFireAt - now) : 0;
  retryIn = (autoArmed && (int32_t)(autoRetryAt - now) > 0) ? (autoRetryAt - now) : 0;
  requestAge = autoRequestLastSeenMs ? (uint32_t)(now - autoRequestLastSeenMs) : 999999UL;
  retryCount = autoRetryCount;
  txOk = blkATxOk;
  txFail = blkATxFail;
  txMode = blinkerTxMode;
  txActiveSource = oneShotSource != BLINKER_TX_SOURCE_NONE_PURE
      ? oneShotSource : blinkerTxRequestState.pendingSource;
  txLastDirection = blinkerTxLastDir;
  txLastSource = blinkerTxLastSource;
  txLastResult = blinkerTxLastResult;
  txRequests = blinkerTxRequestCount;
  txBlocked = blinkerTxBlockedCount;
  r249 = rx249;
  rCnt = realCounter;
  rTurn = realTurn;
  rCk = realCksum;
  seen = seen249;
  selfTest = cksumSelfTest;
  rDlc = realDlc;
  behavior = visualBehaviorType;
  visualLast = visualDebugLastMs;
  memcpy(raw249, realRaw249, sizeof(raw249));
  portEXIT_CRITICAL(&blinkAMux);
  uint32_t noaLastMs;
  portENTER_CRITICAL(&stateMux);
  ap = gateAPActive;
  noaRaw = gateNOAActive;
  dasStateValid = dasAutopilotStateValid;
  dasState4 = dasAutopilotState4;
  alcState = dasAutoLaneChangeState;
  alcValid = dasAutoLaneChangeStateValid;
  noaLastMs = lastDASStatusMillis;
  portEXIT_CRITICAL(&stateMux);

  const uint32_t noaNow = (uint32_t)millis();
  const uint32_t noaAgeMs = (noaLastMs == 0) ? UINT32_MAX : (uint32_t)(noaNow - noaLastMs);
  const uint32_t visualAgeMs = (visualLast == 0) ? UINT32_MAX : (uint32_t)(noaNow - visualLast);
  const bool visualFresh = (visualLast != 0 && visualAgeMs <= BLINKA_REQUEST_FRESH_MS);
  uint8_t rawReqDir = 0;
  if (behavior == 2) rawReqDir = 1;
  else if (behavior == 3) rawReqDir = 2;
  const bool alcDirectionAllowed = rawReqDir != 0 &&
      autoBlinkerALCAllowsDirection(rawReqDir, noaNow);
  const bool pendingAlcAllowed = pending != 0 &&
      autoBlinkerALCAllowsDirection(pending, noaNow);
  const bool waitingEligibility = armed && remain == 0 && !pendingAlcAllowed;
  noaEffective = dasStateValid && noaRaw;

  String s;
  s.reserve(2300);
  JsonWriterArduino jw(s);
  jw.boolean("enabled", en);
  jw.boolean("apActive", ap);
  jw.boolean("noaActive", noaEffective);
  jw.boolean("noaRawActive", noaRaw);
  jw.u32("noaStabilizationSeconds", noaStabilizationSeconds);
  jw.boolean("noaStabilized", noaStabilized);
  jw.u32("noaStabilizationRemainingMs", noaStabilizationRemainingMs);
  jw.u32("noaSessionState", (uint32_t)noaSessionState);
  jw.string("noaSessionStateName",
            autoBlinkerNoaSessionStateName(noaSessionState));
  jw.u32("noaExitRemainingMs", noaExitRemainingMs);
  jw.u32("cancelPauseSeconds", cancelPauseSeconds);
  jw.boolean("cancelPaused", cancelPaused);
  jw.u32("cancelPauseRemainingMs", cancelPauseRemainingMs);
  jw.boolean("dasStateValid", dasStateValid);
  // Backward-compatible key for cached dashboards: mirrors validity, not age.
  jw.boolean("noaFresh", dasStateValid);
  jw.u32("noaAgeMs", (noaAgeMs == UINT32_MAX) ? 999999UL : noaAgeMs);
  jw.u32("noaFreshLimitMs", 0);
  jw.u32("dasState", dasState4);
  jw.u32("alcState", alcState);
  jw.boolean("alcValid", alcValid);
  jw.u32("requestFreshMs", BLINKA_REQUEST_FRESH_MS);
  jw.boolean("visualFresh", visualFresh);
  jw.u32("visualAgeMs", (visualAgeMs == UINT32_MAX) ? 999999UL : visualAgeMs);
  jw.boolean("alcDirectionAllowed", alcDirectionAllowed);
  jw.u32("behaviorType", behavior);
  jw.u32("activeTurn", curTurn);
  jw.u32("delayMs", delayMs);
  jw.boolean("autoArmed", armed);
  jw.u32("autoPending", pending);
  jw.u32("autoRemainMs", remain);
  jw.u32("autoRetryInMs", retryIn);
  jw.u32("autoRetryCount", retryCount);
  jw.u32("autoRequestAgeMs", requestAge);
  jw.boolean("autoWaitingEligibility", waitingEligibility);
  jw.boolean("pendingAlcAllowed", pendingAlcAllowed);
  jw.u32("txMode", txMode);
  jw.string("txModeName", blinkerTxModeName(txMode));
  jw.string("txActiveSource", blinkerTxSourceName(txActiveSource));
  jw.u32("txLastDirection", txLastDirection);
  jw.string("txLastSource", blinkerTxSourceName(txLastSource));
  jw.string("txLastResult", blinkerTxResultName(txLastResult));
  jw.u32("txRequests", txRequests);
  jw.u32("txOk", txOk);
  jw.u32("txFail", txFail);
  jw.u32("txBlocked", txBlocked);
  jw.u32("rx249", r249);
  jw.boolean("seen249", seen);
  jw.u32("realCounter", rCnt);
  jw.u32("realTurn", rTurn);
  jw.u32("realCksum", rCk);
  jw.u32("realDlc", rDlc);
  jw.u32("visualDebugRx", visualDebugRxCount);
  const String rawHex = canFrameHexArduino(raw249, rDlc);
  jw.string("realRaw", rawHex);
  jw.boolean("cksumSelfTest", selfTest);
  jw.i32("canBState", (int32_t)twaiReady);
  jw.u32("uptimeS", (millis() - bootTime) / 1000);
  jw.finish();
  return s;
}

static String dasTelemetryStatsToJson() {
  uint32_t now = millis();
  String s;
  s.reserve(256);
  JsonWriterArduino jw(s);
  jw.u32("behaviorType", visualBehaviorType);
  jw.u32("ulcBlindSpotConfig", uiUlcBlindSpotConfig);
  jw.u32("visualDebugRx", visualDebugRxCount);
  jw.u32("visualDebugStaleMs", visualDebugLastMs == 0 ? 999999UL : (now - visualDebugLastMs));
  jw.finish();
  return s;
}


static String lab3f8RawHex(const uint8_t *data, uint8_t dlc) {
  return canFrameHexArduino(data, dlc);
}

static String ulcStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  uint8_t alcMode, blindMode, ulcOffHighwayMode;
  uint32_t ulcOffTxOk, ulcOffTxFail, ulcOffBlocked, ulcOffLastTxMs;
  bool ulcOffLastTxValid;
  uint8_t ulcOffLastTxRaw;
  bool noConfirmEnabled, stockStalkConfirm, stockStalkConfirmValid, noConfirmLastTxValid, noConfirmLastTxBit1;
  uint8_t noConfirmTimingMode;
  uint32_t txOk, txFail, blocked, driverAssistLast;
  uint32_t noConfirmTxOk, noConfirmTxFail, noConfirmTxBOk, noConfirmTxBFail;
  uint32_t noConfirmBlocked, noConfirmBlockedB, noConfirmLastTxMs;
  bool driverAssistBValid;
  uint32_t driverAssistRxB, driverAssistBMs, driverAssistBPeriod;
  uint8_t driverAssistBDlc, driverAssistBData[8];
  bool autoLcEnabled, autoLcAValid, autoLcBValid, autoLcLastValid;
  uint8_t autoLcTargetBus, autoLcARaw, autoLcBRaw, autoLcLastBus, autoLcLastRaw;
  uint32_t autoLcAMs, autoLcBMs, autoLcRxA, autoLcRxB, autoLcTxAOk, autoLcTxAFail, autoLcTxBOk, autoLcTxBFail, autoLcBlockedA, autoLcBlockedB, autoLcLastMs;
  portENTER_CRITICAL(&lab3f8Mux);
  alcMode = lab3f8AlcMode;
  blindMode = lab3f8UlcBlindMode;
  ulcOffHighwayMode = lab3f8UlcOffHighwayMode;
  txOk = lab3f8TxOk;
  txFail = lab3f8TxFail;
  blocked = lab3f8GateBlocked;
  ulcOffTxOk = ulcOffHighwayTxOk;
  ulcOffTxFail = ulcOffHighwayTxFail;
  ulcOffBlocked = ulcOffHighwayGateBlocked;
  ulcOffLastTxValid = ulcOffHighwayLastTxValid;
  ulcOffLastTxRaw = ulcOffHighwayLastTxRaw;
  ulcOffLastTxMs = ulcOffHighwayLastTxMs;
  noConfirmEnabled = ulcNoConfirmEnabled;
  stockStalkConfirm = uiUlcStalkConfirm;
  stockStalkConfirmValid = false;
  noConfirmTimingMode = ulcNoConfirmTimingMode;
  noConfirmTxOk = ulcNoConfirmTxOk;
  noConfirmTxFail = ulcNoConfirmTxFail;
  noConfirmTxBOk = ulcNoConfirmTxBOk;
  noConfirmTxBFail = ulcNoConfirmTxBFail;
  noConfirmBlocked = ulcNoConfirmGateBlocked;
  noConfirmBlockedB = ulcNoConfirmGateBlockedB;
  noConfirmLastTxValid = ulcNoConfirmLastTxValid;
  noConfirmLastTxBit1 = ulcNoConfirmLastTxBit1;
  noConfirmLastTxMs = ulcNoConfirmLastTxMs;
  driverAssistLast = uiDriverAssistLastRxMs;
  driverAssistBValid = lab3f8CanBValid;
  driverAssistRxB = lab3f8CanBRx;
  driverAssistBMs = lab3f8CanBLastMs;
  driverAssistBPeriod = lab3f8CanBPeriodMs;
  driverAssistBDlc = lab3f8CanBDlc;
  memcpy(driverAssistBData, lab3f8CanBData, 8);
  portEXIT_CRITICAL(&lab3f8Mux);
  portENTER_CRITICAL(&autoLc293Mux);
  autoLcEnabled = uiAutoLaneChangeEnabled;
  autoLcTargetBus = uiAutoLaneChangeTargetBus;
  autoLcAValid = uiAutoLaneChangeStockAValid;
  autoLcBValid = uiAutoLaneChangeStockBValid;
  autoLcARaw = uiAutoLaneChangeStockARaw;
  autoLcBRaw = uiAutoLaneChangeStockBRaw;
  autoLcAMs = uiAutoLaneChangeStockAMs;
  autoLcBMs = uiAutoLaneChangeStockBMs;
  autoLcRxA = uiAutoLaneChangeRxA;
  autoLcRxB = uiAutoLaneChangeRxB;
  autoLcTxAOk = uiAutoLaneChangeTxAOk;
  autoLcTxAFail = uiAutoLaneChangeTxAFail;
  autoLcTxBOk = uiAutoLaneChangeTxBOk;
  autoLcTxBFail = uiAutoLaneChangeTxBFail;
  autoLcBlockedA = uiAutoLaneChangeGateBlockedA;
  autoLcBlockedB = uiAutoLaneChangeGateBlockedB;
  autoLcLastValid = uiAutoLaneChangeLastTxValid;
  autoLcLastBus = uiAutoLaneChangeLastTxBus;
  autoLcLastRaw = uiAutoLaneChangeLastTxRaw;
  autoLcLastMs = uiAutoLaneChangeLastTxMs;
  portEXIT_CRITICAL(&autoLc293Mux);

  uint8_t state4;
  bool dasStateValid;
  uint32_t dasLast;
  portENTER_CRITICAL(&stateMux);
  state4 = dasAutopilotState4;
  dasStateValid = dasAutopilotStateValid;
  dasLast = lastDASStatusMillis;
  portEXIT_CRITICAL(&stateMux);

  const bool gate = lab3f8AutosteerGateOpen(now);
  const bool policyGate = lab3f8ApPolicyGateOpen(true);
  const bool noConfirmSupported = activeProfileUlcNoConfirmSupported();
  const bool noConfirmGate = ulcNoConfirmGateOpen();
  const bool autoLcGate = uiAutoLaneChangeGateOpen();
  const uint32_t dasAge = dasLast == 0 ? 999999UL : (uint32_t)(now - dasLast);
  const uint32_t rxAge = driverAssistLast == 0 ? 999999UL : (uint32_t)(now - driverAssistLast);
  const uint32_t noConfirmLastTxAge = (!noConfirmLastTxValid || noConfirmLastTxMs == 0) ? 999999UL : (uint32_t)(now - noConfirmLastTxMs);
  const uint32_t ulcOffLastTxAge = (!ulcOffLastTxValid || ulcOffLastTxMs == 0) ? 999999UL : (uint32_t)(now - ulcOffLastTxMs);
  const uint32_t autoLcAAge = (!autoLcAValid || autoLcAMs == 0) ? 999999UL : (uint32_t)(now - autoLcAMs);
  const uint32_t autoLcBAge = (!autoLcBValid || autoLcBMs == 0) ? 999999UL : (uint32_t)(now - autoLcBMs);
  const uint32_t autoLcLastAge = (!autoLcLastValid || autoLcLastMs == 0) ? 999999UL : (uint32_t)(now - autoLcLastMs);
  const char *canBName = activeProfileCanBName();
  const uint32_t driverAssistBAge = (!driverAssistBValid || driverAssistBMs == 0) ? 999999UL : (uint32_t)(now - driverAssistBMs);
  const uint32_t driverAssistBHzDeci = driverAssistBPeriod ? (10000u + driverAssistBPeriod / 2u) / driverAssistBPeriod : 0u;
  if (driverAssistBValid && driverAssistBDlc >= 1) {
    stockStalkConfirm = getBit(driverAssistBData, 1);
    stockStalkConfirmValid = true;
  }

  String s;
  s.reserve(4200);
  JsonWriterArduino jw(s);
  jw.boolean("anyOverride", lab3f8AnyOverrideSelected());
  jw.boolean("gateOpen", gate);
  jw.string("gateRule", "AUTOSTEER_ONLY");
  jw.i32("dasState", (int32_t)(state4));
  jw.boolean("dasStateValid", dasStateValid);
  jw.u32("dasAgeMs", (uint32_t)(dasAge));
  jw.i32("alcMode", (int32_t)(alcMode));
  jw.i32("ulcBlindMode", (int32_t)(blindMode));
  jw.i32("ulcOffHighwayMode", (int32_t)(ulcOffHighwayMode));
  jw.boolean("policyGateOpen", policyGate);
  jw.boolean("stockAlcOffHighway", uiAlcOffHighwayEnable);
  jw.boolean("stockUlcOffHighway", uiUlcOffHighway);
  jw.i32("stockUlcBlindSpot", (int32_t)(uiUlcBlindSpotConfig));
  jw.u32("ulcOffHighwayTxOk", (uint32_t)(ulcOffTxOk));
  jw.u32("ulcOffHighwayTxFail", (uint32_t)(ulcOffTxFail));
  jw.u32("ulcOffHighwayBlocked", (uint32_t)(ulcOffBlocked));
  jw.boolean("ulcOffHighwayLastTxValid", ulcOffLastTxValid);
  jw.i32("ulcOffHighwayLastTxRaw", (int32_t)(ulcOffLastTxRaw));
  jw.u32("ulcOffHighwayLastTxAgeMs", (uint32_t)(ulcOffLastTxAge));
  jw.u32("rxAgeMs", (uint32_t)(rxAge));
  jw.u32("txOk", (uint32_t)(txOk));
  jw.u32("txFail", (uint32_t)(txFail));
  jw.u32("gateBlocked", (uint32_t)(blocked));
  jw.boolean("stalkConfirmSupported", noConfirmSupported);
  jw.boolean("stalkConfirmEnabled", noConfirmEnabled);
  jw.i32("stalkConfirmTimingMode", (int32_t)(noConfirmTimingMode));
  jw.boolean("stalkConfirmGateOpen", noConfirmGate);
  jw.string("stalkConfirmRoute", activeProfileIsModelS2017() ? "CAN A / Party / 0x3E8" : "CAN B / Chassis");
  jw.string("stalkConfirmCanAName", activeProfileCanAName());
  jw.u32("driverAssistPhysicalBus", activeProfileIsModelS2017() ? 1u : 2u);
  jw.string("stalkConfirmCanBName", canBName);
  jw.boolean("stockStalkConfirmValid", stockStalkConfirmValid);
  jw.i32("stockStalkConfirm", stockStalkConfirmValid ? (stockStalkConfirm ? 1 : 0) : -1);
  jw.raw("forcedStalkConfirm", "0");
  jw.u32("stalkConfirmTxOk", (uint32_t)(noConfirmTxOk));
  jw.u32("stalkConfirmTxFail", (uint32_t)(noConfirmTxFail));
  jw.u32("stalkConfirmTxBOk", (uint32_t)(noConfirmTxBOk));
  jw.u32("stalkConfirmTxBFail", (uint32_t)(noConfirmTxBFail));
  jw.u32("stalkConfirmBlocked", (uint32_t)(noConfirmBlocked));
  jw.u32("stalkConfirmBlockedB", (uint32_t)(noConfirmBlockedB));
  jw.boolean("stalkConfirmLastTxValid", noConfirmLastTxValid);
  jw.u32("stalkConfirmLastTxBit1", noConfirmLastTxBit1 ? 1u : 0u);
  jw.u32("stalkConfirmLastTxAgeMs", (uint32_t)(noConfirmLastTxAge));
  jw.u32("driverAssistRxB", (uint32_t)(driverAssistRxB));
  jw.u32("driverAssistAgeBMs", (uint32_t)(driverAssistBAge));
  jw.fixed("driverAssistHzB", (int32_t)driverAssistBHzDeci, 1u);
  jw.i32("driverAssistBit1B", driverAssistBValid && driverAssistBDlc ? (getBit(driverAssistBData, 1) ? 1 : 0) : -1);
  jw.string("driverAssistRawB", lab3f8RawHex(driverAssistBData, driverAssistBValid ? driverAssistBDlc : 0));
  jw.boolean("autoLaneChangeEnabled", autoLcEnabled);
  jw.i32("autoLaneChangeTargetBus", (int32_t)(autoLcTargetBus));
  jw.boolean("autoLaneChangeGateOpen", autoLcGate);
  jw.boolean("autoLaneChangeStockAValid", autoLcAValid);
  jw.i32("autoLaneChangeStockARaw", (int32_t)(autoLcARaw));
  jw.u32("autoLaneChangeStockAAgeMs", (uint32_t)(autoLcAAge));
  jw.u32("autoLaneChangeRxA", (uint32_t)(autoLcRxA));
  jw.boolean("autoLaneChangeStockBValid", autoLcBValid);
  jw.i32("autoLaneChangeStockBRaw", (int32_t)(autoLcBRaw));
  jw.u32("autoLaneChangeStockBAgeMs", (uint32_t)(autoLcBAge));
  jw.u32("autoLaneChangeRxB", (uint32_t)(autoLcRxB));
  jw.u32("autoLaneChangeTxAOk", (uint32_t)(autoLcTxAOk));
  jw.u32("autoLaneChangeTxAFail", (uint32_t)(autoLcTxAFail));
  jw.u32("autoLaneChangeTxBOk", (uint32_t)(autoLcTxBOk));
  jw.u32("autoLaneChangeTxBFail", (uint32_t)(autoLcTxBFail));
  jw.u32("autoLaneChangeBlockedA", (uint32_t)(autoLcBlockedA));
  jw.u32("autoLaneChangeBlockedB", (uint32_t)(autoLcBlockedB));
  jw.boolean("autoLaneChangeLastTxValid", autoLcLastValid);
  jw.i32("autoLaneChangeLastTxBus", (int32_t)(autoLcLastBus));
  jw.i32("autoLaneChangeLastTxRaw", (int32_t)(autoLcLastRaw));
  jw.u32("autoLaneChangeLastTxAgeMs", (uint32_t)(autoLcLastAge));
  jw.finish();
  return s;
}

static const char* r79RuntimeReasonNameForUi(const R79RuntimeStatus &status) {
  switch (status.state) {
    case R79_TX_STATE_SUSPENDED:
      return status.postApOffHold ? "AP OFF" : r79TxReasonNamePure(status.decision.reason);
    case R79_TX_STATE_WAIT_TEMPLATE:
    case R79_TX_STATE_CAN_OFFLINE:
    case R79_TX_STATE_ADMIN_HOLD:
    case R79_TX_STATE_AP_BLOCKED:
    case R79_TX_STATE_AP_WAIT:
    case R79_TX_STATE_AP_UNKNOWN:
      return r79RuntimeStateName(status.state);
    default:
      return r79TxReasonNamePure(status.decision.reason);
  }
}

static String r79ApControlStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  portENTER_CRITICAL(&stateMux);
  const R79ApGateConfigPure config = r79ApGateConfig;
  const R79ApGateDecisionPure gate = r79ApGateDecisionLocked(now);
  const bool ap = dasStateApActivePure(dasAutopilotStateValid, dasAutopilotState4);
  portEXIT_CRITICAL(&stateMux);
  String s; s.reserve(240);
  JsonWriterArduino jw(s);
  jw.boolean("enabled", config.enabled);
  jw.boolean("allowManualDriving", config.allowManualDriving);
  jw.u32("mode", config.mode);
  jw.u32("delaySeconds", config.delaySeconds);
  jw.boolean("apActive", ap);
  jw.boolean("gateAllowed", gate.allowed);
  jw.string("gateReason", r79ApGateReasonName(gate.reason));
  jw.u32("remainingMs", gate.remainingMs);
  jw.finish();
  return s;
}

static String r79StatsToJson() {
  const uint32_t now = (uint32_t)millis();
  const R79RuntimeStatus runtime = r79RuntimeStatusSnapshot(now);
  uint8_t bit18Policy, transportMode, mode1WaitMode, stockBit43, effectiveBit43;
  bool stockValid, lastTxValid, dmsNagEnabled, mode1Reinject, mode2Reinject;
  bool hw3Enabled;
  uint8_t stockBit47;
  uint16_t mode1Delay, mode2Delay;
  uint32_t bit43Rx0, bit43Rx1, bit43Changes;
  uint32_t rx, txOk, txFail, fastAttempts, fastOk, fastFail;
  uint32_t periodicOk, periodicFail, quietArm, quietFire, quietGuard;
  uint32_t dmsOnlyOk, dmsOnlyFail, dmsBlockedByR79;
  portENTER_CRITICAL(&r79LabMux);
  bit18Policy = r79Bit18Policy;
  transportMode = r79ModeSanitizePure(r79TransportMode);
  mode1WaitMode = r79Mode1WaitModeSanitizePure(r79Mode1TxWaitMode);
  mode1Reinject = r79Mode1ReinjectEnabled;
  mode1Delay = r79FixedQuietDelaySanitizePure(r79Mode1DelayMs);
  mode2Reinject = r79Mode2ReinjectEnabled;
  mode2Delay = r79Mode2DelayMs;
  hw3Enabled = r79Hw3Enabled;
  stockBit47 = (r79LabLastStockRaw[5] >> 7) & 1u;
  stockValid = r79LabStockValid;
  lastTxValid = r79LabLastTxValid;
  stockBit43 = r79LabStockCabinCamera;
  effectiveBit43 = r79LabEffectiveCabinCamera;
  bit43Rx0 = r79LabBit43Rx0;
  bit43Rx1 = r79LabBit43Rx1;
  bit43Changes = r79LabBit43Changes;
  rx = r79Lab3fdRx;
  txOk = r79LabTxOk;
  txFail = r79LabTxFail;
  fastAttempts = r79FastEchoAttempts;
  fastOk = r79FastEchoTxOk;
  fastFail = r79FastEchoTxFail;
  periodicOk = r79LabPeriodicTxOk;
  periodicFail = r79LabPeriodicTxFail;
  quietArm = r79QuietArmCount;
  quietFire = r79QuietFireCount;
  quietGuard = r79QuietGuardSkip;
  dmsOnlyOk = r79DmsOnlyTxOk;
  dmsOnlyFail = r79DmsOnlyTxFail;
  dmsBlockedByR79 = r79DmsOnlyBlockedByR79;
  portEXIT_CRITICAL(&r79LabMux);
  dmsNagEnabled = driverMonitoringControlSnapshot();

  String s;
  s.reserve(760);
  JsonWriterArduino jw(s);
  jw.boolean("fixedPolicy", true);
  jw.u32("mode", transportMode);
  jw.string("modeName", transportMode == R79_MODE_2_PURE ? "Mode 2" : "Mode 1");
  jw.string("transport", transportMode == R79_MODE_2_PURE
      ? "MUX1_FAST_ECHO_0MS"
      : (mode1WaitMode == R79_MODE1_FAST_ECHO_PURE
          ? "D9_MUX1_FAST_ECHO_0MS" : "D9_MUX1_2MS_WAIT"));
  if (transportMode == R79_MODE_2_PURE) {
    jw.string("periodic", mode2Reinject ? "OPTIONAL_MUX2_REINJECTION" : "OFF");
  } else {
    if (mode1Reinject) {
      String periodic = "MUX2_PLUS_";
      periodic += (unsigned int)mode1Delay;
      periodic += "MS_1X";
      jw.string("periodic", periodic);
    } else {
      jw.string("periodic", "OFF");
    }
  }
  jw.u32("mode1TxWaitMode", mode1WaitMode);
  jw.boolean("mode1ReinjectEnabled", mode1Reinject);
  jw.u32("mode1DelayMs", mode1Delay);
  jw.boolean("mode2ReinjectEnabled", mode2Reinject);
  jw.u32("mode2DelayMs", mode2Delay);
  jw.u32("bit18Mode", transportMode == R79_MODE_2_PURE
      ? R79_BIT18_STOCK_PURE : bit18Policy);
  jw.string("bit18ModeName", transportMode == R79_MODE_2_PURE
      ? "STOCK" : (bit18Policy == R79_BIT18_STOCK_PURE ? "STOCK" : "FORCE_0"));
  jw.u32("bit19", 0u);
  const bool hw3Supported = activeProfileR79Hw3Supported();
  const bool hw3Active = hw3Enabled && hw3Supported;
  jw.boolean("hw3Enabled", hw3Enabled);
  jw.boolean("hw3Supported", hw3Supported);
  jw.boolean("hw3Active", hw3Active);
  jw.string("bit47ModeName", hw3Active ? "STOCK" : "FORCE_1");
  jw.boolean("stockBit47Valid", stockValid);
  jw.u32("stockBit47", stockBit47);
  jw.boolean("bit47Valid", !hw3Active || stockValid);
  jw.u32("bit47", hw3Active ? stockBit47 : 1u);
  jw.boolean("dmsNagSupported", activeProfileDmsNagSupported());
  jw.boolean("dmsNagEnabled", dmsNagEnabled);
  jw.boolean("dmsNagActive", r79DmsControlActive());
  jw.boolean("stockBit43Valid", stockValid);
  jw.u32("stockBit43", stockBit43);
  jw.boolean("effectiveBit43Valid", lastTxValid);
  jw.u32("effectiveBit43", effectiveBit43);
  jw.u32("bit43Rx0", bit43Rx0);
  jw.u32("bit43Rx1", bit43Rx1);
  jw.u32("bit43Changes", bit43Changes);
  jw.string("runtimeState", r79RuntimeStateName(runtime.state));
  jw.u32("apWaitRemainingMs", runtime.apGate.remainingMs);
  jw.string("apGateReason", r79ApGateReasonName(runtime.apGate.reason));
  jw.boolean("stockTemplateValid", stockValid);
  jw.u32("stockMux1Rx", rx);
  jw.u32("txOk", txOk);
  jw.u32("txFail", txFail);
  jw.u32("fastAttempts", fastAttempts);
  jw.u32("fastTxOk", fastOk);
  jw.u32("fastTxFail", fastFail);
  jw.u32("periodicTxOk", periodicOk);
  jw.u32("periodicTxFail", periodicFail);
  jw.u32("quietArm", quietArm);
  jw.u32("quietFire", quietFire);
  jw.u32("quietGuardSkip", quietGuard);
  jw.u32("dmsOnlyTxOk", dmsOnlyOk);
  jw.u32("dmsOnlyTxFail", dmsOnlyFail);
  jw.u32("dmsOnlyBlockedByR79", dmsBlockedByR79);
  jw.finish();
  return s;
}

static constexpr uint32_t CAN_TRAFFIC_UI_FRESH_MS = 1500;

struct CanTrafficUiSnapshot {
  bool mcpSeen;
  bool twaiSeen;
  bool mcpOnline;
  bool twaiOnline;
  uint32_t mcpAgeMs;
  uint32_t twaiAgeMs;
};

static CanTrafficUiSnapshot canTrafficUiSnapshot() {
  const uint32_t now = (uint32_t)millis();
  const uint32_t lastA = lastCanAFrameMs;
  const uint32_t lastB = lastCanBFrameMs;
  CanTrafficUiSnapshot t = {};
  t.mcpSeen = lastA != 0;
  t.twaiSeen = lastB != 0;
  t.mcpAgeMs = t.mcpSeen ? (uint32_t)(now - lastA) : 0;
  t.twaiAgeMs = t.twaiSeen ? (uint32_t)(now - lastB) : 0;
  t.mcpOnline = t.mcpSeen && t.mcpAgeMs <= CAN_TRAFFIC_UI_FRESH_MS;
  t.twaiOnline = t.twaiSeen && t.twaiAgeMs <= CAN_TRAFFIC_UI_FRESH_MS;
  return t;
}

static String canTrafficStatsToJson() {
  const CanTrafficUiSnapshot t = canTrafficUiSnapshot();
  uint32_t overflowCount, overflowLastMs;
  uint8_t overflowLastFlags;
  mcpRxOverflowSnapshot(overflowCount, overflowLastMs, overflowLastFlags);
  String s;
  s.reserve(384);
  JsonWriterArduino jw(s);
  jw.boolean("mcpTrafficSeen", t.mcpSeen);
  writeCanAStartupDiagnostics(jw);
  jw.boolean("mcpTrafficOnline", t.mcpOnline);
  jw.u32("mcpTrafficAgeMs", t.mcpAgeMs);
  jw.boolean("twaiTrafficSeen", t.twaiSeen);
  jw.boolean("twaiTrafficOnline", t.twaiOnline);
  jw.u32("twaiTrafficAgeMs", t.twaiAgeMs);
  jw.u32("trafficFreshMs", CAN_TRAFFIC_UI_FRESH_MS);
  jw.u32("mcpRxOverflowCount", overflowCount);
  jw.u32("mcpRxOverflowLastAgeMs", overflowLastMs ? millis() - overflowLastMs : 999999UL);
  jw.u32("mcpRxOverflowLastFlags", overflowLastFlags);
  jw.finish();
  return s;
}

static String systemStatsToJson() {
  String s;
  s.reserve(5200);
  JsonWriterArduino jw(s);
  const uint32_t freeHeap = ESP.getFreeHeap();
  const uint32_t minFreeHeap = ESP.getMinFreeHeap();
  const uint32_t largestHeapBlock = ESP.getMaxAllocHeap();
  const uint32_t stackCanA = canTaskMcpHandle ? (uint32_t)uxTaskGetStackHighWaterMark(canTaskMcpHandle) : 0;
  const uint32_t stackCanB = canTaskTwaiHandle ? (uint32_t)uxTaskGetStackHighWaterMark(canTaskTwaiHandle) : 0;
  const uint32_t stackCanSup = canSupervisorHandle ? (uint32_t)uxTaskGetStackHighWaterMark(canSupervisorHandle) : 0;
  const uint32_t stackWeb = webTaskHandle ? (uint32_t)uxTaskGetStackHighWaterMark(webTaskHandle) : 0;
  const uint32_t stackS3xy = s3xyTaskHandle ? (uint32_t)uxTaskGetStackHighWaterMark(s3xyTaskHandle) : 0;
  twai_status_info_t twaiNow = {};
  const bool twaiStatusOk = (twai_get_status_info(&twaiNow) == ESP_OK);
  CanTwaiRecoverySnapshot busOffSnap = {};
  uint32_t twaiBusOffCount, twaiStoppedCount, twaiLocalRecoveryStartCount;
  uint32_t twaiRecoveryStartFailCount, twaiRestartOkCount, twaiRestartFailCount;
  uint32_t twaiLastEventMs, lastRxGapMs, maxRxGapMs;
  uint8_t twaiLastEventReason, lastHardDiagReason;
  uint8_t taskHeartbeatLastCause;
  uint32_t taskHeartbeatLastAgeAms, taskHeartbeatLastAgeBms;
  uint32_t taskHeartbeatTimeoutCountA, taskHeartbeatTimeoutCountB, taskHeartbeatTimeoutCountBoth;
  CanTaskTimeoutSnapshotPure taskSnapshotA = {};
  CanTaskTimeoutSnapshotPure taskSnapshotB = {};
  portENTER_CRITICAL(&canRecoveryMux);
  busOffSnap = canTwaiLastBusOffSnapshot;
  twaiBusOffCount = canTwaiBusOffCount;
  twaiStoppedCount = canTwaiStoppedCount;
  twaiLocalRecoveryStartCount = canTwaiLocalRecoveryStartCount;
  twaiRecoveryStartFailCount = canTwaiRecoveryStartFailCount;
  twaiRestartOkCount = canTwaiRestartOkCount;
  twaiRestartFailCount = canTwaiRestartFailCount;
  twaiLastEventReason = canTwaiLastEventReason;
  twaiLastEventMs = canTwaiLastEventMs;
  lastHardDiagReason = canLastHardDiagReason;
  lastRxGapMs = canBLastRxGapMs;
  maxRxGapMs = canBMaxRxGapMs;
  taskHeartbeatLastCause = canTaskHeartbeatLastCause;
  taskHeartbeatLastAgeAms = canTaskHeartbeatLastAgeAms;
  taskHeartbeatLastAgeBms = canTaskHeartbeatLastAgeBms;
  taskHeartbeatTimeoutCountA = canTaskHeartbeatTimeoutCountA;
  taskHeartbeatTimeoutCountB = canTaskHeartbeatTimeoutCountB;
  taskHeartbeatTimeoutCountBoth = canTaskHeartbeatTimeoutCountBoth;
  taskSnapshotA = canTaskHeartbeatLastSnapshotA;
  taskSnapshotB = canTaskHeartbeatLastSnapshotB;
  portEXIT_CRITICAL(&canRecoveryMux);
  const uint32_t statsNow = (uint32_t)millis();
  const bool canARecordCurrent =
      canBusOffPersistenceBoot[0] == CAN_BUS_OFF_BOOT_CURRENT;
  const bool canBRecordCurrent =
      canBusOffPersistenceBoot[1] == CAN_BUS_OFF_BOOT_CURRENT;
  jw.string("fwVersion", FW_VERSION);
  jw.string("otaImageState", otaRollbackStateName());
  jw.u32("freeHeap", freeHeap);
  jw.u32("minFreeHeap", minFreeHeap);
  jw.u32("largestHeapBlock", largestHeapBlock);
  jw.u32("stackCanA", stackCanA);
  jw.u32("stackCanB", stackCanB);
  jw.u32("stackCanSup", stackCanSup);
  jw.u32("stackWeb", stackWeb);
  jw.u32("stackS3xy", stackS3xy);
  jw.u32("webBeat", (uint32_t)webBeat);
  jw.u32("webLoopLastGapMs", (uint32_t)webLoopLastGapMs);
  jw.u32("webLoopMaxGapMs", (uint32_t)webLoopMaxGapMs);
  jw.u32("webLoopSlowCount", (uint32_t)webLoopSlowCount);
  jw.u32("webLoopSlowThresholdMs", (uint32_t)WEB_LOOP_SLOW_MS);
  jw.u32("webLoopMaxGapStage", (uint32_t)webLoopMaxGapStage);
  jw.u32("webLoopMaxGapStageMs", (uint32_t)(webLoopMaxGapUs / 1000u));
  jw.u32("webStageHttpMaxMs", (uint32_t)(webLoopStageMaxUs[WEB_STAGE_HTTP] / 1000u));
  jw.u32("webStagePortalMaxMs", (uint32_t)(webLoopStageMaxUs[WEB_STAGE_PORTAL] / 1000u));
  jw.u32("webStageUplinkMaxMs", (uint32_t)(webLoopStageMaxUs[WEB_STAGE_UPLINK] / 1000u));
  jw.u32("webStageIdleMaxMs", (uint32_t)(webLoopStageMaxUs[WEB_STAGE_IDLE] / 1000u));
  jw.u32("webStageHttpSlow", (uint32_t)webLoopSlowStageCount[WEB_STAGE_HTTP]);
  jw.u32("webStagePortalSlow", (uint32_t)webLoopSlowStageCount[WEB_STAGE_PORTAL]);
  jw.u32("webStageUplinkSlow", (uint32_t)webLoopSlowStageCount[WEB_STAGE_UPLINK]);
  jw.u32("webStageIdleSlow", (uint32_t)webLoopSlowStageCount[WEB_STAGE_IDLE]);
  jw.boolean("s3xyDiagnosticsEnabled", S3XY_DIAGNOSTICS_ENABLED);
  jw.u32("s3xyLogCapacity", (uint32_t)(S3XY_DIAGNOSTICS_ENABLED ? (unsigned)S3XY_LOG_MAX : 0U));
  jw.u32("uptimeS", (uint32_t)((millis() - bootTime) / 1000));
  jw.boolean("mcpReady", mcpReady);
  jw.u32("mcpState", (uint32_t)(mcpState));
  jw.boolean("canAAbsent", canAAbsent);
  jw.boolean("twaiReady", twaiReady);
  const CanTrafficUiSnapshot traffic = canTrafficUiSnapshot();
  jw.boolean("mcpTrafficSeen", traffic.mcpSeen);
  writeCanAStartupDiagnostics(jw);
  jw.boolean("mcpTrafficOnline", traffic.mcpOnline);
  jw.u32("mcpTrafficAgeMs", (uint32_t)(traffic.mcpAgeMs));
  jw.boolean("twaiTrafficSeen", traffic.twaiSeen);
  jw.boolean("twaiTrafficOnline", traffic.twaiOnline);
  jw.u32("twaiTrafficAgeMs", (uint32_t)(traffic.twaiAgeMs));
  jw.u32("trafficFreshMs", (uint32_t)(CAN_TRAFFIC_UI_FRESH_MS));
  uint32_t mcpOverflowCount, mcpOverflowLastMs;
  uint8_t mcpOverflowLastFlags;
  mcpRxOverflowSnapshot(mcpOverflowCount, mcpOverflowLastMs, mcpOverflowLastFlags);
  jw.u32("mcpRxOverflowCount", (uint32_t)(mcpOverflowCount));
  jw.u32("mcpRxOverflowLastAgeMs", (uint32_t)((mcpOverflowLastMs ? millis() - mcpOverflowLastMs : 999999UL)));
  jw.u32("mcpRxOverflowLastFlags", (uint32_t)(mcpOverflowLastFlags));
  jw.u32("canARxFramesProcessed", (uint32_t)canARxDiagnostics.framesProcessed);
  jw.u32("canARxMaxFramesPerLoop", (uint32_t)canARxDiagnostics.maxFramesPerLoop);
  jw.u32("canARxBudgetExhaustedLoops", (uint32_t)canARxDiagnostics.budgetExhaustedLoops);
  jw.u32("mcpRx0OverflowObservations", (uint32_t)canARxDiagnostics.rx0OverflowObservations);
  jw.u32("mcpRx1OverflowObservations", (uint32_t)canARxDiagnostics.rx1OverflowObservations);
  jw.u32("mcpRxFramesAtLastOverflow", (uint32_t)canARxDiagnostics.framesAtLastOverflow);
  jw.u32("mcpRxBudgetHitsAtLastOverflow", (uint32_t)canARxDiagnostics.budgetExhaustedAtLastOverflow);
  CanABusOffSnapshot canASnap = {};
  uint8_t canATraceFrozenCountLocal = 0;
  uint32_t canATraceFrozenMsLocal = 0, canATraceBusOffOrdinalLocal = 0;
  portENTER_CRITICAL(&canATxTraceMux);
  canASnap = canALastBusOffSnapshot;
  canATraceFrozenCountLocal = canATxTraceFrozenCount;
  canATraceFrozenMsLocal = canATxTraceFrozenMs;
  canATraceBusOffOrdinalLocal = canATxTraceFrozenBusOffOrdinal;
  portEXIT_CRITICAL(&canATxTraceMux);
  jw.u32("mcpErrorFlags", (uint32_t)(mcpLastErrorFlags));
  jw.u32("mcpErrorFlagsAgeMs", (uint32_t)((mcpLastErrorFlagsMs ? statsNow - mcpLastErrorFlagsMs : 999999UL)));
  jw.u32("mcpTxFailConsecutive", (uint32_t)(mcpTxFailConsecutive));
  jw.u32("mcpTxOk", (uint32_t)(mcpTxOk));
  jw.u32("mcpTxFail", (uint32_t)(mcpTxFail));
  jw.u32("mcpLastRecoverAgeMs", (uint32_t)((lastMcpRecoverMs ? statsNow - lastMcpRecoverMs : 999999UL)));
  jw.u32("mcpBusOffCount", (uint32_t)(canAMcpBusOffCount));
  jw.boolean("mcpBusOffSnapshotValid", canASnap.valid);
  jw.u32("mcpBusOffSnapshotAgeMs", (uint32_t)((canASnap.valid && canARecordCurrent ? statsNow - canASnap.capturedMs : 999999UL)));
  jw.u32("mcpBusOffSnapshotEflg", (uint32_t)(canASnap.eflg));
  jw.u32("mcpBusOffSnapshotTxFailSeq", (uint32_t)(canASnap.txFailConsecutive));
  jw.u32("mcpBusOffSnapshotRxAgeMs", (uint32_t)(canASnap.rxAgeMs));
  jw.u32("mcpBusOffSnapshotRxOverflow", (uint32_t)(canASnap.rxOverflowCount));
  jw.u32("mcpBusOffSnapshotTxOk", (uint32_t)(canASnap.txOk));
  jw.u32("mcpBusOffSnapshotTxFail", (uint32_t)(canASnap.txFail));
  jw.u32("canATxTraceCount", (uint32_t)(canATraceFrozenCountLocal));
  jw.u32("canATxTraceAgeMs", (uint32_t)((canATraceFrozenMsLocal && canARecordCurrent ? statsNow - canATraceFrozenMsLocal : 999999UL)));
  jw.u32("canATxTraceBusOffOrdinal", (uint32_t)(canATraceBusOffOrdinalLocal));
  jw.beginObject("canABusOffRecord");
  jw.string("busOffRecordBoot", canBusOffRecordBootName(CAN_BUS_OFF_BUS_A_PURE));
  jw.u32("busOffEventUptimeMs", canATraceFrozenMsLocal);
  jw.string("busOffPersistState", canBusOffPersistStateName(CAN_BUS_OFF_BUS_A_PURE));
  jw.string("busOffPersistError", canBusOffPersistErrorName(CAN_BUS_OFF_BUS_A_PURE));
  jw.endObject();
  jw.u32("rtcBootCount", (uint32_t)(rtcBootCount));
  jw.u32("runtimeStatsResetCount", (uint32_t)(runtimeStatsResetCount));
  jw.u32("runtimeStatsLastResetMs", (uint32_t)(runtimeStatsLastResetMs));
  jw.u32("canHardReinit", (uint32_t)(canHardReinitCount));
  jw.u32("canHardReinitFail", (uint32_t)(canHardReinitFailCount));
  jw.i32("canLastHardReason", (int32_t)(canLastHardReinitReason));
  jw.i32("canLastHardDiagReason", (int32_t)(lastHardDiagReason));
  jw.string("canLastHardDiagReasonName", canRecoveryDiagnosticReasonName(lastHardDiagReason));
  jw.u32("canTaskHeartbeatLastCause", (uint32_t)taskHeartbeatLastCause);
  jw.string("canTaskHeartbeatLastCauseName", canTaskHeartbeatTimeoutCauseName(taskHeartbeatLastCause));
  jw.u32("canTaskHeartbeatLastAgeAms", (uint32_t)taskHeartbeatLastAgeAms);
  jw.u32("canTaskHeartbeatLastAgeBms", (uint32_t)taskHeartbeatLastAgeBms);
  jw.u32("canTaskHeartbeatTimeoutCountA", (uint32_t)taskHeartbeatTimeoutCountA);
  jw.u32("canTaskHeartbeatTimeoutCountB", (uint32_t)taskHeartbeatTimeoutCountB);
  jw.u32("canTaskHeartbeatTimeoutCountBoth", (uint32_t)taskHeartbeatTimeoutCountBoth);
  jw.string("canTaskSnapshotAStateName", taskHeartbeatLastCause
      ? canTaskStateName(taskSnapshotA.taskState) : "NONE");
  jw.string("canTaskSnapshotAStageName", canTaskStageNamePure(taskSnapshotA.stage));
  jw.u32("canTaskSnapshotAStageAgeMs", (uint32_t)taskSnapshotA.stageAgeMs);
  jw.u32("canTaskSnapshotAHeartbeatCount", (uint32_t)taskSnapshotA.heartbeatCount);
  jw.u32("canTaskSnapshotAMaxHeartbeatGapMs", (uint32_t)taskSnapshotA.maxHeartbeatGapMs);
  jw.u32("canTaskSnapshotALoopCount", (uint32_t)taskSnapshotA.loopCount);
  jw.u32("canTaskSnapshotALastLoopUs", (uint32_t)taskSnapshotA.lastLoopDurationUs);
  jw.u32("canTaskSnapshotAMaxLoopUs", (uint32_t)taskSnapshotA.maxLoopDurationUs);
  jw.u32("canTaskSnapshotAStackHighWater", (uint32_t)taskSnapshotA.stackHighWater);
  jw.string("canTaskSnapshotBStateName", taskHeartbeatLastCause
      ? canTaskStateName(taskSnapshotB.taskState) : "NONE");
  jw.string("canTaskSnapshotBStageName", canTaskStageNamePure(taskSnapshotB.stage));
  jw.u32("canTaskSnapshotBStageAgeMs", (uint32_t)taskSnapshotB.stageAgeMs);
  jw.u32("canTaskSnapshotBHeartbeatCount", (uint32_t)taskSnapshotB.heartbeatCount);
  jw.u32("canTaskSnapshotBMaxHeartbeatGapMs", (uint32_t)taskSnapshotB.maxHeartbeatGapMs);
  jw.u32("canTaskSnapshotBLoopCount", (uint32_t)taskSnapshotB.loopCount);
  jw.u32("canTaskSnapshotBLastLoopUs", (uint32_t)taskSnapshotB.lastLoopDurationUs);
  jw.u32("canTaskSnapshotBMaxLoopUs", (uint32_t)taskSnapshotB.maxLoopDurationUs);
  jw.u32("canTaskSnapshotBStackHighWater", (uint32_t)taskSnapshotB.stackHighWater);
  jw.boolean("canRecoverySleeping", recoverySleeping);
  jw.i32("twaiState", twaiStatusOk ? (int32_t)twaiNow.state : -1);
  jw.string("twaiStateName", twaiStatusOk ? twaiStateName(twaiNow.state) : "UNAVAILABLE");
  jw.u32("twaiBusOffCount", (uint32_t)(twaiBusOffCount));
  jw.u32("twaiStoppedCount", (uint32_t)(twaiStoppedCount));
  jw.u32("twaiLocalRecoveryStartCount", (uint32_t)(twaiLocalRecoveryStartCount));
  jw.u32("twaiRecoveryStartFailCount", (uint32_t)(twaiRecoveryStartFailCount));
  jw.u32("twaiRestartOkCount", (uint32_t)(twaiRestartOkCount));
  jw.u32("twaiRestartFailCount", (uint32_t)(twaiRestartFailCount));
  jw.i32("twaiLastEventReason", (int32_t)(twaiLastEventReason));
  jw.string("twaiLastEventReasonName", canRecoveryDiagnosticReasonName(twaiLastEventReason));
  jw.u32("twaiLastEventAgeMs", (uint32_t)((twaiLastEventMs ? statsNow - twaiLastEventMs : 999999UL)));
  jw.u32("canBLastRxGapMs", (uint32_t)(lastRxGapMs));
  jw.u32("canBMaxRxGapMs", (uint32_t)(maxRxGapMs));
  jw.u32("twaiTxErrorCounter", (uint32_t)((twaiStatusOk ? twaiNow.tx_error_counter : 0)));
  jw.u32("twaiRxErrorCounter", (uint32_t)((twaiStatusOk ? twaiNow.rx_error_counter : 0)));
  jw.u32("twaiTxFailedCount", (uint32_t)((twaiStatusOk ? twaiNow.tx_failed_count : 0)));
  jw.u32("twaiRxMissedCount", (uint32_t)((twaiStatusOk ? twaiNow.rx_missed_count : 0)));
  jw.u32("twaiRxOverrunCount", (uint32_t)((twaiStatusOk ? twaiNow.rx_overrun_count : 0)));
  jw.u32("twaiArbLostCount", (uint32_t)((twaiStatusOk ? twaiNow.arb_lost_count : 0)));
  jw.u32("twaiBusErrorCount", (uint32_t)((twaiStatusOk ? twaiNow.bus_error_count : 0)));
  jw.boolean("twaiBusOffSnapshotValid", busOffSnap.valid);
  jw.u32("twaiBusOffSnapshotAgeMs", (uint32_t)((busOffSnap.valid && canBRecordCurrent ? statsNow - busOffSnap.capturedMs : 999999UL)));
  jw.u32("twaiBusOffSnapshotRxGapMs", (uint32_t)(busOffSnap.rxGapMs));
  jw.u32("twaiBusOffSnapshotTxQueue", (uint32_t)(busOffSnap.msgsToTx));
  jw.u32("twaiBusOffSnapshotRxQueue", (uint32_t)(busOffSnap.msgsToRx));
  jw.u32("twaiBusOffSnapshotTxErr", (uint32_t)(busOffSnap.txErrorCounter));
  jw.u32("twaiBusOffSnapshotRxErr", (uint32_t)(busOffSnap.rxErrorCounter));
  jw.u32("twaiBusOffSnapshotTxFailed", (uint32_t)(busOffSnap.txFailedCount));
  jw.u32("twaiBusOffSnapshotRxMissed", (uint32_t)(busOffSnap.rxMissedCount));
  jw.u32("twaiBusOffSnapshotRxOverrun", (uint32_t)(busOffSnap.rxOverrunCount));
  jw.u32("twaiBusOffSnapshotArbLost", (uint32_t)(busOffSnap.arbLostCount));
  jw.u32("twaiBusOffSnapshotBusError", (uint32_t)(busOffSnap.busErrorCount));
  jw.u32("twaiBusOffSnapshotAlertSeenMask", busOffSnap.alertSeenMask);
  jw.u32("twaiBusOffSnapshotAlertBatchMask", busOffSnap.alertBatchMask);
  jw.u32("twaiBusOffSnapshotTxFailedAlertAgeMs",
         (busOffSnap.alertSeenMask & TWAI_ALERT_TX_FAILED)
             ? busOffSnap.txFailedAlertAgeMs : 999999UL);
  jw.u32("twaiBusOffSnapshotErrPassAlertAgeMs",
         (busOffSnap.alertSeenMask & TWAI_ALERT_ERR_PASS)
             ? busOffSnap.errPassAlertAgeMs : 999999UL);
  jw.u32("twaiBusOffSnapshotBusErrorAlertAgeMs",
         (busOffSnap.alertSeenMask & TWAI_ALERT_BUS_ERROR)
             ? busOffSnap.busErrorAlertAgeMs : 999999UL);
  uint8_t txTraceFrozenCount = 0;
  uint32_t txTraceFrozenMs = 0, txTraceBusOffOrdinal = 0;
  portENTER_CRITICAL(&canBTxTraceMux);
  txTraceFrozenCount = canBTxTraceFrozenCount;
  txTraceFrozenMs = canBTxTraceFrozenMs;
  txTraceBusOffOrdinal = canBTxTraceFrozenBusOffOrdinal;
  portEXIT_CRITICAL(&canBTxTraceMux);
  jw.u32("canBTxTraceCount", (uint32_t)(txTraceFrozenCount));
  jw.u32("canBTxTraceAgeMs", (uint32_t)((txTraceFrozenMs && canBRecordCurrent ? statsNow - txTraceFrozenMs : 999999UL)));
  jw.u32("canBTxTraceBusOffOrdinal", (uint32_t)(txTraceBusOffOrdinal));
  jw.beginObject("canBBusOffRecord");
  jw.string("busOffRecordBoot", canBusOffRecordBootName(CAN_BUS_OFF_BUS_B_PURE));
  jw.u32("busOffEventUptimeMs", txTraceFrozenMs);
  jw.string("busOffPersistState", canBusOffPersistStateName(CAN_BUS_OFF_BUS_B_PURE));
  jw.string("busOffPersistError", canBusOffPersistErrorName(CAN_BUS_OFF_BUS_B_PURE));
  jw.endObject();
  jw.u32("twaiTxQueueNow", (uint32_t)(twaiTxQueueNow));
  jw.u32("twaiTxQueueMax", (uint32_t)(twaiTxQueueMax));
  jw.u32("twaiRxQueueNow", (uint32_t)(twaiRxQueueNow));
  jw.u32("twaiRxQueueMax", (uint32_t)(twaiRxQueueMax));
  jw.u32("twaiNonSummonShed", (uint32_t)(twaiNonSummonShed));
  jw.boolean("otaInProgress", otaInProgress);
  jw.boolean("otaSuccess", otaSuccess);
  jw.boolean("otaError", otaError);
  jw.string("otaErrMsg", otaErrMsg);
  jw.string("otaStage", otaStage);
  jw.u32("otaUpdateError", otaUpdateError);
  jw.u32("otaAttempt", otaAttempt);
  jw.u32("otaBytes", otaBytes);
  jw.u32("otaTotal", otaTotal);
  jw.finish();
  return s;
}

// ─── Boot timing capture export ─────────────────────────────

static const char* bootCaptureHardReasonName(uint8_t reason) {
  switch (reason) {
    case CAN_SUP_HARD_ACQUIRE: return "ACQUIRE";
    case CAN_SUP_HARD_STALE:   return "STALE";
    case CAN_SUP_HARD_MANUAL:  return "MANUAL";
    default:                   return "UNKNOWN";
  }
}

static void bootCaptureAppendEvent(String &out, const char *event, uint32_t t, const String &detail = String()) {
  out += event;
  out += ",";
  if (t == BOOT_CAPTURE_UNSET) out += "-1";
  else out += String((unsigned long)t);
  out += ",\"";
  out += detail;
  out += "\"\n";
}

static String bootCaptureToCsv() {
  uint32_t canInitDone, canTasks, wifiReady, firstA, firstB;
  uint32_t first370, first370Torque, first399, first24A, first249;
  uint16_t first370Raw, first370TorqueRaw;
  uint8_t hardCount;
  uint32_t hardDropped;
  BootHardReinitEvent hard[BOOT_CAPTURE_HARD_MAX];

  portENTER_CRITICAL(&bootCaptureMux);
  canInitDone = bootCapCanInitDoneMs;
  canTasks = bootCapCanTasksStartedMs;
  wifiReady = bootCapWifiReadyMs;
  firstA = bootCapFirstCanAMs;
  firstB = bootCapFirstCanBMs;
  first370 = bootCapFirst370Ms;
  first370Torque = bootCapFirst370TorqueMs;
  first399 = bootCapFirst399Ms;
  first24A = bootCapFirstParty24AMs;
  first249 = bootCapFirstVh249Ms;
  first370Raw = bootCapFirst370Raw;
  first370TorqueRaw = bootCapFirst370TorqueRaw;
  hardCount = bootCapHardCount;
  hardDropped = bootCapHardDropped;
  for (uint8_t i = 0; i < hardCount && i < BOOT_CAPTURE_HARD_MAX; i++) hard[i] = bootCapHard[i];
  portEXIT_CRITICAL(&bootCaptureMux);

  String out;
  out.reserve(2200);
  out = "event,time_ms,detail\n";
  bootCaptureAppendEvent(out, "BOOT_SETUP_START", 0, String(FW_VERSION));
  bootCaptureAppendEvent(out, "CAN_INIT_DONE", canInitDone);
  bootCaptureAppendEvent(out, "CAN_RX_TASKS_STARTED", canTasks);
  bootCaptureAppendEvent(out, "WIFI_AP_READY", wifiReady);
  bootCaptureAppendEvent(out, "FIRST_CAN_A_ANY", firstA, "Party/MCP2515");
  bootCaptureAppendEvent(out, "FIRST_CAN_B_ANY", firstB, "VH/TWAI");

  String d370;
  if (first370Raw != 0xFFFF) {
    const int16_t centiNm = (int16_t)first370Raw - 2050;
    d370 = "raw=" + String((unsigned)first370Raw) + ";torque_nm=" + centiString((int32_t)centiNm);
  } else d370 = "not_seen";
  bootCaptureAppendEvent(out, "FIRST_PARTY_0x370", first370, d370);

  String dTorque;
  if (first370TorqueRaw != 0xFFFF) {
    const int16_t centiNm = (int16_t)first370TorqueRaw - 2050;
    dTorque = "abs_torque_ge_0.10Nm;raw=" + String((unsigned)first370TorqueRaw) + ";torque_nm=" + centiString((int32_t)centiNm);
  } else dTorque = "not_seen";
  bootCaptureAppendEvent(out, "FIRST_0x370_ABS_TORQUE_GE_0.10NM", first370Torque, dTorque);

  bootCaptureAppendEvent(out, "FIRST_PARTY_0x399", first399, "DAS/AP state");
  bootCaptureAppendEvent(out, "FIRST_PARTY_0x24A_DLC8", first24A, "DAS visual debug / Auto Blinker source");
  bootCaptureAppendEvent(out, "FIRST_VH_0x249_DLC4", first249, "SCCM stalk status");

  for (uint8_t i = 0; i < hardCount && i < BOOT_CAPTURE_HARD_MAX; i++) {
    String startName = "HARD_REINIT_" + String((unsigned)(i + 1)) + "_START";
    String endName = "HARD_REINIT_" + String((unsigned)(i + 1)) + "_END";
    String detail = "reason=" + String(bootCaptureHardReasonName(hard[i].reason));
    bootCaptureAppendEvent(out, startName.c_str(), hard[i].startMs, detail);
    String endDetail = detail + ";success=" + String(hard[i].success == 1 ? "1" : hard[i].success == 0 ? "0" : "in_progress");
    bootCaptureAppendEvent(out, endName.c_str(), hard[i].endMs, endDetail);
  }

  bootCaptureAppendEvent(out, "EXPORT", bootCaptureNowMs(),
    "hard_reinit_events=" + String((unsigned)hardCount) +
    ";hard_reinit_dropped=" + String((unsigned long)hardDropped) +
    ";mcp_rx_count=" + String((unsigned long)__atomic_load_n(&canARxCount, __ATOMIC_RELAXED)) +
    ";vh_rx_count=" + String((unsigned long)__atomic_load_n(&canBRxCount, __ATOMIC_RELAXED)));
  return out;
}

static void httpBootCaptureCsv() {
  server.sendHeader("Content-Disposition", "attachment; filename=T2CAN_boot_capture.csv");
  server.send(200, "text/csv", bootCaptureToCsv());
}

static const char *canTxTraceSourceName(uint8_t source) {
  if (source == CAN_TX_TRACE_SOURCE_AUTO_BLINKER) return "AUTO_BLINKER";
  if (source == CAN_TX_TRACE_SOURCE_S3XY_BUTTON) return "S3XY_BUTTON";
  if (source == CAN_TX_TRACE_SOURCE_DRIVER_WINDOW_LAB) return "DRIVER_WINDOW_LAB";
  return nullptr;
}

static void canTxTraceRawHex(const uint8_t *data, uint8_t dlc,
                             char *out, size_t outLen) {
  formatHexBytesPure(data, dlc < 8u ? dlc : 8u, out, outLen);
}

static const char *canATxTraceSourceName(uint8_t source, uint16_t id) {
  const char *tagged = canTxTraceSourceName(source);
  if (tagged) return tagged;
  if (activeProfileIsModelS2017()) {
    if (id == 0x045u) return "AUTO_BLINKER_STALK";
    if (id == 0x3EEu) return "R79_SUMMON_TLSSC";
    if (id == 0x3E8u) return "DRIVER_ASSIST_OVERLAY";
  }
  if (id == (uint16_t)(nagCfg.targetId & 0x7FFU)) return "NAG";
  switch (id) {
    case 0x293: return "AUTO_LANE_CHANGE_ENABLE";
    case 0x334: return "PEDAL_MAP";
    case 0x249: return "AUTO_BLINKER_STALK";
    case 0x3C2: return "AUTO_BLINKER_STALKLESS";
    default: return "OTHER";
  }
}

static const char *canATxGateReasonName(uint8_t reason) {
  return reason == MCP_TX_OK ? "OK" : nagTxBlockReasonName(reason);
}

static void httpCanATxTraceCsv() {
  CanATxTraceEntry entries[CAN_A_TX_TRACE_CAPACITY] = {};
  uint8_t count = 0;
  uint32_t frozenMs = 0;
  uint32_t busOffOrdinal = 0;
  CanABusOffSnapshot snap = {};
  portENTER_CRITICAL(&canATxTraceMux);
  count = canATxTraceFrozenCount;
  frozenMs = canATxTraceFrozenMs;
  busOffOrdinal = canATxTraceFrozenBusOffOrdinal;
  snap = canALastBusOffSnapshot;
  if (count > CAN_A_TX_TRACE_CAPACITY) count = CAN_A_TX_TRACE_CAPACITY;
  memcpy(entries, canATxTraceFrozen, sizeof(CanATxTraceEntry) * count);
  portEXIT_CRITICAL(&canATxTraceMux);

  server.sendHeader("Content-Disposition", "attachment; filename=T2CAN_CANA_TX_TRACE.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  char line[384];
  snprintf(line, sizeof(line),
           "#record_boot,%s\n#persist_state,%s\n#persist_error,%s\n#bus_off_ordinal,%lu\n#event_uptime_ms,%lu\n#entry_count,%u\n#snapshot_eflg,0x%02X\n#snapshot_tx_fail_seq,%u\n#snapshot_rx_age_ms,%lu\n",
           canBusOffRecordBootName(CAN_BUS_OFF_BUS_A_PURE),
           canBusOffPersistStateName(CAN_BUS_OFF_BUS_A_PURE),
           canBusOffPersistErrorName(CAN_BUS_OFF_BUS_A_PURE),
           (unsigned long)busOffOrdinal, (unsigned long)frozenMs, (unsigned)count,
           (unsigned)snap.eflg, (unsigned)snap.txFailConsecutive, (unsigned long)snap.rxAgeMs);
  server.sendContent(line);
  server.sendContent("seq,relative_ms,uptime_ms,id,source,dlc,mcp_result,result_name,gate_reason,raw\n");
  for (uint8_t i = 0; i < count; i++) {
    const CanATxTraceEntry &e = entries[i];
    char raw[32] = {};
    canTxTraceRawHex(e.data, e.dlc, raw, sizeof(raw));
    const int32_t rel = frozenMs ? (int32_t)(e.capturedMs - frozenMs) : 0;
    const char *resultName = e.result == (int32_t)MCP2515::ERROR_OK ? "OK" : "ERROR";
    snprintf(line, sizeof(line), "%lu,%ld,%lu,0x%03X,%s,%u,%ld,%s,%s,%s\n",
             (unsigned long)e.seq, (long)rel, (unsigned long)e.capturedMs,
             (unsigned)e.id, canATxTraceSourceName(e.source, e.id), (unsigned)e.dlc,
             (long)e.result, resultName, canATxGateReasonName(e.reason), raw);
    server.sendContent(line);
  }
  server.sendContent("");
}

static const char *canBTxTraceSourceName(uint8_t source, uint16_t id) {
  const char *tagged = canTxTraceSourceName(source);
  if (tagged) return tagged;
  switch (id) {
    case 0x293: return "AUTO_LANE_CHANGE_ENABLE";
    case 0x249: return "AUTO_BLINKER";
    case 0x334: return "PEDAL_MAP";
    case 0x3F8: return "DRIVER_ASSIST_OVERLAY";
    case 0x3FD: return "R79_SUMMON_TLSSC";
    default: return "OTHER";
  }
}

static void httpCanBTxTraceCsv() {
  CanBTxTraceEntry entries[CAN_B_TX_TRACE_CAPACITY] = {};
  uint8_t count = 0;
  uint32_t frozenMs = 0;
  uint32_t busOffOrdinal = 0;
  portENTER_CRITICAL(&canBTxTraceMux);
  count = canBTxTraceFrozenCount;
  frozenMs = canBTxTraceFrozenMs;
  busOffOrdinal = canBTxTraceFrozenBusOffOrdinal;
  if (count > CAN_B_TX_TRACE_CAPACITY) count = CAN_B_TX_TRACE_CAPACITY;
  memcpy(entries, canBTxTraceFrozen, sizeof(CanBTxTraceEntry) * count);
  portEXIT_CRITICAL(&canBTxTraceMux);

  server.sendHeader("Content-Disposition", "attachment; filename=T2CAN_CANB_TX_TRACE.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  char line[320];
  snprintf(line, sizeof(line), "#record_boot,%s\n#persist_state,%s\n#persist_error,%s\n#bus_off_ordinal,%lu\n#event_uptime_ms,%lu\n#entry_count,%u\n",
           canBusOffRecordBootName(CAN_BUS_OFF_BUS_B_PURE),
           canBusOffPersistStateName(CAN_BUS_OFF_BUS_B_PURE),
           canBusOffPersistErrorName(CAN_BUS_OFF_BUS_B_PURE),
           (unsigned long)busOffOrdinal, (unsigned long)frozenMs, (unsigned)count);
  server.sendContent(line);
  server.sendContent("seq,relative_ms,uptime_ms,id,source,dlc,result,result_name,raw\n");
  for (uint8_t i = 0; i < count; i++) {
    const CanBTxTraceEntry &e = entries[i];
    char raw[32] = {};
    canTxTraceRawHex(e.data, e.dlc, raw, sizeof(raw));
    const int32_t rel = frozenMs ? (int32_t)(e.capturedMs - frozenMs) : 0;
    snprintf(line, sizeof(line), "%lu,%ld,%lu,0x%03X,%s,%u,%ld,%s,%s\n",
             (unsigned long)e.seq, (long)rel, (unsigned long)e.capturedMs,
             (unsigned)e.id, canBTxTraceSourceName(e.source, e.id), (unsigned)e.dlc,
             (long)e.result, esp_err_to_name((esp_err_t)e.result), raw);
    server.sendContent(line);
  }
  server.sendContent("");
}


// ─── Wi-Fi access-point configuration ────────────────────────
static String wifiApActiveSsid;
static String wifiApActivePassword;

// ─── Wi-Fi uplink (STA) ──────────────────────────────────────
// The board can join any 2.4 GHz network: home router, the car's built-in
// hotspot, or a phone hotspot. The phone then stays on that same network
// (internet keeps working) and still reaches the dashboard over the LAN.
// The on-board AP is never torn down, so it remains the recovery path when
// the uplink is unreachable or the hotspot uses client isolation.
static const char *const T2CAN_MDNS_HOST = "t2can";
// The dashboard AP is always this board's own network, named after its MAC:
// two modules in the same car park must not collide. It is deliberately NOT
// the name of the hotspot this module joins.
#define T2CAN_AP_SSID_PREFIX "T2CAN-"
#define T2CAN_AP_DEFAULT_PASSWORD "12345678"
// Out-of-the-box uplink. Other people do not have this hotspot, so it simply
// fails and backs off; they set their own in the dashboard. Kept here so the
// owner does not have to type it on every flash.
#define T2CAN_DEFAULT_UPLINK_SSID "WIFI-5G"
#define T2CAN_DEFAULT_UPLINK_PASS "wt11112222"
static const char *const T2CAN_WIFI_STA_NS = "wifista";
static const char *const T2CAN_WIFI_NAPT_KEY = "napt";

static bool wifiStaEnabled = false;      // user asked for an uplink
static String wifiStaActiveSsid;         // "" = nothing configured
static String wifiStaActivePassword;
// A user who pressed "Disconnect & Forget" opts out of the built-in uplink for
// good; otherwise the compile-time default is restored whenever no network has
// been saved. That is what makes a fresh flash, or an NVS that only ever stored
// the AP settings, still find the car hotspot on the first boot.
static bool wifiStaUserCleared = false;
static uint8_t wifiStaFailCount = 0;
static uint32_t wifiStaRetryAtMs = 0;    // millis() based, wrap-safe compare
static bool wifiStaMdnsReady = false;
static bool wifiStaLastConnected = false;  // for mDNS rebind on link change
// In AP-first deployments the uplink is optional and may be unusable in the
// car (out-of-range hotspot, client isolation, wrong password). The AP must
// never be the thing that disappears, so joins are deferred and rate-limited.
static uint32_t wifiStaNextAttemptMs = 0;
static bool wifiStaJoinInFlight = false;
static uint32_t wifiStaJoinStartedMs = 0;
static bool wifiStaUplinkEverUp = false;
static uint8_t wifiApChannelUsed = 6;
// An explicit "connect now" from the dashboard may start one join even while a
// phone is associated to the AP. Background retries never do, so an idle unit
// cannot retune the radio under a phone that is mid-request.
static bool wifiStaUserForced = false;
static bool wifiStaWaitLogged = false;
// Watchdog state for the AP itself. After a failed join the driver can leave
// the radio parked on the scanned channel with no beacon; the AP then looks
// "gone" to a phone and only a reboot used to bring it back.
static uint32_t wifiApHealthMs = 0;
static uint8_t wifiApHealthFails = 0;
// Number of pinned-channel join attempts that failed in this session. A car
// hotspot may hop channels; after two misses the join falls back to a normal
// scan (which is gated on an idle AP) instead of failing forever.
static uint8_t wifiStaPinnedFails = 0;
static bool wifiStaJoinPinned = false;   // current attempt did not scan
// Per-channel micro-probe, transplanted from P4can's p4_uplink.h. A full scan
// parks the radio away from the AP for 1-2 s, which is long enough for a phone
// to drop and lose the dashboard. One slice is 40 ms with a gap of several
// beacon intervals between slices, so the AP keeps beaconing on its channel.
static bool wifiStaProbing = false;
static bool wifiStaProbeWaiting = false;
static uint8_t wifiStaProbeChannels[24] = {};
static uint8_t wifiStaProbeCount = 0;
static uint8_t wifiStaProbeIndex = 0;
static uint32_t wifiStaProbeNextMs = 0;
static uint32_t wifiStaProbeStepMs = 0;
static uint8_t wifiStaLastHitChannel = 0;
static uint8_t wifiStaLastHitBssid[6] = {};
static bool wifiStaLastHitBssidValid = false;
static uint32_t wifiStaAttempts = 0;
static uint32_t wifiStaConnectedMs = 0;
static char wifiStaLastError[32] = "";
// Set when the dashboard's scan interrupts the background probe, so the probe
// can resume once the user's list has been served.
static bool wifiStaProbeResume = false;
// True while the dashboard's explicit scan owns the radio: the idle-park and
// resume logic must not fight it for the few seconds the sweep takes.
static bool wifiStaUiScanActive = false;
static uint32_t wifiStaUiScanStartMs = 0;
// AP stand-by policy. The dashboard AP and the uplink share one radio, so a
// phone on the AP keeps the uplink from retuning and vice versa. Instead of
// simply refusing to join while a phone is present, the module parks the AP
// while the uplink is healthy and raises it again the moment the uplink drops
// or after a power-up with no network. That gives the uplink a full, clean
// radio, which is what makes it reconnect reliably.
static bool wifiApParked = false;        // AP deliberately shut down
static uint32_t wifiApParkAtMs = 0;      // idle time when the AP was parked
static uint32_t wifiApResumeAfterMs = 0; // when to bring the AP back
static uint8_t wifiApResumeTries = 0;
static uint32_t wifiApClientSeenMs = 0;  // last time a phone was on the AP
// One grace window per join round is enough to protect an open dashboard;
// without the "used" flag a phone on the AP would defer joins forever.
static bool wifiStaClientGraceUsed = false;
// Park is on by default: it is the reliable mode for a car unit that lives on
// a hotspot. Turning it off keeps the old always-on AP behaviour.
static bool wifiApParkEnabled = true;

// The maintenance window restarts on every MCU boot. Only the web task
// owns the radio and transitions it through open, closing and closed.
static uint16_t wifiBootWindowMinutes = WIFI_BOOT_WINDOW_DEFAULT_MINUTES_PURE;
enum class WifiWindowState : uint8_t { Open, Closing, Closed };
static WifiWindowState wifiWindowState = WifiWindowState::Open;
static uint32_t wifiLastStopAttemptMs = 0;

static const uint8_t WIFI_STA_PROBE_SLICE_MS = 40u;
static const uint32_t WIFI_STA_PROBE_GAP_IDLE_MS = 260u;
static const uint32_t WIFI_STA_PROBE_GAP_BUSY_MS = 900u;
// ESP-IDF defaults the station to modem sleep. While this module is also the
// dashboard AP, that sleep window makes the AP beacon irregularly and the
// phone sees T2CAN-XXXX "connect, then vanish". Nothing here is battery
// powered, so sleep is disabled and re-asserted after every mode change.
static void wifiStaForceNoSleep() {
  WiFi.setSleep(false);
  (void)esp_wifi_set_ps(WIFI_PS_NONE);
}
// NAPT relay (P4can's p4_uplink.h approach): the phone can stay on the
// dashboard AP and still reach the internet through the joined uplink.
// Requires lwIP IP_FORWARD + NAPT, which this core provides.
static bool wifiNaptEnabled = false;   // user toggle
static bool wifiNaptActive = false;    // actually forwarding right now
static bool wifiNaptDnsOk = false;
static uint32_t wifiNaptTries = 0;
static char wifiNaptError[24] = "";

// A join attempt that has not reached WL_CONNECTED after this long is treated
// as failed and released; otherwise a flat "connecting" state would block all
// retries forever when the hotspot is simply not there yet.
static const uint32_t WIFI_STA_JOIN_TIMEOUT_MS = 15000u;
// A join the driver has already refused (bad password, no matching BSS) is not
// worth 15 s of radio time: 1.5 s separates that from "still associating" and
// gets the AP back on its own channel much sooner.
static const uint32_t WIFI_STA_HARD_FAIL_MS = 1500u;
// Extra settle time after the AP starts before the first join attempt. The
// AP needs to be beaconing first; a scan started immediately can move the
// radio off the AP channel while the phone is still looking for the SSID.
// The old 30 s window was long enough that a car hotspot which is present at
// boot looked "never connected" until the phone was already open. 6 s still
// leaves the AP beaconing before the first scan, but joins while the car is
// still waking up.
static const uint32_t WIFI_STA_FIRST_JOIN_DELAY_MS = 6000u;
// Once the uplink is up and no phone is on the dashboard AP, the AP is parked
// so the station owns the whole radio. A phone that appears during the park
// window brings the AP back on the uplink's channel within a few seconds.
static const uint32_t WIFI_AP_IDLE_PARK_MS = 20000u;
// A failed parking attempt (AP refuses to come back) must never strand the
// unit: the AP is retried on this schedule, then left alone.
static const uint32_t WIFI_AP_RESUME_RETRY_MS = 5000u;
// Grace window after a phone was last seen on the AP: joins/scans wait this out
// so an open dashboard is not cut off mid-request.
static const uint32_t WIFI_AP_CLIENT_GRACE_MS = 5000u;
// ESP32-S3 has one radio: AP and STA must share a channel. Joining an uplink
// while a phone is on the AP forces the AP onto the uplink's channel, and the
// phone drops exactly when the user is mid-configuration. So joins are only
// attempted when nobody is associated to the AP.
static uint8_t wifiApClientCount = 0;

static const char *wifiStaModeName() {
  // Report the real uplink, not the last join state: "AP_STA" must only be
  // shown once the STA side actually got an address.
  return (WiFi.status() == WL_CONNECTED) ? "AP_STA" : "AP";
}

static void wifiStaStartMdnsOnce() {
  if (wifiStaMdnsReady) return;
  if (!MDNS.begin(T2CAN_MDNS_HOST)) {
    T2CAN_SERIAL_PRINTLN("WiFi: mDNS start failed (name collision?)");
    return;
  }
  MDNS.addService("http", "tcp", 80);
  wifiStaMdnsReady = true;
  T2CAN_SERIAL_PRINTF("WiFi: mDNS http://%s.local/\n", T2CAN_MDNS_HOST);
}

// mDNS binds to the interface that is up when MDNS.begin() runs. When the
// uplink comes up (or drops) re-bind so t2can.local resolves on both the AP
// and the uplink instead of only on whichever was first.
static void wifiMdnsRebind() {
  const bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected == wifiStaLastConnected && wifiStaMdnsReady) return;
  wifiStaLastConnected = connected;
  if (wifiStaMdnsReady) {
    MDNS.end();
    wifiStaMdnsReady = false;
  }
  wifiStaStartMdnsOnce();
}

// Called from the web task loop. Bounded work, no blocking waits: a failed
// uplink must never delay CAN, OTA or the AP.
// Declared here because the AP watchdog below runs before the AP helpers are
// defined further down the file.
static void wifiApBuildDefaultSsid(String &ssid);
static void wifiApLoadConfig(String &ssid, String &password);
static bool wifiApStartOnce(const String &ssid, const String &password,
                            uint8_t channel);
static void wifiApPersistChannel(uint8_t channel);
static bool wifiStaKnownChannel(uint8_t *channel);
static void wifiStaPersistChannel(const String &ssid, uint8_t channel);
static void wifiStaProbeBegin();
static bool wifiStaProbeStep();
static void wifiNaptService(bool uplinkUp);
static void wifiStaForceNoSleep();

static bool wifiApLooksDown() {
  if (!wifiApActiveSsid.length()) return true;
  if (WiFi.channel() == 0) return true;
  return (uint32_t)WiFi.softAPIP() == 0u;
}

// Re-raise the dashboard AP without touching the STA configuration. Used only
// when the AP reports down and no phone is associated: at that point the
// recovery path itself is broken, and re-creating it is strictly better than
// waiting for the user to power-cycle the car.
static bool wifiApReArm() {
  String ssid = wifiApActiveSsid;
  String password = wifiApActivePassword;
  if (!ssid.length() || !password.length()) wifiApLoadConfig(ssid, password);
  T2CAN_SERIAL_PRINTF("WiFi: AP down with no clients, re-arming on channel %u\n",
                      (unsigned)wifiApChannelUsed);
  WiFi.softAPdisconnect(false);
  vTaskDelay(pdMS_TO_TICKS(60));
  if (!wifiBootWindowService()) return false;
  WiFi.mode(WIFI_AP_STA);
  wifiStaForceNoSleep();
  vTaskDelay(pdMS_TO_TICKS(60));
  if (wifiApStartOnce(ssid, password, wifiApChannelUsed)) return true;
  String fallbackSsid;
  wifiApBuildDefaultSsid(fallbackSsid);
  return wifiApStartOnce(fallbackSsid, String(T2CAN_AP_DEFAULT_PASSWORD), wifiApChannelUsed);
}

// Shut the dashboard AP down without touching the STA configuration. Mode is
// dropped to WIFI_STA only while the uplink is actually joined, so the module
// can never end up with no network at all.
static void wifiApPark() {
  if (wifiApParked) return;
  if (WiFi.status() != WL_CONNECTED) return;
  T2CAN_SERIAL_PRINTF("WiFi: AP idle, parking it so the uplink owns the radio "
                      "(phone comes back in %u s)\n",
                      (unsigned)(WIFI_AP_IDLE_PARK_MS / 1000u));
  wifiApParked = true;
  wifiApParkAtMs = millis();
  wifiApResumeAfterMs = 0;
  wifiApResumeTries = 0;
  WiFi.softAPdisconnect(true);
  delay(60);
  if (!wifiBootWindowService()) return;
  WiFi.mode(WIFI_STA);
  wifiStaForceNoSleep();
  wifiApClientCount = 0;
}

// Bring the AP back. Used when the uplink drops, when the user asks for it, or
// when the park window expires. Always falls back to the default name so a
// corrupt stored SSID cannot leave the unit unreachable.
static bool wifiApResume() {
  if (!wifiApParked) return true;
  wifiStaUiScanActive = false;
  wifiStaUiScanStartMs = 0;
  String ssid = wifiApActiveSsid;
  String password = wifiApActivePassword;
  if (!ssid.length() || !password.length()) wifiApLoadConfig(ssid, password);
  T2CAN_SERIAL_PRINTF("WiFi: bringing the dashboard AP back (channel %u)\n",
                      (unsigned)wifiApChannelUsed);
  if (!wifiBootWindowService()) return false;
  WiFi.mode(WIFI_AP_STA);
  wifiStaForceNoSleep();
  delay(60);
  const bool ok = wifiApStartOnce(ssid, password, wifiApChannelUsed);
  if (!ok) {
    String fallbackSsid;
    wifiApBuildDefaultSsid(fallbackSsid);
    if (!wifiApStartOnce(fallbackSsid, String(T2CAN_AP_DEFAULT_PASSWORD),
                         wifiApChannelUsed)) {
      T2CAN_SERIAL_PRINTF("WiFi: AP resume failed (attempt %u)\n",
                          (unsigned)(wifiApResumeTries + 1u));
      if (wifiApResumeTries < 250u) wifiApResumeTries++;
      wifiApResumeAfterMs = millis() + WIFI_AP_RESUME_RETRY_MS;
      return false;
    }
  }
  wifiApParked = false;
  wifiApResumeAfterMs = 0;
  wifiApResumeTries = 0;
  wifiStaLastConnected = (WiFi.status() == WL_CONNECTED);
  return true;
}

// ─── Boot window ─────────────────────────────────────────────────────────
// How long the radio is allowed to stay visible after the board powers on.
// The value lives in NVS next to the other Wi-Fi preferences, so it survives
// a reflash and a factory reset of the feature settings.
static void wifiBootWindowLoad() {
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, true)) return;
  const uint16_t stored = p.getUShort(
      "bootwin", WIFI_BOOT_WINDOW_DEFAULT_MINUTES_PURE);
  p.end();
  wifiBootWindowMinutes = wifiBootWindowMinutesSanitizePure(stored);
}

static bool wifiBootWindowPersist(uint16_t minutes) {
  if (!wifiBootWindowMinutesValidPure(minutes)) return false;
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, false)) return false;
  const bool ok = p.putUShort("bootwin", minutes) > 0u;
  p.end();
  return ok;
}

static uint64_t wifiBootWindowNowMs() {
  return (uint64_t)esp_timer_get_time() / 1000ULL;
}

// Return false as soon as the window expires, including while a failed
// driver shutdown is being retried. No new network work starts in that state.
static bool wifiBootWindowService() {
  if (wifiWindowState == WifiWindowState::Closed) return false;
  const uint64_t now = wifiBootWindowNowMs();
  if (wifiWindowState == WifiWindowState::Open) {
    if (!wifiBootWindowExpiredPure(now, bootTime, wifiBootWindowMinutes)) return true;
    wifiWindowState = WifiWindowState::Closing;
    captivePortalStop();
    if (wifiStaMdnsReady) {
      MDNS.end();
      wifiStaMdnsReady = false;
    }
    wifiApParked = false;
    wifiApClientCount = 0;
    wifiApClientSeenMs = 0;
  } else if ((uint32_t)now - wifiLastStopAttemptMs < 1000u) {
    return false;
  }
  wifiLastStopAttemptMs = (uint32_t)now;
  // WIFI_OFF stops both AP and STA; the saved station credentials survive.
  const bool stopped = WiFi.mode(WIFI_OFF);
  wifi_mode_t mode = WIFI_MODE_NULL;
  const esp_err_t result = esp_wifi_get_mode(&mode);
  if (stopped && (result == ESP_ERR_WIFI_NOT_INIT ||
                  (result == ESP_OK && mode == WIFI_MODE_NULL))) {
    wifiWindowState = WifiWindowState::Closed;
    T2CAN_SERIAL_PRINTLN("WiFi: boot window expired, radio off");
  } else {
    T2CAN_SERIAL_PRINTLN("WiFi: radio shutdown unconfirmed, retrying");
  }
  return false;
}

static void wifiStaService() {
  if (!wifiBootWindowService()) return;
  if (!wifiStaEnabled || !wifiStaActiveSsid.length()) {
    // No uplink configured at all: the AP is the only network, so the captive
    // lure is harmless and helps the phone open the dashboard by itself.
    captivePortalSync(false);
    wifiMdnsRebind();
    return;
  }
  if (otaInProgress) return;
  // The AP is the primary path: its channel only moves when the driver itself
  // reports a different one, and a join never tears the AP down. Sampling is
  // skipped while a join is in flight: WiFi.channel() then reports the channel
  // being scanned, and using that would pin the next AP start to a channel the
  // phone is not on.
  if (!wifiStaJoinInFlight) {
    const uint8_t apChannel = WiFi.channel();
    // While the AP is parked WiFi.channel() is the uplink's channel; keeping it
    // means the AP is raised directly on the right frequency later.
    if (apChannel >= 1 && apChannel <= 13) wifiApChannelUsed = apChannel;
  }
  wifiApClientCount = wifiApParked ? 0 : WiFi.softAPgetStationNum();
  if (wifiApClientCount > 0) wifiApClientSeenMs = millis();
  // Parked AP: either the window expired (raise it so a phone can always find
  // the unit again) or the uplink dropped (it is the only way back in).
  if (wifiApParked) {
    if (!wifiApResumeAfterMs) wifiApResumeAfterMs = wifiApParkAtMs + WIFI_AP_IDLE_PARK_MS;
    if (wifiStaUiScanActive) {
      // A dashboard scan owns the radio and will restore the AP itself.
    } else if (wifiStaUiScanStartMs &&
               (uint32_t)(millis() - wifiStaUiScanStartMs) >= 12000u) {
      // The scan never came back: stop waiting and reopen the AP so the unit
      // is reachable again.
      wifiStaUiScanStartMs = 0;
      wifiApResume();
    } else if (WiFi.status() != WL_CONNECTED) {
      // The uplink is gone: the AP is the only way back in, so retry it until
      // it starts. Retrying is bounded in time, not in count, because a unit
      // with no AP and no uplink would be unreachable.
      if (!wifiApResumeAfterMs || (int32_t)(millis() - wifiApResumeAfterMs) >= 0) {
        wifiApResume();
      }
    } else if ((int32_t)(millis() - wifiApResumeAfterMs) >= 0) {
      wifiApResume();
    }
    if (!wifiBootWindowService()) return;
  }
  // Nothing is associated and the AP does not even hold an address: the join
  // path left the radio unusable. Re-arm after a couple of consecutive polls
  // so a transient reading during a mode change is not acted on.
  if (!wifiStaJoinInFlight && !wifiApParked && wifiApClientCount == 0 && wifiApLooksDown()) {
    if (wifiApHealthFails < 200u) wifiApHealthFails++;
    // Re-arm at most once every 30 s: enough to recover from a failed join
    // leaving the radio parked, cheap enough not to churn the driver.
    if (wifiApHealthFails >= 3u && (uint32_t)(millis() - wifiApHealthMs) >= 30000u) {
      wifiApHealthFails = 0;
      wifiApHealthMs = millis();
      wifiApReArm();
      if (!wifiBootWindowService()) return;
    }
  } else {
    wifiApHealthFails = 0;
  }
  // Release a join that has been in flight too long before deciding anything.
  const wl_status_t joinStatus = WiFi.status();
  const bool joinRefused =
      (joinStatus == WL_CONNECT_FAILED || joinStatus == WL_NO_SSID_AVAIL) &&
      (uint32_t)(millis() - wifiStaJoinStartedMs) >= WIFI_STA_HARD_FAIL_MS;
  if (wifiStaJoinInFlight && joinStatus != WL_CONNECTED &&
      (joinRefused ||
       (uint32_t)(millis() - wifiStaJoinStartedMs) >= WIFI_STA_JOIN_TIMEOUT_MS)) {
    wifiStaJoinInFlight = false;
    wifiStaFailCount = wifiStaFailCount < 3u ? (uint8_t)(wifiStaFailCount + 1u) : 3u;
    if (wifiStaJoinPinned && wifiStaPinnedFails < 3u) wifiStaPinnedFails++;
    wifiStaNextAttemptMs = millis() + (20000u << (wifiStaFailCount - 1u));
    wifiStaUserForced = false;
    // Remember why the last join ended: the dashboard shows this verbatim, so
    // "wrong password" and "hotspot not in range" stop looking identical.
    if (joinRefused) {
      snprintf(wifiStaLastError, sizeof(wifiStaLastError),
               "%s", joinStatus == WL_NO_SSID_AVAIL ? "ssid-not-found" : "auth-or-ap-refused");
    } else {
      snprintf(wifiStaLastError, sizeof(wifiStaLastError), "%s", "connect-timeout");
    }
    T2CAN_SERIAL_PRINTF("WiFi: STA join timed out for SSID=%s, retry in %u s\n",
                        wifiStaActiveSsid.c_str(),
                        (unsigned)((20000u << (wifiStaFailCount - 1u)) / 1000u));
  }
  const bool uplinkUp = (WiFi.status() == WL_CONNECTED);
  if (uplinkUp) wifiStaProbing = false;
  // Re-assert no-sleep every 10 s. The driver can silently restore modem
  // sleep after a disconnect/scan cycle, and with sleep on the AP beacon
  // becomes irregular again ("connect, then the device disappears").
  static uint32_t wifiSleepReassertMs = 0;
  if ((uint32_t)(millis() - wifiSleepReassertMs) >= 10000u) {
    wifiSleepReassertMs = millis();
    wifiStaForceNoSleep();
  }
  // Advance the per-channel probe. It never blocks: each call either starts a
  // 40 ms slice, reads the result, or advances the cursor.
  if (wifiStaProbing && !uplinkUp) {
    if (wifiStaProbeStep()) {
      wifiStaProbeWaiting = false;
    }
    if (!wifiBootWindowService()) return;
  }
  // Stop the DNS lure while an uplink exists, restore it when the uplink is
  // gone. Without this the phone keeps having every name answered by the
  // module even after the module joined the car hotspot.
  captivePortalSync(uplinkUp);
  wifiNaptService(uplinkUp);
  if (uplinkUp) {
    if (!wifiStaUplinkEverUp) {
      wifiStaUplinkEverUp = true;
      wifiStaConnectedMs = millis();
      wifiStaLastError[0] = '\0';
      // A successful join retunes the shared radio to the uplink channel.
      // Persist it so the next power-up raises the AP straight on that channel
      // instead of forcing the phone to hunt for a moved AP.
      const uint8_t joinedChannel = WiFi.channel();
      if (joinedChannel >= 1 && joinedChannel <= 13) {
        // Remember per SSID so switching between home and the car hotspot does
        // not have to scan every time.
        wifiStaPersistChannel(wifiStaActiveSsid, joinedChannel);
        if (joinedChannel != wifiApChannelUsed) {
          wifiApChannelUsed = joinedChannel;
          wifiApPersistChannel(joinedChannel);
          T2CAN_SERIAL_PRINTF("WiFi: AP follows uplink to channel %u\n",
                              (unsigned)joinedChannel);
        }
      }
      T2CAN_SERIAL_PRINTF("WiFi: uplink up (%s), AP stays on channel %u\n",
                          WiFi.localIP().toString().c_str(), (unsigned)wifiApChannelUsed);
    }
    wifiStaJoinInFlight = false;
    wifiStaFailCount = 0;
    wifiStaPinnedFails = 0;
    wifiStaNextAttemptMs = millis() + 10000u;
    wifiStaRetryAtMs = wifiStaNextAttemptMs;
    wifiStaStartMdnsOnce();
    wifiMdnsRebind();
    // Uplink is healthy. Once nobody has been on the dashboard AP for a while,
    // park it: the station then owns the full radio instead of sharing it with
    // a beacon that no one is listening to.
    if (wifiApParkEnabled && !wifiApParked && wifiApClientCount == 0 &&
        (uint32_t)(millis() - wifiApClientSeenMs) >= WIFI_AP_IDLE_PARK_MS) {
      wifiApPark();
    }
    return;
  }
  if (wifiStaUplinkEverUp) {
    wifiStaUplinkEverUp = false;
    wifiStaFailCount = 0;
    wifiStaNextAttemptMs = millis() + 10000u;
    T2CAN_SERIAL_PRINTF("WiFi: uplink lost, AP still up on channel %u\n",
                        (unsigned)wifiApChannelUsed);
  }
  wifiMdnsRebind();
  // A join already running is left alone; esp_wifi_connect() is asynchronous
  // and restarting it every pass is what used to keep the radio scanning.
  if (wifiStaJoinInFlight) return;
  // The probe owns the radio until its sweep finishes or finds the SSID.
  if (wifiStaProbing) return;
  if (wifiStaNextAttemptMs && (int32_t)(millis() - wifiStaNextAttemptMs) < 0) return;
  // A join on a known channel needs no scan. When that channel is the AP's own
  // channel the radio does not even retune, so a phone keeps its session. A
  // free scan is not safe: it moves the radio across channels and the phone
  // loses the AP. That is the "connected once, then the device disappears"
  // failure, so free scans wait for an empty AP.
  uint8_t knownChannel = 0;
  const bool channelKnown = wifiStaKnownChannel(&knownChannel) &&
                            wifiStaPinnedFails < 2u;
  const uint8_t joinChannel = channelKnown ? knownChannel : wifiApChannelUsed;
  const bool pinnedJoin = (joinChannel >= 1 && joinChannel <= 13 &&
                           wifiStaPinnedFails < 2u);
  // A scan-free join is always safe. A scan-based one now uses micro-probes,
  // which keep the AP beaconing, so it no longer needs to wait for an empty
  // AP either: only the gap between slices gets longer while a phone is on.
  if (!pinnedJoin && wifiApClientCount > 0 && !wifiStaUserForced) {
    if (!wifiStaWaitLogged) {
      wifiStaWaitLogged = true;
      T2CAN_SERIAL_PRINTF("WiFi: probing %s in slices (%u phone(s) on AP)\n",
                          wifiStaActiveSsid.c_str(), (unsigned)wifiApClientCount);
    }
  }
  wifiStaWaitLogged = false;
  wifiStaUserForced = false;
  wifiStaAttempts++;
  // A phone on the AP is the normal case right after power-up (the dashboard
  // is the only way in), so this must never block the join for good: that is
  // how a unit ends up "saving works, but it never joins". Wait at most one
  // short grace window per round, then fall through to the slice probe.
  if (wifiApClientCount > 0 && !wifiStaClientGraceUsed &&
      (uint32_t)(millis() - wifiApClientSeenMs) < WIFI_AP_CLIENT_GRACE_MS) {
    wifiStaClientGraceUsed = true;
    wifiStaNextAttemptMs = millis() + 1200u;
    wifiStaRetryAtMs = wifiStaNextAttemptMs;
    T2CAN_SERIAL_PRINTF("WiFi: phone on AP, one grace window before probing %s\n",
                        wifiStaActiveSsid.c_str());
    return;
  }
  // Back off 10 s -> 20 s -> 40 s (then capped at 40 s). A parked attempt is
  // cheap because the AP stays up; too long a delay would make a hotspot that
  // appears late look "unreachable until reboot".
  if (wifiStaFailCount < 3u) wifiStaFailCount++;
  const uint32_t backoffMs = 10000u << (wifiStaFailCount - 1u);
  wifiStaNextAttemptMs = millis() + WIFI_STA_JOIN_TIMEOUT_MS + backoffMs;
  wifiStaRetryAtMs = wifiStaNextAttemptMs;
  wifiStaClientGraceUsed = false;  // next round gets its own grace window
  T2CAN_SERIAL_PRINTF("WiFi: STA retry %u for SSID=%s\n",
                      (unsigned)wifiStaFailCount, wifiStaActiveSsid.c_str());
  if (pinnedJoin) {
    // No scan: the radio stays where it is, so a phone on the AP is not
    // dropped. This is what makes a power-up in the car behave like a plain
    // softAP instead of "connect, then vanish".
    // The last argument is "tryConnect", not "block". `false` merely stores the
    // config and nothing ever joins, which is exactly how a build can sit at
    // "saved, not joined" forever. This call only starts the association and
    // returns; the state machine above polls the result.
    T2CAN_SERIAL_PRINTF("WiFi: joining %s on channel %u (known=%d, bssid=%d)\n",
                        wifiStaActiveSsid.c_str(), (unsigned)joinChannel,
                        (int)channelKnown, (int)wifiStaLastHitBssidValid);
    if (!wifiBootWindowService()) return;
    wifiStaForceNoSleep();
    if (wifiStaLastHitBssidValid) {
      // Pinning the BSSID matters on a multi-AP SSID (mesh / repeater): without
      // it the driver may keep hopping between radios of the same name.
      WiFi.disconnect(false, false);
      WiFi.begin(wifiStaActiveSsid.c_str(), wifiStaActivePassword.c_str(),
                 (int32_t)joinChannel, wifiStaLastHitBssid, true);
    } else {
      WiFi.disconnect(false, false);
      WiFi.begin(wifiStaActiveSsid.c_str(), wifiStaActivePassword.c_str(),
                 (int32_t)joinChannel, nullptr, true);
    }
    snprintf(wifiStaLastError, sizeof(wifiStaLastError), "%s", "connecting");
  } else {
    T2CAN_SERIAL_PRINTF("WiFi: joining %s by scan\n", wifiStaActiveSsid.c_str());
    wifiStaProbeBegin();
    // The probe starts the association once a slice finds the SSID; begin()
    // is not called here so the radio is never parked across all channels.
    snprintf(wifiStaLastError, sizeof(wifiStaLastError), "%s", "scanning");
  }
  wifiStaJoinInFlight = true;
  wifiStaJoinStartedMs = millis();
  wifiStaJoinPinned = pinnedJoin;
}

static void wifiApBuildDefaultSsid(String &ssid) {
  // Per-board name: two modules in the same car park must not collide.
  uint8_t mac[6] = {0};
  WiFi.softAPmacAddress(mac);
  char buf[24];
  snprintf(buf, sizeof(buf), T2CAN_AP_SSID_PREFIX "%02X%02X", mac[4], mac[5]);
  ssid = buf;
}

static bool wifiApTextHasControl(const String &v) {
  for (size_t i = 0; i < v.length(); i++) {
    const uint8_t c = (uint8_t)v[i];
    if (c < 0x20 || c == 0x7F) return true;
  }
  return false;
}

static bool wifiApConfigValid(const String &ssid, const String &password, String *error = nullptr) {
  if (ssid.length() < 1 || ssid.length() > 32) {
    if (error) *error = "SSID must be 1-32 bytes";
    return false;
  }
  if (password.length() < 8 || password.length() > 63) {
    if (error) *error = "password must be 8-63 bytes";
    return false;
  }
  if (wifiApTextHasControl(ssid) || wifiApTextHasControl(password)) {
    if (error) *error = "SSID/password contain control characters";
    return false;
  }
  return true;
}

static void wifiApLoadConfig(String &ssid, String &password) {
  wifiApBuildDefaultSsid(ssid);
  password = T2CAN_AP_DEFAULT_PASSWORD;
  Preferences p;
  if (p.begin("wifiap", true)) {
    const String storedSsid = p.getString("ssid", "");
    const String storedPass = p.getString("pass", "");
    p.end();
    String ignored;
    // A stored name equal to this board's own default is not a user choice:
    // skip it so a MAC change or a new default name still takes effect. Any
    // other stored value is a deliberate rename and is kept.
    if (storedSsid != ssid && wifiApConfigValid(storedSsid, storedPass, &ignored)) {
      ssid = storedSsid;
      password = storedPass;
    }
  }
}

static bool wifiApPersistConfig(const String &ssid, const String &password) {
  Preferences p;
  if (!p.begin("wifiap", false)) return false;
  const size_t a = p.putString("ssid", ssid);
  const size_t b = p.putString("pass", password);
  p.end();
  return a > 0 && b > 0;
}

// The AP and the uplink share one radio on the ESP32-S3, so they can only be
// on the same channel. Remembering the channel the uplink ended up on means
// the next power-up raises the AP directly on it: the radio never has to
// retune, and a phone that cached T2CAN-XXXX still finds it.
static void wifiApLoadChannel() {
  Preferences p;
  if (!p.begin("wifiap", true)) return;
  const uint8_t ch = (uint8_t)p.getUChar("apch", 0);
  p.end();
  if (ch >= 1 && ch <= 13) wifiApChannelUsed = ch;
}

static void wifiApPersistChannel(uint8_t channel) {
  if (channel < 1 || channel > 13) return;
  Preferences p;
  if (!p.begin("wifiap", false)) return;
  p.putUChar("apch", channel);
  p.end();
}

// Channels are remembered per SSID, not globally: a home router on 1 and a car
// hotspot on 11 must not keep overwriting each other. Without a match the join
// simply scans (gated on an idle AP), exactly like a first-time setup.
// NVS keys cap at 15 bytes, so the SSID is folded into a short stable key.
static String wifiStaChannelKey(const String &ssid) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < ssid.length(); i++) {
    hash ^= (uint8_t)ssid[i];
    hash *= 16777619u;
  }
  char buf[12];
  snprintf(buf, sizeof(buf), "ch%08lX", (unsigned long)hash);
  return String(buf);
}

static bool wifiStaKnownChannel(uint8_t *channel) {
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, true)) return false;
  const uint8_t ch = (uint8_t)p.getUChar(
      wifiStaChannelKey(wifiStaActiveSsid).c_str(), 0);
  p.end();
  if (ch < 1 || ch > 13) return false;
  *channel = ch;
  return true;
}

static void wifiStaPersistChannel(const String &ssid, uint8_t channel) {
  if (ssid.length() == 0 || channel < 1 || channel > 13) return;
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, false)) return;
  p.putUChar(wifiStaChannelKey(ssid).c_str(), channel);
  p.end();
}

// ─── NAPT relay (phone stays on the dashboard AP, module forwards) ─────────
// Point the AP's DHCP DNS at the uplink's own resolver. Without this a phone
// gets a lease but cannot resolve names, which looks like "connected but no
// internet" and is the most commonly missed step in this design.
static bool wifiNaptSyncDns() {
  esp_netif_t *sta = WiFi.STA.netif();
  esp_netif_t *ap = WiFi.AP.netif();
  if (!sta || !ap) return false;
  esp_netif_dns_info_t up = {};
  bool valid = (esp_netif_get_dns_info(sta, ESP_NETIF_DNS_MAIN, &up) == ESP_OK) &&
               up.ip.type == ESP_IPADDR_TYPE_V4 &&
               up.ip.u_addr.ip4.addr != 0 &&
               up.ip.u_addr.ip4.addr != (uint32_t)WiFi.softAPIP() &&
               up.ip.u_addr.ip4.addr != (uint32_t)IPAddress(100, 100, 1, 1);
  if (!valid) {
    up = {};
    up.ip.type = ESP_IPADDR_TYPE_V4;
    up.ip.u_addr.ip4.addr = (uint32_t)IPAddress(223, 5, 5, 5);
  }
  esp_netif_dns_info_t backup = {};
  backup.ip.type = ESP_IPADDR_TYPE_V4;
  backup.ip.u_addr.ip4.addr = (up.ip.u_addr.ip4.addr == (uint32_t)IPAddress(223, 5, 5, 5))
                                  ? (uint32_t)IPAddress(8, 8, 8, 8)
                                  : (uint32_t)IPAddress(223, 5, 5, 5);
  (void)esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &up);
  (void)esp_netif_set_dns_info(ap, ESP_NETIF_DNS_BACKUP, &backup);
  const esp_err_t stop = esp_netif_dhcps_stop(ap);
  dhcps_offer_t offer = OFFER_DNS;
  const esp_err_t opt = esp_netif_dhcps_option(
      ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
  const esp_err_t start = esp_netif_dhcps_start(ap);
  return (stop == ESP_OK || stop == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) &&
         opt == ESP_OK &&
         (start == ESP_OK || start == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED);
}

static bool wifiNaptEnable() {
  esp_netif_t *sta = WiFi.STA.netif();
  esp_netif_t *ap = WiFi.AP.netif();
  if (!sta || !ap) {
    snprintf(wifiNaptError, sizeof(wifiNaptError), "no-netif");
    return false;
  }
  // The uplink must be the default route, otherwise forwarded packets have no
  // way out even though NAPT itself accepts them.
  (void)WiFi.STA.setDefault();
  const esp_err_t err = esp_netif_napt_enable(ap);
  if (err != ESP_OK) {
    snprintf(wifiNaptError, sizeof(wifiNaptError), "napt-%d", (int)err);
    return false;
  }
  wifiNaptError[0] = '\0';
  return true;
}

static void wifiNaptDisable() {
  esp_netif_t *ap = WiFi.AP.netif();
  if (ap) (void)esp_netif_napt_disable(ap);
  wifiNaptActive = false;
  wifiNaptDnsOk = false;
}

// Called once per wifiStaService pass. Enabling is cheap and idempotent, so a
// re-join after the car hotspot reappears restores forwarding automatically.
static void wifiNaptService(bool uplinkUp) {
  if (!wifiNaptEnabled) return;
  if (!uplinkUp) {
    if (wifiNaptActive) {
      wifiNaptDisable();
      T2CAN_SERIAL_PRINTLN("WiFi: NAPT off (uplink down)");
    }
    return;
  }
  if (wifiNaptActive && wifiNaptDnsOk) {
    // Re-assert cheaply; a re-created AP loses the NAPT binding.
    if (!WiFi.STA.isDefault()) (void)WiFi.STA.setDefault();
    return;
  }
  wifiNaptTries++;
  wifiNaptDnsOk = wifiNaptSyncDns();
  wifiNaptActive = wifiNaptEnable();
  T2CAN_SERIAL_PRINTF("WiFi: NAPT %s dns=%d err=%s\n",
                      wifiNaptActive ? "on" : "failed",
                      (int)wifiNaptDnsOk, wifiNaptError);
}

// ─── Wi-Fi uplink (STA) persistence ─────────────────────────
static void wifiStaLoadConfig() {
  wifiStaEnabled = false;
  wifiStaActiveSsid = "";
  wifiStaActivePassword = "";
  wifiStaUserCleared = false;
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, true)) {
    // Nothing saved yet: use the built-in uplink. On a network without it the
    // join just backs off; the dashboard shows the field so anyone else can
    // replace it in one edit.
    wifiStaActiveSsid = T2CAN_DEFAULT_UPLINK_SSID;
    wifiStaActivePassword = T2CAN_DEFAULT_UPLINK_PASS;
    wifiStaEnabled = true;
    return;
  }
  const bool enabled = p.getBool("en", false);
  const String ssid = p.getString("ssid", "");
  const String pass = p.getString("pass", "");
  const bool cleared = p.getBool("cleared", false);
  const bool napt = p.getBool(T2CAN_WIFI_NAPT_KEY, false);
  const bool apPark = p.getBool("appark", true);
  p.end();
  wifiNaptEnabled = napt;
  wifiStaUserCleared = cleared;
  wifiApParkEnabled = apPark;
  String ignored;
  if (!ssid.length()) {
    if (cleared) {
      // Configured once, then cleared: honour the clear, do not resurrect the
      // build-time default behind the user's back.
      return;
    }
    // The namespace exists (for example only the relay toggle, or only the
    // per-SSID channel keys, were ever written) but no uplink was saved. A
    // fresh flash must still come up with the built-in hotspot: without this,
    // pressing any Wi-Fi button once made the module forget it forever and
    // look like "the default network never works".
    wifiStaActiveSsid = T2CAN_DEFAULT_UPLINK_SSID;
    wifiStaActivePassword = T2CAN_DEFAULT_UPLINK_PASS;
    wifiStaEnabled = true;
    return;
  }
  if (!wifiApConfigValid(ssid, pass, &ignored)) return;
  wifiStaActiveSsid = ssid;
  wifiStaActivePassword = pass;
  wifiStaEnabled = enabled;
}

static bool wifiStaPersistConfig(bool enabled, const String &ssid, const String &pass) {
  Preferences p;
  if (!p.begin(T2CAN_WIFI_STA_NS, false)) return false;
  bool ok = true;
  if (!enabled && !ssid.length()) {
    // Keep the relay preference across "forget the uplink": it is a user
    // choice about this module, not about the network it was pointed at.
    const bool napt = p.getBool(T2CAN_WIFI_NAPT_KEY, false);
    ok = p.clear();
    if (ok && napt) p.putBool(T2CAN_WIFI_NAPT_KEY, true);
    // `cleared` is the only thing that keeps the built-in hotspot from coming
    // back: it records that the empty state was a deliberate user choice.
    if (ok) ok = p.putBool("cleared", true) == 1u;
  } else {
    if (p.putBool("en", enabled) == 0u) ok = false;
    if (p.putString("ssid", ssid) == 0u) ok = false;
    if (p.putString("pass", pass) == 0u) ok = false;
    if (p.putBool("cleared", false) == 0u) ok = false;
  }
  p.end();
  return ok;
}

// Build the probe order. The remembered channel goes first, then the common
// 2.4 GHz ones; the AP's own channel is included so a car hotspot sitting on
// the same channel is found in one slice without retuning at all.
static void wifiStaProbeBegin() {
  static const uint8_t kOrder[] = {1, 6, 11, 2, 3, 4, 5, 7, 8, 9, 10, 12, 13};
  wifiStaProbeCount = 0;
  uint8_t remembered = 0;
  if (wifiStaKnownChannel(&remembered)) wifiStaLastHitChannel = remembered;
  auto add = [&](uint8_t ch) {
    if (ch < 1 || ch > 13) return;
    for (uint8_t i = 0; i < wifiStaProbeCount; i++) {
      if (wifiStaProbeChannels[i] == ch) return;
    }
    if (wifiStaProbeCount < sizeof(wifiStaProbeChannels)) {
      wifiStaProbeChannels[wifiStaProbeCount++] = ch;
    }
  };
  if (wifiStaLastHitChannel) add(wifiStaLastHitChannel);
  if (wifiApChannelUsed) add(wifiApChannelUsed);
  for (uint8_t ch : kOrder) add(ch);
  wifiStaProbeIndex = 0;
  wifiStaProbing = wifiStaProbeCount > 0;
  wifiStaProbeWaiting = false;
  wifiStaProbeNextMs = millis();
  T2CAN_SERIAL_PRINTF("WiFi: probing %s across %u channels\n",
                      wifiStaActiveSsid.c_str(), (unsigned)wifiStaProbeCount);
}

// One non-blocking step of the probe. Returns true when a hit was handed to
// WiFi.begin(). Called from wifiStaService() about once per second plus its
// own short returns, so the whole sweep stays inside the web task budget.
static bool wifiStaProbeStep() {
  if (!wifiStaProbing || !wifiBootWindowService()) return false;
  const uint32_t now = millis();
  if (wifiStaProbeWaiting) {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return false;
    wifiStaProbeWaiting = false;
    if (n > 0) {
      int best = -1;
      int bestRssi = -999;
      for (int i = 0; i < n; i++) {
        if (WiFi.SSID(i) == wifiStaActiveSsid && WiFi.RSSI(i) > bestRssi) {
          bestRssi = WiFi.RSSI(i);
          best = i;
        }
      }
      if (best >= 0) {
        const int32_t ch = (int32_t)WiFi.channel(best);
        const uint8_t *rawBssid = WiFi.BSSID(best);
        const bool hasBssid = (rawBssid != nullptr);
        if (hasBssid) memcpy(wifiStaLastHitBssid, rawBssid, sizeof(wifiStaLastHitBssid));
        wifiStaLastHitBssidValid = hasBssid;
        WiFi.scanDelete();
        wifiStaProbing = false;
        if (ch >= 1 && ch <= 13) {
          wifiStaLastHitChannel = (uint8_t)ch;
          T2CAN_SERIAL_PRINTF("WiFi: %s found on channel %d rssi %d bssid=%d\n",
                              wifiStaActiveSsid.c_str(), (int)ch, bestRssi,
                              (int)hasBssid);
          wifiStaForceNoSleep();
          // tryConnect=true actually starts the association; the call itself
          // returns immediately and the service loop polls the result.
          WiFi.disconnect(false, false);
          if (hasBssid) {
            WiFi.begin(wifiStaActiveSsid.c_str(), wifiStaActivePassword.c_str(),
                       ch, wifiStaLastHitBssid, true);
          } else {
            WiFi.begin(wifiStaActiveSsid.c_str(), wifiStaActivePassword.c_str(),
                       ch, nullptr, true);
          }
          snprintf(wifiStaLastError, sizeof(wifiStaLastError), "%s", "connecting");
          wifiStaJoinInFlight = true;
          wifiStaJoinStartedMs = millis();
          wifiStaJoinPinned = true;
          return true;
        }
      }
    }
    if (n >= 0) WiFi.scanDelete();
    wifiStaProbeIndex++;
  }
  if (wifiStaProbeIndex >= wifiStaProbeCount) {
    wifiStaProbing = false;
    // No slice matched: this round counted as a miss. Push the next round out
    // by the same 10/20/40 s backoff used by the pin path, so a hotspot that
    // simply is not in range yet is retried, but not twice a second.
    if (wifiStaFailCount < 3u) wifiStaFailCount++;
    wifiStaNextAttemptMs =
        millis() + (10000u << (wifiStaFailCount - 1u));
    T2CAN_SERIAL_PRINTF("WiFi: %s not found in any channel slice\n",
                        wifiStaActiveSsid.c_str());
    return false;
  }
  if ((int32_t)(now - wifiStaProbeNextMs) < 0) return false;
  // 40 ms is well under the 102.4 ms beacon interval, so the AP keeps its
  // schedule; while a phone is associated the gaps are stretched to ~9
  // beacons so the duty cycle stays under 5%.
  const int started = WiFi.scanNetworks(
      true, true, false, WIFI_STA_PROBE_SLICE_MS,
      (uint8_t)wifiStaProbeChannels[wifiStaProbeIndex], wifiStaActiveSsid.c_str());
  const uint32_t gap = wifiApClientCount > 0 ? WIFI_STA_PROBE_GAP_BUSY_MS
                                             : WIFI_STA_PROBE_GAP_IDLE_MS;
  wifiStaProbeStepMs = millis();
  wifiStaProbeNextMs = millis() + gap;
  if (started == WIFI_SCAN_FAILED) {
    wifiStaProbeIndex++;
    return false;
  }
  wifiStaProbeWaiting = true;
  return false;
}

// Kick off (or restart) the uplink join. Never switches the Wi-Fi mode away
// from WIFI_AP_STA, so the fallback AP and its DHCP server stay untouched.
static void wifiStaBegin() {
  if (!wifiStaEnabled || !wifiStaActiveSsid.length() || !wifiBootWindowService()) return;
  WiFi.setHostname(T2CAN_MDNS_HOST);
  wifiStaForceNoSleep();
  // Auto-reconnect is left OFF on purpose. wifiStaService() owns the retry
  // state machine (20/40/80 s backoff); the Arduino auto-reconnect would fire
  // its own reconnects in parallel and drive join attempts twice as often.
  WiFi.setAutoReconnect(false);
  // Do not join here. This runs right after the AP was created, and a scan at
  // that moment can move the radio off the AP channel before the phone has
  // seen the SSID. wifiStaService() starts the first attempt after a settle
  // delay, which is what makes the AP visible every time after a power-up.
  wifiStaFailCount = 0;
  wifiStaJoinInFlight = false;
  wifiStaPinnedFails = 0;
  // A manual "connect now" must not sit in the 30 s settle window, or the
  // dashboard would show "saved but not connected" right after the user
  // pressed the button. The short delay only lets the HTTP reply leave first.
  wifiStaNextAttemptMs = millis() + (wifiStaUserForced ? 1500u
                                                       : WIFI_STA_FIRST_JOIN_DELAY_MS);
  wifiStaRetryAtMs = wifiStaNextAttemptMs;
  T2CAN_SERIAL_PRINTF("WiFi: uplink queued for SSID=%s (first try in %u s)\n",
                      wifiStaActiveSsid.c_str(),
                      (unsigned)((wifiStaUserForced ? 1500u
                                                    : WIFI_STA_FIRST_JOIN_DELAY_MS) / 1000u));
  // Do not leave auto-reconnect to chance: its own retries ignore the
  // AP-idle policy and would retune the radio while a phone is connected.
  WiFi.setAutoReconnect(false);
}

static void wifiStaApply(bool enabled, const String &ssid, const String &pass) {
  wifiStaEnabled = enabled;
  wifiStaActiveSsid = enabled ? ssid : String();
  wifiStaActivePassword = enabled ? pass : String();
  wifiStaUserCleared = !enabled;
  if (enabled) {
    // A new target must be looked up from scratch: a stale BSSID from the
    // previous SSID would otherwise be pinned onto an unrelated network.
    wifiStaLastHitBssidValid = false;
    wifiStaLastHitChannel = 0;
    wifiStaLastError[0] = '\0';
  }
  wifiStaMdnsReady = false;
  MDNS.end();
  if (!enabled) {
    wifiStaJoinInFlight = false;
    wifiStaUplinkEverUp = false;
    wifiStaProbing = false;
    wifiNaptDisable();
    WiFi.disconnect(false, false);
    T2CAN_SERIAL_PRINTLN("WiFi: STA disabled; dashboard AP only");
    return;
  }
  // Reset the join state only; the AP keeps running through this.
  wifiStaJoinInFlight = false;
  wifiStaUplinkEverUp = false;
  wifiStaPinnedFails = 0;
  wifiStaProbing = false;
  // The user just pressed "connect": honour it once even if this phone is on
  // the AP. Every background retry afterwards waits for the AP to be empty.
  wifiStaUserForced = true;
  // A join attempt retunes the radio; the AP must be present so the user can
  // keep watching the result. Undo any idle park first.
  if (wifiApParked) wifiApResume();
  wifiApClientSeenMs = millis();
  wifiStaBegin();
}

static bool wifiApStartOnce(const String &ssid, const String &password,
                            uint8_t channel = 0) {
  for (uint8_t attempt = 0; attempt < 3; attempt++) {
    if (!wifiBootWindowService()) return false;
    // channel 0 = let the driver pick. A fixed channel keeps the AP on a
    // predictable frequency so a phone that cached the network finds it again
    // after the radio has been busy with a scan.
    const bool ok = channel
        ? WiFi.softAP(ssid.c_str(), password.c_str(), channel)
        : WiFi.softAP(ssid.c_str(), password.c_str());
    if (ok) {
      wifiApActiveSsid = ssid;
      wifiApActivePassword = password;
      return true;
    }
    T2CAN_SERIAL_PRINTF("WiFi: AP start failed for SSID=%s attempt=%u/3\n",
                  ssid.c_str(), (unsigned)(attempt + 1));
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  return false;
}

static bool wifiApActivate(const String &requestedSsid, const String &requestedPassword, bool allowFallback) {
  // Keep the radio up (false) so an established STA uplink survives an AP
  // rename; the AP itself is torn down and re-created either way.
  WiFi.softAPdisconnect(false);
  delay(100);
  // AP_STA keeps the dashboard AP (and its DHCP server) alive while the STA
  // side joins an external network. Switching to plain WIFI_AP would silently
  // drop an established uplink; switching to plain WIFI_STA would remove the
  // only recovery path.
  if (!wifiBootWindowService()) return false;
  WiFi.mode(WIFI_AP_STA);
  wifiStaForceNoSleep();
  delay(100);
  if (wifiApStartOnce(requestedSsid, requestedPassword, wifiApChannelUsed)) return true;
  if (!allowFallback) return false;

  String fallbackSsid;
  wifiApBuildDefaultSsid(fallbackSsid);
  const String fallbackPassword = T2CAN_AP_DEFAULT_PASSWORD;
  T2CAN_SERIAL_PRINTLN("WiFi: custom AP failed; restoring fail-safe default AP");
  if (!wifiApStartOnce(fallbackSsid, fallbackPassword, wifiApChannelUsed)) return false;
  wifiApPersistConfig(fallbackSsid, fallbackPassword);
  return true;
}

static String wifiApJsonEscape(const String &in) {
  return escapedTextArduino(in.c_str(), in.length(), JsonTextPolicy::Wifi);
}

static void wifiWriteBootWindowStatus(JsonWriterArduino &jw) {
  jw.u32("bootWindowMinutes", wifiBootWindowMinutes);
  jw.boolean("bootWindowUnlimited", wifiBootWindowMinutes == WIFI_BOOT_WINDOW_UNLIMITED_PURE);
  jw.u32("bootWindowRemainingSec", wifiWindowState == WifiWindowState::Open
      ? wifiBootWindowRemainingSecPure(wifiBootWindowNowMs(), bootTime, wifiBootWindowMinutes)
      : 0u);
  jw.boolean("wifiRadioClosing", wifiWindowState == WifiWindowState::Closing);
  jw.boolean("wifiRadioClosed", wifiWindowState == WifiWindowState::Closed);
}

static String wifiApStatusJson() {
  String ssid = wifiApActiveSsid;
  String password = wifiApActivePassword;
  if (!ssid.length() || !password.length()) wifiApLoadConfig(ssid, password);
  String j;
  j.reserve(ssid.length() + 400);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.string("ssid", wifiApJsonEscape(ssid));
  jw.boolean("passwordIsDefault", password == T2CAN_AP_DEFAULT_PASSWORD);
  jw.string("ip", WiFi.softAPIP().toString());
  // STA (uplink) block. "mode" tells the UI which address to show:
  //   STA          - joined an external AP; no own AP running
  //   AP_STA       - joined an external AP and the fallback AP is also up
  //   AP           - no uplink; dashboard AP only (stock behaviour)
  jw.beginObject("sta");
  jw.boolean("enabled", wifiStaEnabled);
  jw.boolean("configured", wifiStaActiveSsid.length() > 0);
  // True only after the user explicitly pressed "Disconnect & Forget": the
  // built-in hotspot is then intentionally off, and the UI says so instead of
  // claiming that nothing was ever configured.
  jw.boolean("userCleared", wifiStaUserCleared);
  jw.string("ssid", wifiApJsonEscape(wifiStaActiveSsid));
  jw.boolean("connected", WiFi.status() == WL_CONNECTED);
  jw.string("ip", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String(""));
  jw.i32("rssi", WiFi.status() == WL_CONNECTED ? (int32_t)WiFi.RSSI() : 0);
  jw.string("hostname", String(T2CAN_MDNS_HOST));
  jw.string("url", WiFi.status() == WL_CONNECTED
                        ? String("http://") + T2CAN_MDNS_HOST + ".local/"
                        : String(""));
  // Duplicated inside `sta` because the dashboard renders that sub-object
  // directly; the top-level copy stays for diagnostics and API consumers.
  jw.boolean("waitForApIdle", wifiApClientCount > 0 && !wifiStaJoinInFlight);
  jw.u32("apClients", (uint32_t)wifiApClientCount);
  // Diagnostics that explain a failed join without a serial console:
  // `lastError` is a short reason code, `attempts` counts joins in this
  // session, `upSec` is how long the station has been linked.
  jw.u32("attempts", wifiStaAttempts);
  jw.u32("upSec", (WiFi.status() == WL_CONNECTED && wifiStaConnectedMs)
                        ? (uint32_t)((millis() - wifiStaConnectedMs) / 1000u)
                        : 0u);
  jw.u32("lastChannel", (uint32_t)wifiStaLastHitChannel);
  jw.string("lastError", wifiStaLastError);
  jw.endObject();
  jw.string("mode", wifiStaModeName());
  jw.string("apIp", WiFi.softAPIP().toString());
  jw.boolean("apActive", wifiApActiveSsid.length() > 0);
  // Diagnostics for the AP-first policy. `apClients` is what gates background
  // joins; `staState` separates "waiting for an empty AP" from "trying".
  jw.u32("apClients", (uint32_t)wifiApClientCount);
  jw.u32("apChannel", (uint32_t)wifiApChannelUsed);
  jw.boolean("staJoinInFlight", wifiStaJoinInFlight);
  jw.boolean("staWaitForApIdle", wifiApClientCount > 0 && !wifiStaJoinInFlight);
  // Idle-AP policy: `apParked` is true while the AP is deliberately down and
  // the uplink owns the radio; `apPark` is the user preference.
  jw.boolean("apParked", wifiApParked);
  jw.boolean("apPark", wifiApParkEnabled);
  wifiWriteBootWindowStatus(jw);
  // Relay state. `napt` is the user toggle; `relay` is whether forwarding is
  // actually live right now (toggle on AND an uplink is joined).
  jw.boolean("napt", wifiNaptEnabled);
  jw.boolean("relay", wifiNaptActive);
  jw.boolean("relayDnsOk", wifiNaptDnsOk);
  jw.boolean("probing", wifiStaProbing);
  jw.u32("naptTries", wifiNaptTries);
  jw.string("naptError", wifiNaptError);
  jw.finish();
  return j;
}

// ─── Firmware update check ───────────────────────────────────
// Opt-in: the device only talks to GitHub when the user asks or enabled
// auto-check. Every handler is short and yields, so the web task keeps its
// loop budget and CAN stays on its own core.
static void httpFwUpdateStatus() {
  server.sendHeader("Cache-Control", "no-store");
  String j;
  j.reserve(512);
  JsonWriterArduino jw(j);
  jw.string("current", FW_VERSION);
  jw.string("repo", T2CAN_FW_REPO);
  jw.boolean("auto", fwUpdateAutoEnabled);
  jw.boolean("checked", fwUpdateLastOk);
  jw.string("latest", fwUpdateLastRelease.tag);
  jw.string("error", fwUpdateLastError);
  jw.u32("checkedAgeMs", fwUpdateLastCheckMs
                            ? (uint32_t)(millis() - fwUpdateLastCheckMs)
                            : 0u);
  jw.boolean("newer", fwUpdateLastOk &&
                      fwUpdateIsNewer(fwUpdateLastRelease.tag, FW_VERSION));
  jw.boolean("autoInstallable", fwUpdateLastOk &&
                                fwUpdateLastRelease.complete());
  jw.u32("assetBytes", fwUpdateLastRelease.app.bytes);
  jw.string("state", fwUpdateStateName());
  jw.string("installTag", fwUpdateInstallTag);
  jw.string("installError", fwUpdateInstallError);
  jw.u32("installBytes", fwUpdateInstallBytes);
  jw.u32("installTotal", fwUpdateInstallTotal);
  jw.finish();
  server.send(200, "application/json", j);
}

static void httpFwUpdateCheck() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"no uplink; join a Wi-Fi network first\"}");
    return;
  }
  if (otaInProgress || fwUpdateInstallState == FW_UPDATE_DOWNLOADING) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"busy\"}");
    return;
  }
  String err;
  const bool ok = fwUpdateRunCheck(&err);
  fwUpdateLastOk = ok;
  fwUpdateLastError = err;
  String j;
  JsonWriterArduino jw(j);
  jw.boolean("ok", ok);
  jw.string("current", FW_VERSION);
  jw.string("latest", fwUpdateLastRelease.tag);
  jw.boolean("newer", ok && fwUpdateIsNewer(fwUpdateLastRelease.tag, FW_VERSION));
  jw.boolean("autoInstallable", ok && fwUpdateLastRelease.complete());
  jw.string("error", err);
  jw.finish();
  server.send(ok ? 200 : 502, "application/json", j);
}

static void httpFwUpdateAuto() {
  if (!server.hasArg("enabled")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing enabled\"}");
    return;
  }
  const bool enabled = server.arg("enabled") == "1" ||
                       server.arg("enabled") == "true";
  if (!fwUpdatePersistAuto(enabled)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  server.send(200, "application/json",
              String("{\"ok\":true,\"auto\":") + (enabled ? "true" : "false") + "}");
}

// Install only runs on an explicit request. The download is skipped entirely
// when the release is not newer, so a stale bookmark cannot downgrade a unit.
static void httpFwUpdateInstall() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"no uplink; join a Wi-Fi network first\"}");
    return;
  }
  String err;
  if (!fwUpdateLastOk) {
    if (!fwUpdateRunCheck(&err)) {
      fwUpdateLastError = err;
      server.send(502, "application/json",
                  String("{\"ok\":false,\"error\":\"") + err + "\"}");
      return;
    }
    fwUpdateLastOk = true;
  }
  if (!fwUpdateIsNewer(fwUpdateLastRelease.tag, FW_VERSION)) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"already on latest\"}");
    return;
  }
  if (fwUpdateInstallState == FW_UPDATE_DOWNLOADING) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"busy\"}");
    return;
  }
  const String tag = fwUpdateLastRelease.tag;
  // Answer before the download starts: the stream keeps the web task busy, and
  // a browser waiting on the socket would only time out.
  server.send(202, "application/json",
              String("{\"ok\":true,\"state\":\"downloading\",\"tag\":\"") + tag + "\"}");
  delay(50);
  if (!fwUpdateInstall(tag, &err)) {
    fwUpdateInstallError = err.length() ? err : "install failed";
  }
}

static void httpWifiStatus() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", wifiApStatusJson());
}

// GET /api/wifi/scan — nearby 2.4 GHz networks, for the dashboard picker.
// Async on purpose: a blocking scan parks the radio away from the AP for 1-2 s
// and drops the phone. The first call starts the sweep ("scanning":true), the
// next one collects it. Only 2.4 GHz channels are reported because that is all
// the ESP32-S3 radio can join.
static void httpWifiScan() {
  server.sendHeader("Cache-Control", "no-store");
  // The user is actively managing Wi-Fi: make sure the AP is there first.
  if (wifiApParked) wifiApResume();
  if (!wifiBootWindowService()) return;
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    server.send(200, "application/json",
                "{\"ok\":true,\"scanning\":true,\"networks\":[]}");
    return;
  }
  if (n < 0) {
    // Nothing cached. A phone is usually the very client asking for the list,
    // so the scan must not simply be refused: a passive scan keeps the AP's
    // beacons on the current channel and the phone stays associated. The
    // background probe is paused for the duration and resumes afterwards.
    wifiStaProbeResume = wifiStaProbing;
    wifiStaProbing = false;
    wifiStaProbeWaiting = false;
    // A phone is almost always the client asking for this list. Dismissing it
    // would make the button a dead end ("you are connected, so no scan"), so
    // the AP is stopped for the few seconds the sweep needs and brought back
    // automatically once the result has been served.
    const bool phoneWasOnAp = (WiFi.softAPgetStationNum() > 0);
    if (phoneWasOnAp) {
      wifiApParked = true;
      wifiApParkAtMs = millis();
      wifiApResumeAfterMs = 0;
      wifiApResumeTries = 0;
      wifiStaUiScanActive = true;
      wifiStaUiScanStartMs = millis();
      WiFi.softAPdisconnect(true);
      delay(60);
      if (!wifiBootWindowService()) return;
      WiFi.mode(WIFI_STA);
      wifiApClientCount = 0;
    }
    wifiStaForceNoSleep();
    const int started = WiFi.scanNetworks(true, true, false);
    server.send(200, "application/json",
                started == WIFI_SCAN_RUNNING
                    ? "{\"ok\":true,\"scanning\":true,\"networks\":[]}"
                    : "{\"ok\":false,\"scanning\":false,\"networks\":[]}");
    return;
  }
  // Deduplicate by SSID, keep the strongest BSSID of each name.
  String j;
  j.reserve(64 + (n > 0 ? n * 72 : 0));
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("scanning", false);
  jw.boolean("deferred", false);
  // JsonWriterArduino only emits keyed containers, so the array body is built
  // as a string and attached with raw().
  String nets;
  nets.reserve(n > 0 ? n * 72 : 2);
  nets += '[';
  bool firstEntry = true;
  for (int i = 0; i < n; i++) {
    const String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    const int32_t ch = WiFi.channel(i);
    if (ch < 1 || ch > 13) continue;  // 5 GHz: this radio cannot join it
    bool duplicate = false;
    for (int k = 0; k < i; k++) {
      if (WiFi.SSID(k) == ssid && WiFi.channel(k) >= 1 && WiFi.channel(k) <= 13) {
        if (WiFi.RSSI(k) >= WiFi.RSSI(i)) { duplicate = true; break; }
      }
    }
    if (duplicate) continue;
    if (!firstEntry) nets += ',';
    firstEntry = false;
    nets += "{\"ssid\":\"" + wifiApJsonEscape(ssid) + "\",";
    nets += "\"rssi\":" + String((int)WiFi.RSSI(i)) + ",";
    nets += "\"channel\":" + String((int)ch) + ",";
    nets += "\"secure\":";
    nets += (WiFi.encryptionType(i) != WIFI_AUTH_OPEN) ? "true" : "false";
    nets += '}';
  }
  nets += ']';
  jw.raw("networks", nets);
  jw.finish();
  WiFi.scanDelete();
  // The phone dropped for the sweep: raise the AP before answering, so the
  // client can reconnect immediately and the list is waiting for it.
  if (wifiApParked) wifiApResume();
  wifiStaUiScanActive = false;
  wifiStaUiScanStartMs = 0;
  if (wifiStaProbeResume) {
    wifiStaProbeResume = false;
    wifiStaProbeBegin();
  }
  server.send(200, "application/json", j);
}

// POST /api/wifi/sta/apply?ssid=..&password=..
// Joins an external 2.4 GHz network (home router / car hotspot / phone
// hotspot). The dashboard AP stays up, so a wrong password is not a lockout:
// the old AP SSID still answers at 192.168.4.1.
static void httpWifiStaApply() {
  if (!server.hasArg("ssid")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing ssid\"}");
    return;
  }
  String ssid = server.arg("ssid");
  String password = server.hasArg("password") ? server.arg("password") : String();
  if (password.length() == 0) password = wifiStaActivePassword;
  String err;
  if (!wifiApConfigValid(ssid, password, &err)) {
    server.send(400, "application/json",
                String("{\"ok\":false,\"error\":\"") + wifiApJsonEscape(err) + "\"}");
    return;
  }
  if (!wifiStaPersistConfig(true, ssid, password)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  if (otaInProgress) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"OTA in progress\"}");
    return;
  }
  String j;
  j.reserve(160);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("configured", true);
  jw.string("ssid", wifiApJsonEscape(ssid));
  jw.string("note", "joining; AP stays available as fallback");
  jw.finish();
  server.send(200, "application/json", j);
  delay(120);  // let the response leave before the radio starts scanning
  wifiStaApply(true, ssid, password);
}

// POST /api/wifi/sta/clear — forget the uplink and go back to AP-only.
// The stored AP credentials are untouched, so recovery never depends on DHCP.
// POST /api/wifi/sta/napt?on=0|1 — relay toggle. Off restores plain AP+STA
// (phone must be on the same hotspot as the module); on lets the phone stay on
// the module AP and still browse.
static void httpWifiNaptApply() {
  const bool on = !(server.hasArg("on") &&
                    (server.arg("on") == "0" || server.arg("on") == "false"));
  Preferences p;
  bool ok = false;
  if (p.begin(T2CAN_WIFI_STA_NS, false)) {
    ok = p.putBool(T2CAN_WIFI_NAPT_KEY, on) == 1u;
    p.end();
  }
  if (!ok) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  wifiNaptEnabled = on;
  if (!on) wifiNaptDisable();
  String j;
  j.reserve(96);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("napt", on);
  jw.finish();
  server.send(200, "application/json", j);
  T2CAN_SERIAL_PRINTF("WiFi: NAPT requested %s\n", on ? "on" : "off");
}

// POST /api/wifi/ap/park?on=0|1 — whether an idle dashboard AP is shut down
// once the uplink is healthy. On (default) = the uplink owns the radio while
// nobody is using the AP; off = the AP is always beaconing.
static void httpWifiApParkApply() {
  const bool on = !(server.hasArg("on") &&
                    (server.arg("on") == "0" || server.arg("on") == "false"));
  Preferences p;
  bool ok = false;
  if (p.begin(T2CAN_WIFI_STA_NS, false)) {
    ok = p.putBool("appark", on) == 1u;
    p.end();
  }
  if (!ok) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  wifiApParkEnabled = on;
  if (!on && wifiApParked) wifiApResume();
  String j;
  j.reserve(80);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("apPark", on);
  jw.finish();
  server.send(200, "application/json", j);
  T2CAN_SERIAL_PRINTF("WiFi: idle AP park %s\n", on ? "on" : "off");
}

static void httpWifiStaClear() {
  const bool ok = wifiStaPersistConfig(false, "", "");
  if (!ok) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  String j;
  j.reserve(96);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("configured", false);
  jw.finish();
  server.send(200, "application/json", j);
  delay(120);
  wifiStaApply(false, String(), String());
}

static void httpWifiApply() {
  if (!server.hasArg("ssid")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing ssid\"}");
    return;
  }
  String ssid = server.arg("ssid");
  String password = server.hasArg("password") ? server.arg("password") : String();
  // A blank password field means preserve the currently configured password.
  // The saved password is never returned by /api/wifi/status.
  if (password.length() == 0) {
    password = wifiApActivePassword;
    if (!password.length()) {
      String currentSsid;
      wifiApLoadConfig(currentSsid, password);
    }
  }
  String err;
  if (!wifiApConfigValid(ssid, password, &err)) {
    server.send(400, "application/json",
                String("{\"ok\":false,\"error\":\"") + wifiApJsonEscape(err) + "\"}");
    return;
  }
  if (!wifiApPersistConfig(ssid, password)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  const bool changed = (ssid != wifiApActiveSsid) || (password != wifiApActivePassword);
  String resp = String("{\"ok\":true,\"reconnecting\":") + (changed ? "true" : "false") +
                ",\"ssid\":\"" + wifiApJsonEscape(ssid) + "\"}";
  server.sendHeader("Connection", "close");
  server.send(200, "application/json", resp);
  if (!changed) return;

  // Only the SoftAP is recycled. CAN, BLE and the MCU remain running.
  delay(450);  // allow the HTTP response to leave before the client is dropped
  // The user is editing the AP right now, so it must exist regardless of the
  // idle-park policy.
  wifiApParked = false;
  wifiApResumeAfterMs = 0;
  wifiApClientSeenMs = millis();
  const bool ok = wifiApActivate(ssid, password, true);
  T2CAN_SERIAL_PRINTF("WiFi: AP config apply %s · SSID=%s IP=%s\n",
                ok ? "OK" : "FAILED", wifiApActiveSsid.c_str(), WiFi.softAPIP().toString().c_str());
}

// ─── S3XY BLE multi-device HTTP ──────────────────────────────
static void httpS3xyStats() {
  server.send(200, "application/json", s3xyStatsToJson());
}

static int s3xyHttpSlotArg() {
  if (!server.hasArg("id")) return -1;
  const int id = server.arg("id").toInt();
  if (id < 1 || id > S3XY_MAX_DEVICES) return -1;
  return id - 1;
}

static bool httpS3xyRequireBluetooth() {
  if (s3xyBluetoothMasterIsEnabled()) return true;
  server.send(409, "application/json", "{\"ok\":false,\"error\":\"bluetooth disabled\"}");
  return false;
}

static void httpS3xyBluetoothEnable() {
  // If an OFF transition is still draining, finish that serialized shutdown
  // before starting a fresh same-boot BLE runtime. Also repair the defensive
  // edge case where the master flag is already OFF but the mapper still exists.
  if (!s3xyBluetoothMasterIsEnabled() && s3xyMapperTaskIsRunning() && !s3xyRuntimeStopIsPending()) {
    s3xyRequestRuntimeStop();
  }
  if (s3xyRuntimeStopIsPending()) {
    if (!s3xyWaitForRuntimeStopped(2500)) {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"BLE shutdown still in progress\"}");
      return;
    }
  }

  if (!s3xyBluetoothMasterIsEnabled() && !s3xyBluetoothMasterPersist(true)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  if (!s3xyTaskHandle) {
    const BaseType_t ret = xTaskCreatePinnedToCore(s3xyMapperTask, "s3xyMap", 8192, nullptr, 1, &s3xyTaskHandle, 0);
    if (ret != pdPASS) {
      s3xyTaskHandle = nullptr;
      s3xyBluetoothMasterPersist(false);
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"BLE task start failed\"}");
      return;
    }
  }

  // Re-arm the exact boot-time reconnect scheduler instead of creating a
  // second runtime reconnect implementation.
  s3xyRuntimeRearmAutoReconnect();
  server.send(200, "application/json", "{\"ok\":true,\"bluetoothEnabled\":true,\"rebooting\":false}");
}

static void httpS3xyBluetoothDisable() {
  if (s3xyBluetoothMasterIsEnabled() && !s3xyBluetoothMasterPersist(false)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }

  if (s3xyMapperTaskIsRunning() || s3xyBleInitialized) {
    s3xyRequestRuntimeStop();
    // Keep the HTTP path bounded. Scan stop normally makes this complete well
    // inside the window; if not, shutdown continues in the mapper task.
    const bool stopped = s3xyWaitForRuntimeStopped(1500);
    server.send(stopped ? 200 : 202, "application/json",
                stopped ? "{\"ok\":true,\"bluetoothEnabled\":false,\"rebooting\":false,\"stopping\":false}"
                        : "{\"ok\":true,\"bluetoothEnabled\":false,\"rebooting\":false,\"stopping\":true}");
    return;
  }

  server.send(200, "application/json", "{\"ok\":true,\"bluetoothEnabled\":false,\"rebooting\":false,\"stopping\":false}");
}


static void httpS3xyResetAllBluetooth() {
  if (!httpS3xyRequireBluetooth()) return;
  bool ok = s3xyQueueCommand(S3XY_CMD_RESET_ALL_BLUETOOTH);
  server.send(ok ? 202 : 409, "application/json",
              ok ? "{\"ok\":true,\"action\":\"reset_all_bluetooth\",\"rebooting\":true}"
                 : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyScan() {
  if (!httpS3xyRequireBluetooth()) return;
  if (!s3xyBleInitialized && s3xyRegisteredCount() == 0) {
    // Mapper task initializes BLE when it consumes the command.
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_DISCOVERY_SCAN);
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true,\"action\":\"scan\"}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyPair() {
  if (!httpS3xyRequireBluetooth()) return;
  if (!server.hasArg("address") || !server.arg("address").length()) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"address required\"}");
    return;
  }
  String address = server.arg("address");
  if (s3xyFindSlotByAddress(address.c_str()) >= 0) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"already registered\"}");
    return;
  }
  if (s3xyFindFreeSlot() < 0) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"registry full\"}");
    return;
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_PAIR_ADDRESS, -1, address.c_str());
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true,\"action\":\"pair\"}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyDeviceConnect() {
  if (!httpS3xyRequireBluetooth()) return;
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot)) {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"device not found\"}");
    return;
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_CONNECT_SLOT, (int8_t)slot);
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyDeviceDisconnect() {
  if (!httpS3xyRequireBluetooth()) return;
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot)) {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"device not found\"}");
    return;
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_DISCONNECT_SLOT, (int8_t)slot);
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyDeviceForget() {
  if (!httpS3xyRequireBluetooth()) return;
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot)) {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"device not found\"}");
    return;
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_FORGET_SLOT, (int8_t)slot);
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true,\"action\":\"forget\"}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyDeviceHandshake() {
  if (!httpS3xyRequireBluetooth()) return;
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot)) {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"device not found\"}");
    return;
  }
  bool ok = s3xyQueueCommand(S3XY_CMD_HANDSHAKE_SLOT, (int8_t)slot);
  server.send(ok ? 202 : 409, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy\"}");
}

static void httpS3xyDeviceRename() {
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot) || !server.hasArg("name")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"device/name required\"}");
    return;
  }
  String name = server.arg("name");
  name.trim();
  if (!name.length()) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"empty name\"}");
    return;
  }
  if (name.length() > 24) name = name.substring(0, 24);
  s3xyRegistryRename((uint8_t)slot, name);
  server.send(200, "application/json", "{\"ok\":true}");
}

static void httpS3xyDeviceAction() {
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot) || !server.hasArg("gesture") || !server.hasArg("action")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"device/gesture/action required\"}");
    return;
  }
  const String gesture = server.arg("gesture");
  uint8_t action = S3XY_ACTION_NONE;
  if (!s3xyActionParseKnown(server.arg("action"), action)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid action\"}");
    return;
  }
  if (!s3xyActionSupportedForCurrentProfile(action)) {
    String msg = "{\"ok\":false,\"error\":\"";
    msg += s3xyActionLabel(action);
    msg += " unavailable for current CAN topology\"}";
    server.send(409, "application/json", msg);
    return;
  }
  const bool validGesture = s3xyRegistrySetAction((uint8_t)slot, gesture, action);
  if (!validGesture) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid gesture\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

static void httpS3xyDeviceAuto() {
  const int slot = s3xyHttpSlotArg();
  if (slot < 0 || !s3xySlotIsUsed(slot) || !server.hasArg("enabled")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"device/enabled required\"}");
    return;
  }
  const bool enabled = httpBoolValue(server.arg("enabled"), HttpBoolPolicy::LegacyAliases);
  s3xyRegistrySetAutoConnect((uint8_t)slot, enabled);
  server.send(200, "application/json", enabled ? "{\"ok\":true,\"autoConnect\":true}" : "{\"ok\":true,\"autoConnect\":false}");
}

static void httpS3xyAutoEnable() {
  if (!httpS3xyRequireBluetooth()) return;
  s3xyAutoSetEnabled(true, true);
  server.send(200, "application/json", "{\"ok\":true,\"autoEnabled\":true}");
}

static void httpS3xyAutoDisable() {
  if (!httpS3xyRequireBluetooth()) return;
  s3xyAutoSetEnabled(false, true);
  server.send(200, "application/json", "{\"ok\":true,\"autoEnabled\":false}");
}

static void httpS3xyClear() {
#if S3XY_DIAGNOSTICS_ENABLED
  s3xyClearLog();
  server.send(200, "application/json", "{\"ok\":true}");
#else
  server.send(404, "application/json", "{\"ok\":false,\"error\":\"S3XY diagnostics disabled in this build\"}");
#endif
}

static void httpS3xyLogCsv() {
#if S3XY_DIAGNOSTICS_ENABLED
  server.sendHeader("Content-Disposition", "attachment; filename=T2CAN_S3XY_multi.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("seq,ms,slot,type,rssi,len,data_hex,detail\n", sizeof("seq,ms,slot,type,rssi,len,data_hex,detail\n") - 1);

  uint16_t count, head;
  uint32_t dropped;
  portENTER_CRITICAL(&s3xyMux);
  count = s3xyLogCount;
  head = s3xyLogHead;
  dropped = s3xyLogDropped;
  portEXIT_CRITICAL(&s3xyMux);

  const uint16_t start = (uint16_t)((head + S3XY_LOG_MAX - count) % S3XY_LOG_MAX);
  for (uint16_t i = 0; i < count; i++) {
    S3xyLogEntry e;
    const uint16_t idx = (uint16_t)((start + i) % S3XY_LOG_MAX);
    portENTER_CRITICAL(&s3xyMux);
    e = s3xyLog[idx];
    portEXIT_CRITICAL(&s3xyMux);

    char hex[3 * S3XY_LOG_DATA_MAX + 1] = {};
    char detailEsc[sizeof(e.detail) * 2 + 1] = {};
    char line[320] = {};
    s3xyBytesToHex(e.data, e.len, hex, sizeof(hex));
    csvEscapeField(e.detail, detailEsc, sizeof(detailEsc));
    snprintf(line, sizeof(line), "%u,%lu,%d,%s,%d,%u,\"%s\",\"%s\"\n",
             (unsigned)i, (unsigned long)e.ms, (int)e.slot + 1,
             s3xyLogTypeName(e.type), (int)e.rssi, (unsigned)e.len,
             hex, detailEsc);
    server.sendContent(line, strlen(line));
    if ((i & 0x0F) == 0x0F) vTaskDelay(1);
  }
  uint32_t exactHits, exactMisses, linkFails;
  char autoTrace[112];
  portENTER_CRITICAL(&s3xyMux);
  exactHits = s3xyAutoExactHits;
  exactMisses = s3xyAutoExactMisses;
  linkFails = s3xyAutoLinkFailures;
  strncpy(autoTrace, s3xyAutoTrace, sizeof(autoTrace) - 1); autoTrace[sizeof(autoTrace) - 1] = '\0';
  portEXIT_CRITICAL(&s3xyMux);
  char tail[280];
  snprintf(tail, sizeof(tail), "# dropped=%lu,auto_exact_hits=%lu,auto_exact_misses=%lu,auto_link_failures=%lu,auto_trace=%s\n",
           (unsigned long)dropped, (unsigned long)exactHits, (unsigned long)exactMisses,
           (unsigned long)linkFails, autoTrace);
  server.sendContent(tail, strlen(tail));
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; i++) {
    bool used, verified; uint8_t idLen; char addr[24], idHex[64], autoPath[24];
    uint32_t discoverMs, connectMs, readyMs;
    portENTER_CRITICAL(&s3xyMux);
    used = s3xyDevices[i].used; verified = s3xyDevices[i].identityPersistVerified; idLen = s3xyDevices[i].peerIdLen;
    discoverMs = s3xyDevices[i].lastDiscoverMs; connectMs = s3xyDevices[i].lastConnectMs; readyMs = s3xyDevices[i].lastReadyMs;
    strncpy(addr, s3xyDevices[i].address, sizeof(addr)-1); addr[sizeof(addr)-1] = '\0';
    strncpy(idHex, s3xyDevices[i].idHex, sizeof(idHex)-1); idHex[sizeof(idHex)-1] = '\0';
    strncpy(autoPath, s3xyDevices[i].lastAutoPath, sizeof(autoPath)-1); autoPath[sizeof(autoPath)-1] = '\0';
    portEXIT_CRITICAL(&s3xyMux);
    if (!used) continue;
    snprintf(tail, sizeof(tail), "# slot=%u,address=%s,peer_id_len=%u,nvs_verified=%u,peer_id=%s,last_auto_path=%s,discover_ms=%lu,connect_ms=%lu,ready_ms=%lu\n",
             (unsigned)(i + 1), addr, (unsigned)idLen, verified ? 1U : 0U, idHex,
             autoPath[0] ? autoPath : "NONE", (unsigned long)discoverMs, (unsigned long)connectMs, (unsigned long)readyMs);
    server.sendContent(tail, strlen(tail));
  }
  server.sendContent("", 0);

#else
  server.send(404, "application/json", "{\"ok\":false,\"error\":\"S3XY diagnostics disabled in this build\"}");
#endif
}


// ─── OTA update ─────────────────────────────────────────────

// Diagnostics remain available after the multipart parser abandons a request.
// A new START clears the prior attempt; querying status never changes it.
static void otaRecordFailure(const char *stage, const char *message, uint8_t error) {
    if (otaError) return; // Preserve the first failure when ABORT follows it.
    otaError = true;
    otaSuccess = false;
    otaStage = stage;
    otaUpdateError = error;
    strncpy(otaErrMsg, message, sizeof(otaErrMsg) - 1);
    otaErrMsg[sizeof(otaErrMsg) - 1] = '\0';
}

static String otaStatusJson() {
    String resp;
    JsonWriterArduino jw(resp);
    jw.boolean("ok", otaSuccess && !otaError);
    jw.boolean("inProgress", otaInProgress);
    jw.string("error", otaErrMsg);
    jw.string("stage", otaStage);
    jw.u32("updateError", otaUpdateError);
    jw.u32("attempt", otaAttempt);
    jw.u32("receivedBytes", otaBytes);
    jw.u32("totalBytes", otaTotal);
    jw.finish();
    return resp;
}

static void httpOtaStatus() {
    server.send(200, "application/json", otaStatusJson());
}

static void httpOtaUpload() {
    HTTPUpload &up = server.upload();

    if (up.status == UPLOAD_FILE_START) {
        // WebServer resets this client to 5 s before parsing. Set the payload
        // read's idle timeout here, without changing other HTTP requests.
        server.client().setTimeout(30000);
        ++otaAttempt;
        otaUploadEnded = false;
        otaInProgress = true;
        otaSuccess    = false;
        otaError      = false;
        otaBytes      = 0;
        otaTotal      = 0;
        otaStage      = "begin";
        otaUpdateError = 0;
        otaErrMsg[0]  = '\0';
        T2CAN_SERIAL_PRINTF("[OTA] Start: %s\n", up.filename.c_str());

        if (!wifiBootWindowService()) {
            otaRecordFailure("begin", "Wi-Fi maintenance window expired", 0);
            otaInProgress = false;
            return;
        }
        if (!prepareCanForMaintenance()) {
            otaRecordFailure("maintenance", "CAN stop not confirmed; OTA refused. Reboot required.", 0);
            return;
        }
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            otaRecordFailure("begin", Update.getError() ? Update.errorString() : "Update begin failed without an error code", Update.getError());
            T2CAN_SERIAL_PRINTF("[OTA] begin() failed: %s\n", otaErrMsg);
        }
    } else if (up.status == UPLOAD_FILE_WRITE) {
        otaBytes += up.currentSize; // Received payload, including failed writes.
        if (!otaError && !wifiBootWindowService()) {
            otaRecordFailure("write", "Wi-Fi maintenance window expired", 0);
            Update.abort();
            otaInProgress = false;
            return;
        }
        if (!otaError) {
            otaStage = "write";
            if (Update.write(up.buf, up.currentSize) != up.currentSize) {
                otaRecordFailure("write", Update.errorString(), Update.getError());
                Update.abort();
                T2CAN_SERIAL_PRINTF("[OTA] write() failed: %s\n", otaErrMsg);
            }
        }
    } else if (up.status == UPLOAD_FILE_END) {
        otaUploadEnded = true;
        if (!otaError && Update.end(true)) {
            otaSuccess = true;
            otaStage   = "complete";
            otaTotal   = otaBytes;
            T2CAN_SERIAL_PRINTF("[OTA] Success: %u bytes\n", up.totalSize);
        } else if (!otaError) {
            otaRecordFailure("end", Update.errorString(), Update.getError());
            Update.abort();
            T2CAN_SERIAL_PRINTF("[OTA] end() failed: %s\n", otaErrMsg);
        }
        otaInProgress = false;
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        // totalSize counts dispatched chunks; currentSize may contain a final
        // undispatched partial chunk. Never count the same WRITE twice.
        const uint32_t received = up.totalSize + (otaUploadEnded ? 0 : up.currentSize);
        if (received > otaBytes) otaBytes = received;
        const uint8_t priorError = Update.getError();
        Update.abort();
        if (!otaError) {
            otaRecordFailure("abort", "Upload interrupted (connection closed or receive timeout)",
                             priorError ? priorError : Update.getError());
        }
        otaInProgress = false;
        T2CAN_SERIAL_PRINTLN("[OTA] Aborted");
    }
}

static void httpOtaFinish() {
    bool ok = otaSuccess && !otaError;
    server.sendHeader("Connection", "close");
    server.send(200, "application/json", otaStatusJson());
    if (ok) {
        delay(700);
        // The image just written is still unvalidated; confirm the *running*
        // slot before restarting so the reboot itself is not read as a crash.
        otaRollbackConfirm("ota finished");
        restartT2CanSafely();
    }
}

static uint8_t researchCaptureParseSlot(const String &raw) {
  String s = raw;
  s.trim();
  s.toUpperCase();
  if (s == "A" || s == "0") return RESEARCH_CAPTURE_LABEL_A;
  if (s == "B" || s == "1") return RESEARCH_CAPTURE_LABEL_B;
  if (s == "C" || s == "2") return RESEARCH_CAPTURE_LABEL_C;
  if (s == "D" || s == "3") return RESEARCH_CAPTURE_LABEL_D;
  return RESEARCH_CAPTURE_LABEL_NONE;
}

static String researchCaptureJsonEscape(const char *in) {
  return escapedTextArduino(in, in ? strlen(in) : 0, JsonTextPolicy::Research);
}

static const char *researchCapturePhysicalBusName(uint8_t bus) {
  return bus == RESEARCH_CAPTURE_BUS_PARTY ? "CAN A" :
         bus == RESEARCH_CAPTURE_BUS_VH ? "CAN B" : "UNKNOWN";
}

static const char *researchCaptureProfileBusName(uint8_t bus) {
  return bus == RESEARCH_CAPTURE_BUS_PARTY ? activeProfileCanAName() :
         bus == RESEARCH_CAPTURE_BUS_VH ? activeProfileCanBName() : "UNKNOWN";
}

static String researchCaptureStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  uint8_t state, mode, currentSlot, lastSlot, preValid, nextPost, lastPre, lastPost, postCount;
  uint16_t segment, completed, knownIds, triggerRows;
  uint32_t count, start, requests, ignored, dropped, preWindowMs, postWindowMs, extendedPreIntervalMs;
  uint32_t rawPreStartIndex, rawPreFrameCount, rawArchiveCount, rawTriggerMs, rawPostDeadlineMs, rawEvicted, rawPreCoverageMs;
  uint32_t autoQualifiedTransitions, autoTriggerCount, autoRejectLane, autoRejectWarmup, autoRejectBusy, autoMergedEvents;
  uint32_t autoOpenCount, autoBlockedCount, autoLastTriggerMs;
  uint8_t autoLastEvent, autoLastFrom, autoLastTo;
  bool rawTriggered;
  bool exporting;
  bool psram;
  char labels[RESEARCH_CAPTURE_LABEL_SLOTS][RESEARCH_CAPTURE_LABEL_BYTES] = {};
  char currentLabel[RESEARCH_CAPTURE_LABEL_BYTES] = {};
  char lastLabel[RESEARCH_CAPTURE_LABEL_BYTES] = {};
  ResearchCaptureLatest lane239 = {};
  ResearchCaptureLatest alc399 = {};

  portENTER_CRITICAL(&researchCaptureMux);
  state = researchCaptureState;
  mode = researchCaptureMode;
  count = researchCaptureCount;
  segment = researchCaptureSegment;
  completed = researchCaptureCompletedSegments;
  knownIds = researchCaptureKnownIds;
  currentSlot = researchCaptureCurrentLabelSlot;
  lastSlot = researchCaptureLastLabelSlot;
  preValid = (uint8_t)(researchCapturePreValidCount + researchCapturePreExtValidCount);
  preWindowMs = researchCapturePreWindowMs;
  postWindowMs = researchCapturePostWindowMs;
  extendedPreIntervalMs = researchCaptureExtendedIntervalMs(preWindowMs);
  postCount = researchCapturePostCountForWindow(postWindowMs);
  nextPost = researchCaptureNextPostIndex;
  lastPre = researchCaptureLastPreSnapshotsCopied;
  lastPost = researchCaptureLastPostSnapshotsCopied;
  triggerRows = researchCaptureLastTriggerRows;
  start = researchCaptureStartMs;
  requests = researchCaptureRequests;
  ignored = researchCaptureIgnored;
  dropped = researchCaptureDropped;
  rawPreStartIndex = researchCaptureRawPreStartIndex;
  rawPreFrameCount = researchCaptureRawPreFrameCount;
  rawArchiveCount = researchCaptureRawArchiveCount;
  rawTriggerMs = researchCaptureRawTriggerMs;
  rawPostDeadlineMs = researchCaptureRawPostDeadlineMs;
  rawEvicted = researchCaptureRawEvicted;
  rawPreCoverageMs = researchCaptureRawPreCoverageMsLocked(now);
  rawTriggered = researchCaptureRawTriggered;
  exporting = researchCaptureExporting;
  autoQualifiedTransitions = researchCaptureAutoQualifiedTransitions;
  autoTriggerCount = researchCaptureAutoTriggerCount;
  autoRejectLane = researchCaptureAutoRejectLane;
  autoRejectWarmup = researchCaptureAutoRejectWarmup;
  autoRejectBusy = researchCaptureAutoRejectBusy;
  autoMergedEvents = researchCaptureAutoMergedEvents;
  autoOpenCount = researchCaptureAutoOpenCount;
  autoBlockedCount = researchCaptureAutoBlockedCount;
  autoLastTriggerMs = researchCaptureAutoLastTriggerMs;
  autoLastEvent = researchCaptureAutoLastEvent;
  autoLastFrom = researchCaptureAutoLastFrom;
  autoLastTo = researchCaptureAutoLastTo;
  psram = researchCaptureUsingPsram;
  memcpy(labels, researchCaptureLabels, sizeof(labels));
  if (researchCaptureLatest) {
    lane239 = researchCaptureLatest[researchCaptureStateIndex(RESEARCH_CAPTURE_BUS_PARTY, 0x239)];
    alc399 = researchCaptureLatest[researchCaptureStateIndex(RESEARCH_CAPTURE_BUS_PARTY, 0x399)];
  }
  if (segment > 0 && segment <= RESEARCH_CAPTURE_MAX_SEGMENTS) {
    const ResearchCaptureSegmentMeta &meta = researchCaptureSegments[segment - 1];
    strncpy(lastLabel, meta.label, sizeof(lastLabel) - 1);
    if (state == RESEARCH_CAPTURE_CAPTURING) strncpy(currentLabel, meta.label, sizeof(currentLabel) - 1);
  }
  portEXIT_CRITICAL(&researchCaptureMux);

  const bool laneValid = lane239.valid && lane239.dlc >= 7;
  const bool alcValid = alc399.valid && alc399.dlc >= 7;
  const DasLane239Decoded laneDecoded = dasLane239DecodePure(lane239.data, lane239.dlc);
  const uint8_t alcRaw = alcValid ? das399ReadAlcPure(alc399.data, alc399.dlc) : 0xFF;
  const uint8_t leftLaneExists = laneDecoded.valid ? (laneDecoded.leftLaneExists ? 1 : 0) : 0xFF;
  const uint8_t rightLaneExists = laneDecoded.valid ? (laneDecoded.rightLaneExists ? 1 : 0) : 0xFF;
  const uint8_t leftLineUsage = laneDecoded.valid ? laneDecoded.leftLineUsage : 0xFF;
  const uint8_t rightLineUsage = laneDecoded.valid ? laneDecoded.rightLineUsage : 0xFF;
  const uint8_t leftFork = laneDecoded.valid ? laneDecoded.leftFork : 0xFF;
  const uint8_t rightFork = laneDecoded.valid ? laneDecoded.rightFork : 0xFF;
  const uint32_t laneAge = lane239.valid ? (uint32_t)(now - lane239.lastSeenMs) : 999999UL;
  const uint32_t alcAge = alc399.valid ? (uint32_t)(now - alc399.lastSeenMs) : 999999UL;

  // Reference decode for legacy/public Tesla DAS_lanes geometry. YL mapping is being validated empirically.
  const int32_t virtualLaneWidthX10000 = laneValid ? (20000 + 3125 * (int32_t)((lane239.data[0] >> 4) & 0x0FU)) : 0;
  const uint16_t laneViewRange = laneValid ? (uint16_t)lane239.data[1] : 0U;
  const int32_t virtualLaneC0X10000 = laneValid ? (-35000 + 350 * (int32_t)lane239.data[2]) : 0;
  const int32_t virtualLaneC1X100000 = laneValid ? (-20000 + 160 * (int32_t)lane239.data[3]) : 0;
  const int32_t virtualLaneC2X1000000 = laneValid ? (-2500 + 20 * (int32_t)lane239.data[4]) : 0;
  const bool rawMode = researchCaptureModeIsRaw(mode);
  const uint32_t rawRequiredPreMs = mode == RESEARCH_CAPTURE_MODE_RAW_AUTO_ALC
      ? RESEARCH_CAPTURE_RAW_AUTO_PRE_MS : researchCaptureRawManualPreMsForMode(mode);
  const uint32_t rawPostMs = researchCaptureRawPostMsForMode(mode);
  const bool rawPreReady = rawPreCoverageMs >= rawRequiredPreMs;
  const bool rawManualPreReady = rawPreCoverageMs >= researchCaptureRawManualPreMsForMode(mode);

  uint32_t remaining = 0;
  if (state == RESEARCH_CAPTURE_CAPTURING) {
    if (rawMode && rawPostDeadlineMs != 0) {
      remaining = (int32_t)(rawPostDeadlineMs - now) > 0 ? (uint32_t)(rawPostDeadlineMs - now) : 0U;
    } else if (!rawMode && start != 0) {
      const uint32_t elapsed = (uint32_t)(now - start);
      const uint32_t postEnd = postCount ? RESEARCH_CAPTURE_POST_TARGETS[postCount - 1U] : 0U;
      remaining = elapsed >= postEnd ? 0 : (postEnd - elapsed);
    }
  }
  const uint32_t rawRingUsagePermille = RESEARCH_CAPTURE_RAW_PRE_CAPACITY
      ? ((uint32_t)rawPreFrameCount * 1000u + RESEARCH_CAPTURE_RAW_PRE_CAPACITY / 2u) / RESEARCH_CAPTURE_RAW_PRE_CAPACITY : 0u;
  const uint32_t rawArchiveUsagePermille = RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY
      ? ((uint32_t)rawArchiveCount * 1000u + RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY / 2u) / RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY : 0u;
  size_t allocatedMainBytes, allocatedAuxBytes, allocatedCommonBytes;
  portENTER_CRITICAL(&researchCaptureMux);
  allocatedMainBytes = researchCaptureAllocatedMainBytes;
  allocatedAuxBytes = researchCaptureAllocatedAuxBytes;
  allocatedCommonBytes = (researchCaptureLatest ? RESEARCH_CAPTURE_LATEST_BYTES : 0U)
                       + (researchCaptureKnownIndices ? RESEARCH_CAPTURE_KNOWN_BYTES : 0U);
  portEXIT_CRITICAL(&researchCaptureMux);
  const size_t memoryBytes = allocatedMainBytes + allocatedAuxBytes + allocatedCommonBytes;
  const size_t psramTotalBytes = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  const size_t psramFreeBytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  const uint32_t effectiveCapacity = rawMode ? RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY : RESEARCH_CAPTURE_CAPACITY;
  const uint8_t effectiveMaxSegments = rawMode ? RESEARCH_CAPTURE_RAW_MAX_SEGMENTS : RESEARCH_CAPTURE_MAX_SEGMENTS;
  const char *fullReason = "NONE";
  if (state == RESEARCH_CAPTURE_FULL) {
    if (rawMode && rawArchiveCount >= RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY) fullReason = "ARCHIVE";
    else if (segment >= effectiveMaxSegments) fullReason = "SEGMENTS";
    else fullReason = rawMode ? "ARCHIVE" : "SAMPLES";
  }

  // Fixed keys, scalar values and built-in descriptions fit in 3072 bytes.
  // User labels may double in size when escaped; reserve them separately.
  size_t jsonCapacity = 3072u + 2u * (strlen(currentLabel) + strlen(lastLabel));
  for (uint8_t i = 0; i < RESEARCH_CAPTURE_LABEL_SLOTS; ++i)
    jsonCapacity += 2u * strlen(labels[i]);
  String j; j.reserve(jsonCapacity);
  j = "{\"diagnosticOnly\":true,\"captureGeneratesTx\":false,\"recordsExisting3f8Tx\":true,\"recordsExisting399Tx\":true";
  JsonWriterArduino jw(j, true);
  jw.string("state", researchCaptureStateName(state));
  jw.string("fullReason", fullReason);
  jw.boolean("exporting", exporting);
  jw.string("captureMode", researchCaptureModeName(mode));
  jw.string("canAName", activeProfileCanAName());
  jw.string("canBName", activeProfileCanBName());
  jw.boolean("rawAutoAlcSupported", activeProfileIsYl());
  jw.boolean("capturing", state == RESEARCH_CAPTURE_CAPTURING);
  jw.u32("segment", (uint32_t)(segment));
  jw.u32("completedSegments", (uint32_t)(completed));
  jw.string("currentSlot", researchCaptureLabelSlotName(currentSlot));
  jw.string("lastSlot", researchCaptureLabelSlotName(lastSlot));
  jw.string("currentLabel", researchCaptureJsonEscape(currentLabel));
  jw.string("lastLabel", researchCaptureJsonEscape(lastLabel));
  jw.beginObject("labels");
  for (uint8_t i = 0; i < RESEARCH_CAPTURE_LABEL_SLOTS; i++) {
    jw.string(researchCaptureLabelSlotName(i), researchCaptureJsonEscape(labels[i]));
  }
  jw.endObject();
  jw.u32("samples", (uint32_t)(count));
  jw.u32("capacity", (uint32_t)(effectiveCapacity));
  jw.u32("maxSegments", (uint32_t)(effectiveMaxSegments));
  jw.u32("knownIds", (uint32_t)(knownIds));
  jw.u32("preSnapshotsReady", (uint32_t)(preValid));
  jw.u32("preSnapshotSlots", (uint32_t)(RESEARCH_CAPTURE_PRE_SLOT_COUNT));
  jw.u32("lastPreSnapshotsCopied", (uint32_t)(lastPre));
  jw.u32("lastTriggerRows", (uint32_t)(triggerRows));
  jw.u32("lastPostSnapshotsCopied", (uint32_t)(lastPost));
  jw.u32("nextPostIndex", (uint32_t)(nextPost));
  jw.u32("remainingMs", (uint32_t)(remaining));
  jw.u32("preMs", preWindowMs); // backward-compatible alias
  jw.u32("postMs", postWindowMs); // backward-compatible alias
  jw.u32("preWindowMs", (uint32_t)(preWindowMs));
  jw.u32("postWindowMs", (uint32_t)(postWindowMs));
  jw.u32("preDenseIntervalMs", (uint32_t)(RESEARCH_CAPTURE_PRE_DENSE_INTERVAL_MS));
  jw.u32("preExtendedIntervalMs", (uint32_t)(extendedPreIntervalMs));
  jw.u32("postSnapshotCount", (uint32_t)(postCount));
  jw.u32("requests", (uint32_t)(requests));
  jw.u32("ignored", (uint32_t)(ignored));
  jw.u32("dropped", (uint32_t)(dropped));
  jw.boolean("rawTriggered", rawTriggered);
  jw.u32("rawTriggerMs", (uint32_t)(rawTriggerMs));
  jw.u32("rawRingStartIndex", (uint32_t)(rawPreStartIndex));
  jw.u32("rawRingFrames", (uint32_t)(rawPreFrameCount));
  jw.u32("rawRingCapacity", (uint32_t)(RESEARCH_CAPTURE_RAW_PRE_CAPACITY));
  jw.fixed("rawRingUsagePct", (int32_t)rawRingUsagePermille, 1u);
  jw.u32("rawArchiveFrames", (uint32_t)(rawArchiveCount));
  jw.u32("rawArchiveCapacity", (uint32_t)(RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY));
  jw.fixed("rawArchiveUsagePct", (int32_t)rawArchiveUsagePermille, 1u);
  jw.u32("rawEvicted", (uint32_t)(rawEvicted));
  jw.u32("rawPreCoverageMs", (uint32_t)(rawPreCoverageMs));
  jw.boolean("rawPreReady", rawPreReady);
  jw.boolean("rawManualPreReady", rawManualPreReady);
  jw.u32("autoQualifiedTransitions", (uint32_t)(autoQualifiedTransitions));
  jw.u32("autoTriggerCount", (uint32_t)(autoTriggerCount));
  jw.u32("autoRejectLane", (uint32_t)(autoRejectLane));
  jw.u32("autoRejectWarmup", (uint32_t)(autoRejectWarmup));
  jw.u32("autoRejectBusy", (uint32_t)(autoRejectBusy));
  jw.u32("autoMergedEvents", (uint32_t)(autoMergedEvents));
  jw.u32("autoOpenCount", (uint32_t)(autoOpenCount));
  jw.u32("autoBlockedCount", (uint32_t)(autoBlockedCount));
  jw.u32("autoLastTriggerAgeMs", (uint32_t)((autoLastTriggerMs ? now - autoLastTriggerMs : 999999UL)));
  jw.string("autoLastEvent", researchCaptureAutoEventName(autoLastEvent));
  jw.u32("autoLastFrom", (uint32_t)(autoLastFrom));
  jw.u32("autoLastTo", (uint32_t)(autoLastTo));
  jw.string("autoLastFromName", autoLastFrom == 0xFF ? "NONE" : alcStateName(autoLastFrom));
  jw.string("autoLastToName", autoLastTo == 0xFF ? "NONE" : alcStateName(autoLastTo));
  jw.u32("rawPreMs", (uint32_t)(rawRequiredPreMs));
  jw.u32("rawPostMs", (uint32_t)(rawPostMs));
  jw.boolean("usingPsram", psram);
  jw.u32("memoryBytes", (uint32_t)(memoryBytes));
  jw.u32("psramTotalBytes", (uint32_t)(psramTotalBytes));
  jw.u32("psramFreeBytes", (uint32_t)(psramFreeBytes));
  jw.string("snapshotPlan", rawMode
      ? (mode == RESEARCH_CAPTURE_MODE_ULC_CONFIRM
          ? "ULC CONFIRM targeted RX · PRE 3s + trigger + POST 7s · 6 IDs · CAN A + CAN B"
          : mode == RESEARCH_CAPTURE_MODE_RAW_AUTO_ALC
            ? "RAW AUTO LEFT OPEN 6/8 ↔ BLOCKED other state · PRE 2s + POST 2s · manual C/D PRE 5s + POST 2s"
            : "RAW RX ring PRE 5s + trigger + POST 2s · auto re-arm")
      : "rolling snapshot PRE + trigger + selected POST");
  jw.boolean("alcValid", alcValid);
  jw.u32("alcRaw", (uint32_t)(alcRaw));
  jw.string("alcName", alcValid ? alcStateName(alcRaw) : "NO DATA");
  jw.u32("alcAgeMs", (uint32_t)(alcAge));
  jw.boolean("lane239Valid", laneValid);
  jw.u32("lane239AgeMs", (uint32_t)(laneAge));
  jw.u32("leftLaneExists", (uint32_t)(leftLaneExists));
  jw.u32("rightLaneExists", (uint32_t)(rightLaneExists));
  jw.u32("leftLineUsageRaw", (uint32_t)(leftLineUsage));
  jw.u32("rightLineUsageRaw", (uint32_t)(rightLineUsage));
  jw.u32("leftForkRaw", (uint32_t)(leftFork));
  jw.u32("rightForkRaw", (uint32_t)(rightFork));
  jw.fixed("virtualLaneWidth", virtualLaneWidthX10000, 4u);
  jw.u32("laneViewRange", (uint32_t)(laneViewRange));
  jw.fixed("virtualLaneC0", virtualLaneC0X10000, 4u);
  jw.fixed("virtualLaneC1", virtualLaneC1X100000, 5u);
  jw.fixed("virtualLaneC2", virtualLaneC2X1000000, 6u);
  jw.finish();
  return j;
}

static void httpResearchCaptureStats() {
  server.send(200, "application/json", researchCaptureStatsToJson());
}

static void httpResearchCaptureStart() {
  if (!httpRequireLab()) return;
  const uint8_t slot = server.hasArg("slot") ? researchCaptureParseSlot(server.arg("slot")) : RESEARCH_CAPTURE_LABEL_NONE;
  if (slot >= RESEARCH_CAPTURE_LABEL_SLOTS) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"slot must be A, B, C or D\"}");
    return;
  }
  const bool ok = researchCaptureRequest(slot);
  server.send(ok ? 202 : 409, "application/json", researchCaptureStatsToJson());
}

static void httpResearchCaptureLabels() {
  if (!httpRequireLab()) return;
  if (!server.hasArg("slot") || !server.hasArg("label")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"slot and label are required\"}");
    return;
  }
  const uint8_t slot = researchCaptureParseSlot(server.arg("slot"));
  const String label = server.arg("label");
  if (slot >= RESEARCH_CAPTURE_LABEL_SLOTS || !researchCaptureSetLabel(slot, label)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"label must be 1-63 UTF-8 bytes\"}");
    return;
  }
  server.send(200, "application/json", researchCaptureStatsToJson());
}


static void httpResearchCaptureConfig() {
  if (!httpRequireLab()) return;
  if (!server.hasArg("preMs") || !server.hasArg("postMs")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"preMs and postMs are required\"}");
    return;
  }
  const uint32_t preMs = (uint32_t)server.arg("preMs").toInt();
  const uint32_t postMs = (uint32_t)server.arg("postMs").toInt();
  if (!researchCapturePreWindowSupported(preMs) || !researchCapturePostWindowSupported(postMs)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"PRE must be 2000/5000/10000/15000 ms and POST 2000/5000/10000 ms\"}");
    return;
  }
  if (!researchCaptureSetConfig(preMs, postMs)) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"capture busy or NVS write failed\"}");
    return;
  }
  server.send(200, "application/json", researchCaptureStatsToJson());
}

static void httpResearchCaptureMode() {
  if (!httpRequireLab()) return;
  if (!server.hasArg("mode")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode is required\"}");
    return;
  }
  String raw = server.arg("mode");
  raw.trim(); raw.toUpperCase();
  uint8_t mode = 0xFF;
  if (raw == "SNAPSHOT" || raw == "0") mode = RESEARCH_CAPTURE_MODE_SNAPSHOT;
  else if (raw == "RAW_TRANSITION" || raw == "RAW" || raw == "1") mode = RESEARCH_CAPTURE_MODE_RAW_TRANSITION;
  if (mode == 0xFF) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode must be SNAPSHOT or RAW_TRANSITION\"}");
    return;
  }
  if (!researchCaptureSetMode(mode)) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"capture busy or NVS write failed\"}");
    return;
  }
  server.send(200, "application/json", researchCaptureStatsToJson());
}

static void httpResearchCaptureReset() {
  if (!httpRequireLab()) return;
  portENTER_CRITICAL(&researchCaptureMux);
  const bool exporting = researchCaptureExporting;
  portEXIT_CRITICAL(&researchCaptureMux);
  if (exporting) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"CSV export active\"}");
    return;
  }
  researchCaptureReset();
  server.send(200, "application/json", researchCaptureStatsToJson());
}

static void researchCaptureCsvHex(const uint8_t *data, uint8_t dlc, char *out, size_t outLen) {
  // Preserve the existing CSV formatter's conservative small-buffer limit.
  const size_t fitting = outLen > 4u ? (outLen - 4u) / 3u + 1u : 0u;
  size_t count = dlc > 8u ? 8u : dlc;
  if (count > fitting) count = fitting;
  formatHexBytesPure(data, count, out, outLen);
}

static void researchCaptureCsvQuote(const char *in, char *out, size_t outLen) {
  if (!out || outLen < 3) return;
  size_t pos = 0;
  out[pos++] = '"';
  for (const char *p = in ? in : ""; *p && pos + 3 < outLen; ++p) {
    if (*p == '"') out[pos++] = '"';
    out[pos++] = *p;
  }
  out[pos++] = '"';
  out[pos] = '\0';
}

static constexpr size_t RESEARCH_CAPTURE_CSV_CHUNK_BYTES = 8192;

static inline void researchCaptureCsvFlush(String &chunk) {
  if (!chunk.length()) return;
  server.sendContent(chunk.c_str(), chunk.length());
  chunk.remove(0);
}

static inline void researchCaptureCsvAppend(String &chunk, const char *line) {
  if (!line || !line[0]) return;
  const size_t len = strlen(line);
  if (chunk.length() && chunk.length() + len > RESEARCH_CAPTURE_CSV_CHUNK_BYTES) {
    researchCaptureCsvFlush(chunk);
  }
  if (len >= RESEARCH_CAPTURE_CSV_CHUNK_BYTES) {
    server.sendContent(line, len);
    return;
  }
  chunk.concat(line, len);
}

static inline void researchCaptureCsvEndExport() {
  portENTER_CRITICAL(&researchCaptureMux);
  researchCaptureExporting = false;
  portEXIT_CRITICAL(&researchCaptureMux);
}

static uint32_t researchCaptureCsvExportRows(uint8_t mode, uint32_t count, uint16_t rawCompleted,
                                             const ResearchCaptureEntry *entries,
                                             const ResearchCaptureRawEntry *archive) {
  if (researchCaptureModeIsRaw(mode)) {
    if (!archive || rawCompleted == 0) return 0;
    const uint16_t exportSegments = rawCompleted > RESEARCH_CAPTURE_RAW_MAX_SEGMENTS
        ? RESEARCH_CAPTURE_RAW_MAX_SEGMENTS : rawCompleted;
    uint32_t rows = 0;
    for (uint16_t seg = 1; seg <= exportSegments; seg++) {
      const ResearchCaptureSegmentMeta meta = researchCaptureSegments[seg - 1U];
      if (meta.rawFrameCount == 0) continue;
      const uint32_t end = meta.rawStartIndex + meta.rawFrameCount;
      if (end > RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY) continue;
      rows += meta.rawFrameCount;
    }
    return rows;
  }

  if (!entries) return 0;
  uint32_t rows = 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint16_t segment = entries[i].segment;
    if (segment != 0 && segment <= RESEARCH_CAPTURE_MAX_SEGMENTS) rows++;
  }
  return rows;
}

static void httpResearchCaptureCsv() {
  uint8_t state, mode;
  uint32_t count;
  uint16_t rawCompleted;
  ResearchCaptureEntry *entries;
  ResearchCaptureRawEntry *archive;

  // Freeze only archive-mutating operations while exporting. RX observation and
  // the independent RAW PRE ring continue running; completed archive rows are
  // immutable until this flag is cleared.
  portENTER_CRITICAL(&researchCaptureMux);
  state = researchCaptureState;
  if (state == RESEARCH_CAPTURE_CAPTURING || researchCaptureExporting) {
    portEXIT_CRITICAL(&researchCaptureMux);
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"capture or CSV export still active\"}");
    return;
  }
  researchCaptureExporting = true;
  mode = researchCaptureMode;
  count = researchCaptureCount;
  rawCompleted = researchCaptureCompletedSegments;
  entries = researchCaptureEntries;
  archive = researchCaptureRawArchiveBase();
  portEXIT_CRITICAL(&researchCaptureMux);

  const uint32_t exportRows = researchCaptureCsvExportRows(mode, count, rawCompleted, entries, archive);
  server.sendHeader("X-T2CAN-CSV-Rows", String((unsigned long)exportRows));
  server.sendHeader("Content-Disposition", "attachment; filename=CAN_Research_Capture.csv");
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("segment_id,label_slot,label,phase,relative_ms,trigger_uptime_ms,snapshot_uptime_ms,frame_age_ms,physical_bus,bus_role,source,tx_ok,id,dlc,raw\n");

  String chunk;
  chunk.reserve(RESEARCH_CAPTURE_CSV_CHUNK_BYTES);
  char line[640];

  if (researchCaptureModeIsRaw(mode)) {
    if (rawCompleted == 0 || !archive) {
      server.sendContent("# RAW capture has no completed segment yet\n");
      server.sendContent("", 0);
      researchCaptureCsvEndExport();
      return;
    }

    const uint16_t exportSegments = rawCompleted > RESEARCH_CAPTURE_RAW_MAX_SEGMENTS
        ? RESEARCH_CAPTURE_RAW_MAX_SEGMENTS : rawCompleted;
    for (uint16_t seg = 1; seg <= exportSegments; seg++) {
      // Completed segment metadata and archive rows cannot be mutated while
      // researchCaptureExporting is true, so no per-row critical section is needed.
      const ResearchCaptureSegmentMeta meta = researchCaptureSegments[seg - 1U];
      if (meta.rawFrameCount == 0) continue;

      char quotedLabel[(RESEARCH_CAPTURE_LABEL_BYTES * 2) + 4];
      researchCaptureCsvQuote(meta.label, quotedLabel, sizeof(quotedLabel));
      const uint32_t end = meta.rawStartIndex + meta.rawFrameCount;
      if (end > RESEARCH_CAPTURE_RAW_ARCHIVE_CAPACITY) continue;

      snprintf(line, sizeof(line),
               "#segment_summary,segment_id=%u,label_slot=%s,label=%s,trigger_alc_from=%d,trigger_alc_to=%d,left_lane_exists=%d,left_line_usage=%d,right_lane_exists=%d,das_state=%d,road_class=%d,gps_road_match=%d,nav_route_active=%d,controlled_access=%d,left_off_ramp=%d,right_off_ramp=%d,road_age_ms=%ld\n",
               (unsigned)seg, researchCaptureLabelSlotName(meta.labelSlot), quotedLabel,
               meta.triggerAlcFrom == 0xFF ? -1 : (int)meta.triggerAlcFrom,
               meta.triggerAlcTo == 0xFF ? -1 : (int)meta.triggerAlcTo,
               meta.triggerLeftLaneExists == 0xFF ? -1 : (int)meta.triggerLeftLaneExists,
               meta.triggerLeftLineUsage == 0xFF ? -1 : (int)meta.triggerLeftLineUsage,
               meta.triggerRightLaneExists == 0xFF ? -1 : (int)meta.triggerRightLaneExists,
               meta.triggerDasState == 0xFF ? -1 : (int)meta.triggerDasState,
               meta.triggerRoadClass == 0xFF ? -1 : (int)meta.triggerRoadClass,
               meta.triggerGpsRoadMatch == 0xFF ? -1 : (int)meta.triggerGpsRoadMatch,
               meta.triggerNavRouteActive == 0xFF ? -1 : (int)meta.triggerNavRouteActive,
               meta.triggerControlledAccess == 0xFF ? -1 : (int)meta.triggerControlledAccess,
               meta.triggerLeftOffRamp == 0xFF ? -1 : (int)meta.triggerLeftOffRamp,
               meta.triggerRightOffRamp == 0xFF ? -1 : (int)meta.triggerRightOffRamp,
               meta.triggerRoadAgeMs == 0xFFFFFFFFUL ? -1L : (long)meta.triggerRoadAgeMs);
      researchCaptureCsvAppend(chunk, line);

      for (uint32_t i = 0; i < meta.rawFrameCount; i++) {
        const ResearchCaptureRawEntry e = archive[meta.rawStartIndex + i];
        const int32_t rel = (int32_t)(e.timestampMs - meta.triggerMs);
        const char *phase = rel < 0 ? "RAW_PRE" : (rel == 0 ? "RAW_TRIGGER_MS" : "RAW_POST");
        const char *physicalBus = researchCapturePhysicalBusName(e.bus);
        const char *busRole = researchCaptureProfileBusName(e.bus);
        const char *source = "RX";
        const int txOk = -1;
        char raw[32]; researchCaptureCsvHex(e.data, e.dlc, raw, sizeof(raw));
        snprintf(line, sizeof(line), "%u,%s,%s,%s,%ld,%lu,%lu,0,%s,%s,%s,%d,0x%03X,%u,\"%s\"\n",
                 (unsigned)seg, researchCaptureLabelSlotName(meta.labelSlot), quotedLabel, phase, (long)rel,
                 (unsigned long)meta.triggerMs, (unsigned long)e.timestampMs, physicalBus, busRole, source, txOk,
                 (unsigned)e.id, (unsigned)e.dlc, raw);
        researchCaptureCsvAppend(chunk, line);
        if ((i & 0x3FFU) == 0x3FFU) vTaskDelay(1);
      }
    }
    researchCaptureCsvFlush(chunk);
    server.sendContent("", 0);
    researchCaptureCsvEndExport();
    return;
  }

  // SNAPSHOT CSV path. Export guard keeps entries and segment metadata stable.
  if (!entries) {
    server.sendContent("# Snapshot capture buffer unavailable\n");
    server.sendContent("", 0);
    researchCaptureCsvEndExport();
    return;
  }
  uint16_t lastSummarySegment = 0;
  for (uint32_t i = 0; i < count; i++) {
    const ResearchCaptureEntry e = entries[i];
    if (e.segment == 0 || e.segment > RESEARCH_CAPTURE_MAX_SEGMENTS) continue;

    const ResearchCaptureSegmentMeta meta = researchCaptureSegments[e.segment - 1U];
    if (lastSummarySegment != e.segment) {
      lastSummarySegment = e.segment;
      char summaryLabel[(RESEARCH_CAPTURE_LABEL_BYTES * 2) + 4];
      researchCaptureCsvQuote(meta.label, summaryLabel, sizeof(summaryLabel));
      snprintf(line, sizeof(line),
               "#segment_summary,segment_id=%u,label_slot=%s,label=%s,trigger_alc_from=%d,trigger_alc_to=%d,left_lane_exists=%d,left_line_usage=%d,right_lane_exists=%d,das_state=%d,road_class=%d,gps_road_match=%d,nav_route_active=%d,controlled_access=%d,left_off_ramp=%d,right_off_ramp=%d,road_age_ms=%ld\n",
               (unsigned)e.segment, researchCaptureLabelSlotName(meta.labelSlot), summaryLabel,
               meta.triggerAlcFrom == 0xFF ? -1 : (int)meta.triggerAlcFrom,
               meta.triggerAlcTo == 0xFF ? -1 : (int)meta.triggerAlcTo,
               meta.triggerLeftLaneExists == 0xFF ? -1 : (int)meta.triggerLeftLaneExists,
               meta.triggerLeftLineUsage == 0xFF ? -1 : (int)meta.triggerLeftLineUsage,
               meta.triggerRightLaneExists == 0xFF ? -1 : (int)meta.triggerRightLaneExists,
               meta.triggerDasState == 0xFF ? -1 : (int)meta.triggerDasState,
               meta.triggerRoadClass == 0xFF ? -1 : (int)meta.triggerRoadClass,
               meta.triggerGpsRoadMatch == 0xFF ? -1 : (int)meta.triggerGpsRoadMatch,
               meta.triggerNavRouteActive == 0xFF ? -1 : (int)meta.triggerNavRouteActive,
               meta.triggerControlledAccess == 0xFF ? -1 : (int)meta.triggerControlledAccess,
               meta.triggerLeftOffRamp == 0xFF ? -1 : (int)meta.triggerLeftOffRamp,
               meta.triggerRightOffRamp == 0xFF ? -1 : (int)meta.triggerRightOffRamp,
               meta.triggerRoadAgeMs == 0xFFFFFFFFUL ? -1L : (long)meta.triggerRoadAgeMs);
      researchCaptureCsvAppend(chunk, line);
    }
    const char *phase = e.relativeMs < 0 ? "PRE_STATE" : (e.relativeMs == 0 ? "TRIGGER_STATE" : "POST_STATE");
    const char *physicalBus = researchCapturePhysicalBusName(e.bus);
    const char *busRole = researchCaptureProfileBusName(e.bus);
    const bool isTx = (e.flags & RESEARCH_CAPTURE_FLAG_TX) != 0;
    const int txOk = isTx ? ((e.flags & RESEARCH_CAPTURE_FLAG_TX_OK) != 0 ? 1 : 0) : -1;
    const int64_t snapMs = (int64_t)meta.triggerMs + (int64_t)e.relativeMs;
    char raw[32]; researchCaptureCsvHex(e.data, e.dlc, raw, sizeof(raw));
    char quotedLabel[(RESEARCH_CAPTURE_LABEL_BYTES * 2) + 4];
    researchCaptureCsvQuote(meta.label, quotedLabel, sizeof(quotedLabel));
    snprintf(line, sizeof(line), "%u,%s,%s,%s,%d,%lu,%lld,%u,%s,%s,%s,%d,0x%03X,%u,\"%s\"\n",
             (unsigned)e.segment, researchCaptureLabelSlotName(meta.labelSlot), quotedLabel, phase, (int)e.relativeMs,
             (unsigned long)meta.triggerMs, (long long)snapMs, (unsigned)e.frameAgeMs,
             physicalBus, busRole, isTx ? "T2CAN_TX" : "RX", txOk, (unsigned)e.id, (unsigned)e.dlc, raw);
    researchCaptureCsvAppend(chunk, line);
    if ((i & 0x3FFU) == 0x3FFU) vTaskDelay(1);
  }
  researchCaptureCsvFlush(chunk);
  server.sendContent("", 0);
  researchCaptureCsvEndExport();
}


// ─── Universal Driver Monitoring Capture · read-only CAN A/B research ──────
static uint8_t driverMonitorParseSlot(const String &rawIn) {
  String raw = rawIn;
  raw.trim(); raw.toUpperCase();
  if (raw.length() != 1) return DRIVER_MONITOR_LABEL_NONE;
  const char c = raw[0];
  return (c >= 'A' && c <= 'F') ? (uint8_t)(c - 'A') : DRIVER_MONITOR_LABEL_NONE;
}

static void httpDriverMonitorStats() {
  server.send(200, "application/json", driverMonitorCaptureStatsToJson());
}

static void httpDriverMonitorStart() {
  if (!httpRequireLab()) return;
  const uint8_t slot = server.hasArg("slot") ? driverMonitorParseSlot(server.arg("slot")) : DRIVER_MONITOR_LABEL_NONE;
  if (slot >= DRIVER_MONITOR_LABEL_COUNT) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"slot must be A-F\"}");
    return;
  }
  const bool ok = driverMonitorCaptureRequest(slot);
  server.send(ok ? 202 : 409, "application/json", driverMonitorCaptureStatsToJson());
}

static void httpDriverMonitorReset() {
  if (!httpRequireLab()) return;
  driverMonitorCaptureReset();
  server.send(200, "application/json", driverMonitorCaptureStatsToJson());
}

static void httpDriverMonitorCsv() {
  if (!httpRequireLab()) return;

  uint16_t count = 0;
  if (!driverMonitorCaptureBeginExport(&count)) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"capture or CSV export still active\"}");
    return;
  }

  server.sendHeader("X-T2CAN-CSV-Rows", String((unsigned)count));
  server.sendHeader("Content-Disposition", "attachment; filename=Driver_Monitoring_Capture.csv");
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("segment,label,label_name,phase,relative_ms,uptime_ms,physical_bus,bus_role,can_id,dlc,raw,driver_interaction_raw,driver_interaction_name,das_hands_on_raw,epas_hands_on_raw,epas_torque_nm\n");

  char line[520];
  char raw[32];
  char epasTorque[20];
  for (uint16_t i = 0; i < count; i++) {
    DriverMonitorRecord r = {};
    if (!driverMonitorCaptureCopyRecord(i, &r)) continue;
    researchCaptureCsvHex(r.sample.data, r.sample.dlc, raw, sizeof(raw));
    const char *phase = r.relativeMs < 0 ? "PRE" : (r.relativeMs == 0 ? "TRIGGER" : "POST");
    const uint8_t interaction = (r.sample.id == DRIVER_MONITOR_ID_STATUS2)
        ? driver_monitor_capture_pure::driverMonitorInteractionLevelPure(r.sample.data, r.sample.dlc) : 0xFF;
    const int interactionRaw = interaction == 0xFF ? -1 : (int)interaction;
    const char *interactionName = interaction == 0xFF ? "" : driverMonitorInteractionName(interaction);
    const uint8_t dasHands = (r.sample.id == DRIVER_MONITOR_ID_DAS_STATUS)
        ? driver_monitor_capture_pure::driverMonitorDasHandsOnPure(r.sample.data, r.sample.dlc) : 0xFF;
    const uint8_t epasHands = (r.sample.id == DRIVER_MONITOR_ID_EPAS_STATUS)
        ? driver_monitor_capture_pure::driverMonitorEpasHandsOnPure(r.sample.data, r.sample.dlc) : 0xFF;
    const int16_t epasCenti = (r.sample.id == DRIVER_MONITOR_ID_EPAS_STATUS)
        ? driver_monitor_capture_pure::driverMonitorEpasTorqueCentiNmPure(r.sample.data, r.sample.dlc) : INT16_MIN;
    epasTorque[0] = '\0';
    if (epasCenti != INT16_MIN) (void)formatCentiPure((int32_t)epasCenti, epasTorque, sizeof(epasTorque));
    snprintf(line, sizeof(line), "%u,%s,%s,%s,%ld,%lu,%s,%s,0x%03X,%u,\"%s\",%d,%s,%d,%d,%s\n",
             (unsigned)r.segment, driverMonitorLabelSlotName(r.label), driverMonitorLabelName(r.label), phase,
             (long)r.relativeMs, (unsigned long)r.sample.ms, driverMonitorPhysicalBusName(r.sample.bus),
             driverMonitorProfileBusName(r.sample.bus), (unsigned)r.sample.id, (unsigned)r.sample.dlc, raw,
             interactionRaw, interactionName, dasHands == 0xFF ? -1 : (int)dasHands,
             epasHands == 0xFF ? -1 : (int)epasHands, epasTorque);
    server.sendContent(line);
    if ((i & 0x7FU) == 0x7FU) vTaskDelay(1);
  }
  server.sendContent("", 0);
  driverMonitorCaptureEndExport();
}

static void httpSystemStats() { server.send(200, "application/json", systemStatsToJson()); }



// ─── Universal v3.3 profile / feature policy APIs ───────────────────
static void writeProfileCapabilityJson(JsonWriterArduino &jw) {
  jw.boolean("nagSupported", activeProfileNagSupported());
  jw.boolean("nagTorqueSupported", activeProfileNagTorqueSupported());
  jw.boolean("nagTsl9Supported", activeProfileNagTsl9Supported());
  jw.boolean("advancedEapSupported", activeProfileAdvancedEapSupported());
  jw.boolean("pedalMapSupported", activeProfilePedalMapSupported());
  jw.boolean("apDriveProfileSupported", activeProfileApDriveProfileSupported());
  jw.boolean("apDriveProfile", activeProfileApDriveProfileSupported() && apDriveProfileEnabled);
  jw.u32("apDriveProfileRegenRaw", apDriveProfileRegenRaw);
  jw.string("apDriveProfileRegenName", apDriveRegenNamePure(apDriveProfileRegenRaw));
  jw.boolean("bodyControlsSupported", activeProfileBodyControlsSupported());
  jw.boolean("euUnlockSupported", activeProfileEuUnlockSupported());
  jw.boolean("preheatSupported", activeProfilePreheatSupported());
}

static String vehicleProfileStatusJson() {
  String j;
  j.reserve(520);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("setupMode", vehicleProfileSetupMode);
  jw.boolean("nvsError", vehicleProfileNvsError);
  jw.boolean("migrationNotice", vehicleProfileMigrationNotice);
  jw.u32("profile", activeVehicleProfile);
  jw.string("profileName", vehicleProfileName(activeVehicleProfile));
  jw.u32("topology", activeVehicleTopology);
  jw.string("topologyName", vehicleProfileTopologyName(activeVehicleTopology));
  jw.string("canA", activeProfileCanAName());
  jw.string("canB", activeProfileCanBName());
  jw.u32("turn", activeTurnSignalVariant);
  jw.string("turnName", turnSignalVariantName(activeTurnSignalVariant));
  // Board capability: a board without the MCP2515 (Waveshare ESP32-S3-RS485-CAN)
  // owns a single TWAI controller and can only run the single-bus Party
  // topology. The panel uses this to offer exactly that layout and to hide the
  // single-CAN toggle, which is meaningless there.
  jw.boolean("partyOnlyBoard", (BOARD_CAN_CONTROLLERS & CAN_CTRL_MCP) == 0u);
  jw.boolean("singleCanToggleAvailable", MCP2515_PRESENT);
  writeProfileCapabilityJson(jw);
  jw.boolean("tlsscRestoreSupported", activeProfileTlsscRestoreSupported());
  jw.boolean("bannedSupported", activeProfileBannedCarSupported());
  jw.finish();
  return j;
}

static String v3FeaturePolicyJson() {
  const bool doorCancelReported = (activeProfileBodyControlsSupported() || activeProfileUsesYlTopology()) && doorOpenCancelEnabled;
  String j;
  j.reserve(390);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("lab", labMenuEnabled);
  jw.boolean("preheat", preheatMenuEnabled);
  jw.boolean("doorCancel", doorCancelReported);
  writeProfileCapabilityJson(jw);
  jw.boolean("banned", bannedCar);
  jw.boolean("tlsscRestore", tlsscRestoreEnabled);
  jw.boolean("tlsscRestoreSupported", activeProfileTlsscRestoreSupported());
  jw.boolean("bannedSupported", activeProfileBannedCarSupported());
  jw.boolean("canAAbsent", canAAbsent);
  jw.boolean("s3xy", s3xyBluetoothMasterIsEnabled());
  writeCanAStartupDiagnostics(jw);
  jw.boolean("canAConfiguredAbsent", canAConfiguredAbsent);
  jw.finish();
  return j;
}

static bool httpBoolArg(const char *name, bool &out) {
  if (!server.hasArg(name)) return false;
  const String value = server.arg(name);
  return parseHttpBoolPure(value.c_str(), value.length(), out, HttpBoolPolicy::StrictAliases);
}

static bool httpDecimalU16InRange(const String &raw, uint16_t minimum,
                                  uint16_t maximum, uint16_t &out) {
  if (raw.length() == 0u) return false;
  uint32_t value = 0u;
  for (size_t i = 0; i < raw.length(); ++i) {
    const char ch = raw.charAt(i);
    if (ch < '0' || ch > '9') return false;
    value = value * 10u + (uint32_t)(ch - '0');
    if (value > maximum) return false;
  }
  if (value < minimum) return false;
  out = (uint16_t)value;
  return true;
}

// POST /api/wifi/boot-window?minutes=0..240 — how long the radio may stay
// visible after the board powered on. 0 = no limit (the radio stays up
// forever). The window is measured from boot, so a new value applies from the
// moment the board came up, not from the moment it was saved.
static void httpWifiBootWindowApply() {
  if (!wifiBootWindowService()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"boot window expired\"}");
    return;
  }
  if (!server.hasArg("minutes")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing minutes\"}");
    return;
  }
  uint16_t minutes = 0;
  if (!httpDecimalU16InRange(server.arg("minutes"), 0u,
                             WIFI_BOOT_WINDOW_MAX_MINUTES_PURE, minutes)) {
    server.send(400, "application/json",
                "{\"ok\":false,\"error\":\"minutes must be 0..240\"}");
    return;
  }
  if (!wifiBootWindowPersist(minutes)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  wifiBootWindowMinutes = minutes;
  String j;
  j.reserve(160);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  wifiWriteBootWindowStatus(jw);
  jw.finish();
  server.send(200, "application/json", j);
  T2CAN_SERIAL_PRINTF("WiFi: boot window set to %u min\n", (unsigned)minutes);
}

static bool httpDecimalTenthsInRange(const String &raw, int32_t minimum,
                                     int32_t maximum, int32_t &out) {
  if (raw.length() == 0u || raw.length() > 8u) return false;
  size_t i = 0;
  int32_t sign = 1;
  if (raw.charAt(0) == '-') {
    sign = -1;
    i = 1;
  } else if (raw.charAt(0) == '+') {
    i = 1;
  }
  int32_t whole = 0;
  bool sawWhole = false;
  for (; i < raw.length(); ++i) {
    const char ch = raw.charAt(i);
    if (ch == '.') break;
    if (ch < '0' || ch > '9') return false;
    whole = whole * 10 + (int32_t)(ch - '0');
    if (whole > 1000) return false;
    sawWhole = true;
  }
  if (!sawWhole) return false;
  int32_t frac = 0;
  if (i < raw.length()) {
    // raw.charAt(i) is '.', and exactly one digit must follow it.
    if (i + 2u != raw.length()) return false;
    const char ch = raw.charAt(i + 1u);
    if (ch < '0' || ch > '9') return false;
    frac = (int32_t)(ch - '0');
  }
  const int32_t value = sign * (whole * 10 + frac);
  if (value < minimum || value > maximum) return false;
  out = value;
  return true;
}

static void httpProfileStatus() {
  server.send(200, "application/json", vehicleProfileStatusJson());
}

static String driverMonitoringControlJson() {
  String json;
  JsonWriterArduino jw(json);
  jw.boolean("enabled", driverMonitoringControlSnapshot());
  jw.boolean("supported", activeProfileDmsNagSupported());
  jw.boolean("active", r79DmsControlActive());
  jw.finish();
  return json;
}

static void httpDriverMonitoringControlConfig() {
  server.send(200, "application/json", driverMonitoringControlJson());
}

static void httpDriverMonitoringControlUpdate() {
  bool enabled;
  if (server.args() != 1 || !httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled && !activeProfileDmsNagSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"driver monitoring control unavailable for current profile\"}");
    return;
  }
  if (!driverMonitoringControlApply(enabled)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"save failed\"}");
    return;
  }
  server.send(200, "application/json", driverMonitoringControlJson());
}

static String isaSuppressionControlJson() {
  uint32_t modified, txOk, txFail;
  portENTER_CRITICAL(&isaSuppressionControlMux);
  modified = isaSuppressionModified;
  txOk = isaSuppressionTxOk;
  txFail = isaSuppressionTxFail;
  portEXIT_CRITICAL(&isaSuppressionControlMux);
  String json;
  JsonWriterArduino jw(json);
  jw.boolean("enabled", isaSuppressionControlSnapshot());
  jw.boolean("supported", activeProfileIsaSuppressionSupported());
  jw.boolean("active", isaSuppressionControlActive());
  jw.string("route", activeProfileUsesYlTopology()
      ? "PARTY_0x399" : "CHASSIS_0x399");
  jw.u32("modified", modified);
  jw.u32("txOk", txOk);
  jw.u32("txFail", txFail);
  jw.finish();
  return json;
}

static void httpIsaSuppressionControlConfig() {
  server.send(200, "application/json", isaSuppressionControlJson());
}

static void httpIsaSuppressionControlUpdate() {
  bool enabled;
  if (server.args() != 1 || !httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled && !activeProfileIsaSuppressionSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"ISA suppression unavailable for current profile\"}");
    return;
  }
  if (!isaSuppressionControlApply(enabled)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"save failed\"}");
    return;
  }
  server.send(200, "application/json", isaSuppressionControlJson());
}

static String continuousApControlJson(){
  const uint32_t now=(uint32_t)millis(),epoch=canTxEpochSnapshot();
  portENTER_CRITICAL(&continuousApMux);
  const auto cfg=continuousApConfig;const auto status=continuousApFsm.status();
  auto inputs=continuousApInputsLocked(now,epoch,false);
  // Do not hide an observed stale/invalid primary behind an unseen fallback.
  // These diagnostic-only substitutions cannot satisfy freshness if control
  // selection rejected the primary, and never affect the transmission inputs.
  if(!inputs.gear.seen&&continuousApGear118.seen)inputs.gear=continuousApGear118;
  if(inputs.topology==VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS&&!inputs.torque.seen&&continuousApTorqueS.seen)inputs.torque=continuousApTorqueS;
  // Diagnostics describe the selected method even while an old adapter releases.
  inputs.control=cfg.method==ContApMethod::StalkDouble?continuousApStalkControl:continuousApScrollControl;
  portEXIT_CRITICAL(&continuousApMux);
  const auto route=continuousApGestureRoutePure(inputs.profile,inputs.topology,cfg.method);
  const bool stalk=vehicleProfileContinuousApMethodSupported(inputs.profile,inputs.topology,1);
  const bool single=vehicleProfileContinuousApMethodSupported(inputs.profile,inputs.topology,2);
  const bool doubleClick=vehicleProfileContinuousApMethodSupported(inputs.profile,inputs.topology,3);
  String json;JsonWriterArduino jw(json);
  jw.boolean("enabled",cfg.enabled);jw.u32("method",(uint8_t)cfg.method);
  jw.boolean("effectiveEnabled",cfg.enabled&&route!=ContApRoute::None);
  jw.boolean("supported",stalk||single||doubleClick);
  jw.boolean("stalkSupported",stalk);jw.boolean("scrollSingleSupported",single);jw.boolean("scrollDoubleSupported",doubleClick);
  jw.string("supportReason",stalk||single||doubleClick?"Select a supported method that matches your vehicle's Autopilot setting.":"Unavailable for this vehicle connection. Body + Chassis is required for Continuous AP.");
  jw.string("route",route==ContApRoute::BodyA?"Body CAN A":route==ContApRoute::ChassisB?"Chassis CAN B":"Unavailable");
  jw.string("state",continuousApStateName(status.state));jw.string("blockedReason",continuousApReasonName(status.reason));
  jw.string("lastCancelReason",status.lastCancelReason==ContApReason::None?"None":continuousApReasonName(status.lastCancelReason));
  jw.string("signalReadiness",continuousApSignalReadinessPure(inputs));
  const ContApObservation observations[]={inputs.ap,inputs.turn,inputs.brake,inputs.gear,inputs.torque,inputs.control};
  const char *prefixes[]={"rxAp","rxTurn","rxBrake","rxGear","rxTorque","rxControl"};
  const uint32_t limits[]={1000,350,250,1000,250,continuousApInputFreshLimitPure(cfg.method)};
  for(unsigned n=0;n<6;++n){
    const auto &sample=observations[n];char key[32],value[48];
    snprintf(key,sizeof(key),"%sStatus",prefixes[n]);jw.string(key,continuousApRxStatusPure(sample,now,epoch,limits[n]));
    snprintf(key,sizeof(key),"%sAgeMs",prefixes[n]);jw.u32(key,sample.seen?(uint32_t)(now-sample.rxMs):UINT32_MAX);
    snprintf(key,sizeof(key),"%sValue",prefixes[n]);
    if(!sample.seen)snprintf(value,sizeof(value),"—");
    else if(n==4)snprintf(value,sizeof(value),"%.2f Nm",sample.value/100.0);
    else if(n==5)snprintf(value,sizeof(value),"%s",sample.value==0?"Idle":sample.value==1?"Moving":"Pressed");
    else snprintf(value,sizeof(value),"%ld",(long)sample.value);
    jw.string(key,value);
    snprintf(key,sizeof(key),"%sId",prefixes[n]);
    const uint16_t expected[]={0x399,0x3f5,0x145,0x118,uint16_t(inputs.topology==VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS?0x372:0x370),uint16_t(cfg.method==ContApMethod::StalkDouble?0x229:0x3c2)};
    snprintf(value,sizeof(value),"0x%03X",sample.sourceId?sample.sourceId:expected[n]);jw.string(key,value);
    snprintf(key,sizeof(key),"%sBus",prefixes[n]);
    jw.string(key,n==2?(sample.sourceRoute==ContApRoute::BodyA?"Body CAN A":sample.sourceRoute==ContApRoute::PartyA?"Party CAN A":sample.sourceRoute==ContApRoute::ChassisB?"Chassis CAN B":"CAN A / CAN B"):n==4?(inputs.topology==VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS?"Body CAN A":"Party CAN A"):n==5?(route==ContApRoute::BodyA?"Body CAN A":route==ContApRoute::ChassisB?"Chassis CAN B":"Unavailable"):"Chassis CAN B");
  }
  jw.u32("attempts",status.attempts);jw.u32("txOk",status.txOk);jw.u32("txFail",status.txFail);jw.u32("cleanupSends",status.cleanupSends);
  jw.boolean("releasePending",status.releaseOwed);jw.boolean("cleanupUnconfirmed",status.cleanupUnconfirmed);jw.finish();return json;
}
static void httpContinuousApControlConfig(){server.send(200,"application/json",continuousApControlJson());}
static void httpContinuousApControlUpdate(){
  bool enabled;unsigned enabledArgs=0,methodArgs=0;
  for(int n=0;n<server.args();++n){
    const String name=server.argName(n);
    if(name=="enabled")++enabledArgs;else if(name=="method")++methodArgs;
    else {server.send(400,"application/json","{\"ok\":false,\"error\":\"unknown argument\"}");return;}
  }
  const String method=server.arg("method");
  if(server.args()!=2||enabledArgs!=1||methodArgs!=1||!httpBoolArg("enabled",enabled)||!(method=="0"||method=="1"||method=="2"||method=="3")){
    server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid enabled or method\"}");return;
  }
  ContApConfig next{enabled,method=="1"?ContApMethod::StalkDouble:method=="2"?ContApMethod::ScrollSingle:method=="3"?ContApMethod::ScrollDouble:ContApMethod::Unset};
  if(enabled&&next.method==ContApMethod::Unset){server.send(400,"application/json","{\"ok\":false,\"error\":\"choose a method\"}");return;}
  if(enabled&&continuousApGestureRoutePure(activeVehicleProfile,activeVehicleTopology,next.method)==ContApRoute::None){server.send(409,"application/json","{\"ok\":false,\"error\":\"unsupported method\"}");return;}
  if(!continuousApControlApply(next)){server.send(503,"application/json","{\"ok\":false,\"error\":\"save failed\"}");return;}
  server.send(200,"application/json",continuousApControlJson());
}

static void httpFeatureStatus() {
  server.send(200, "application/json", v3FeaturePolicyJson());
}

// TLSSC 0x331 补发（no-reboot）诊断状态。Web 任务调用，顺带完成 NVS 落盘。
static void httpTlsscReplayStatus() {
  server.send(200, "application/json", tlsNrStatusJson());
}

static void httpProfileSelect() {
  if (vehicleProfileNvsError) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"nvs unavailable; factory reset required\"}");
    return;
  }
  if (!server.hasArg("profile")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing profile\"}");
    return;
  }
  const int profile = server.arg("profile").toInt();
  if (!vehicleProfileValid((uint8_t)profile)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid profile\"}");
    return;
  }

  uint8_t topology = (uint8_t)vehicleProfileDefaultTopology((uint8_t)profile);
  if (!vehicleProfileUsesYlTopology((uint8_t)profile)) {
    if (!server.hasArg("topology")) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing topology\"}");
      return;
    }
    topology = (uint8_t)server.arg("topology").toInt();
  } else if (server.hasArg("topology")) {
    topology = (uint8_t)server.arg("topology").toInt();
  }
  if (!vehicleProfileTopologyValid((uint8_t)profile, topology)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid topology for profile\"}");
    return;
  }

  uint8_t turn = TURN_SIGNAL_UNSET;
  if (topology != VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS) {
    turn = (uint8_t)vehicleProfileDefaultTurn((uint8_t)profile);
    if ((uint8_t)profile == VEHICLE_MODEL_3_HIGHLAND) {
      if (!server.hasArg("turn")) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"Highland Body+Chassis requires turn variant\"}");
        return;
      }
      turn = (uint8_t)server.arg("turn").toInt();
    }
  }
  if (!vehicleProfileTurnValid((uint8_t)profile, topology, turn)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid turn variant\"}");
    return;
  }

  // Runtime profile changes are boot-boundary only. Close the global TX gate
  // before persistence so no old-profile frame can race the reboot.
  if (!prepareCanForMaintenance()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"CAN stop not confirmed; retry reboot\"}");
    return;
  }
  setCanTxAdministrativeHold(true);
  if (!vehicleProfileSetupMode) invalidateCanTxStateForFullRecovery();
  if (!vehicleProfileSave((uint8_t)profile, topology, turn)) {
    setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"profile NVS write failed\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
  delay(300);
  restartT2CanSafely();
}

static void httpFeatureDoorCancel() {
  FeatureCfgSnapshot next = featureCfgRuntimeSnapshot();
  if (!activeProfileBodyControlsSupported() && !activeProfileUsesYlTopology()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"door cancel requires Body CAN\"}");
    return;
  }
  bool enabled;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  next.door = enabled;
  if (!featureCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  featureCfgRuntimeRestore(next);
  server.send(200, "application/json", v3FeaturePolicyJson());
}

static void httpFeatureApDriveProfile() {
  FeatureCfgSnapshot next = featureCfgRuntimeSnapshot();
  if (!activeProfileApDriveProfileSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"AP Pedal / Regen Profile requires a supported 0x334 route\"}");
    return;
  }

  bool changed = false;
  if (server.hasArg("enabled")) {
    bool enabled = false;
    if (!httpBoolArg("enabled", enabled)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
      return;
    }
    next.apDrive = enabled;
    changed = true;
  }

  if (server.hasArg("regen")) {
    String regen = server.arg("regen");
    regen.toUpperCase();
    uint8_t raw = 0xFF;
    if (regen == "STANDARD" || regen == "20") raw = AP_DRIVE_REGEN_STANDARD_RAW;
    else if (regen == "REDUCED" || regen == "10") raw = AP_DRIVE_REGEN_REDUCED_RAW;
    else if (regen == "MINIMAL" || regen == "1") raw = AP_DRIVE_REGEN_MINIMAL_RAW;
    if (!apDriveRegenRawSelectablePure(raw)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid regen profile\"}");
      return;
    }
    next.regen = raw;
    changed = true;
  }

  if (!changed) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing enabled or regen\"}");
    return;
  }

  // AP Drive Profile owns outgoing 0x334 only while its AP gate is open.
  // A manual PedalMap drive-session target remains armed and resumes after AP.
  if (!featureCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  featureCfgRuntimeRestore(next);
  server.send(200, "application/json", v3FeaturePolicyJson());
}

static void httpFeatureBanned() {
  const FeatureCfgSnapshot before = featureCfgRuntimeSnapshot();
  bool enabled;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled && !activeProfileBannedCarSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"banned car not supported for current profile\"}");
    return;
  }
  FeatureCfgSnapshot next = before;
  next.banned = enabled;
  setCanTxAdministrativeHold(true);
  if (!featureCfgPersistCandidate(next)) {
    setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  featureCfgRuntimeRestore(next);
  setCanTxAdministrativeHold(false);
  server.send(200, "application/json", v3FeaturePolicyJson());
}

static void httpFeaturePreheat() {
  bool enabled;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled && !activeProfilePreheatSupported()) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"preheat requires the Vehicle/Body CAN\"}");
    return;
  }
  if (!preheatMenuSetEnabled(enabled)) {
    server.send(500, "application/json",
                "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  server.send(200, "application/json", v3FeaturePolicyJson());
}

static void httpFeatureTlsscRestore() {
  FeatureCfgSnapshot next = featureCfgRuntimeSnapshot();
  bool enabled;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled && !activeProfileTlsscRestoreSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"restore not allowed for current state/profile\"}");
    return;
  }
  next.restore = enabled;
  if (!featureCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  featureCfgRuntimeRestore(next);
  server.send(200, "application/json", v3FeaturePolicyJson());
}

// 单 CAN 模式开关：CAN A（丝印 CAN_2 / XL2515）物理缺席。
//
// 开启后固件不初始化、不采集 CAN A，CAN 监督器也不再因为「CAN A 收不到帧」
// 触发冷启动硬重启 —— 那正是「CAN B 一直有活帧 + CAN A 是死脚」时每 11~15 秒
// 拆一次整个 CAN 子系统（CAN B 盲 ~163 ms）的根因。
//
// 切换会改变 CAN 任务结构（上电时是否创建 CAN A 采集任务），
// 因此必须整机重启才生效：本接口只负责落盘，调用方负责重启。
static void httpFeatureCanAAbsent() {
  bool absent;
  if (!httpBoolArg("enabled", absent)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
#if !MCP2515_PRESENT
  // 没有 MCP2515 的板型：CAN A 永远缺席，开关不可用。
  if (!absent) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"This board has no CAN A controller\"}");
    return;
  }
#endif
  if (!canAAbsentApply(absent)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  String j = v3FeaturePolicyJson();
  // 面板据此提示「需重启生效」。
  j.replace("\"ok\":true", "\"ok\":true,\"rebootRequired\":true");
  server.send(200, "application/json", j);
}

static void httpFeatureS3xy() {
  bool enabled;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  if (enabled) httpS3xyBluetoothEnable();
  else httpS3xyBluetoothDisable();
}

static bool resetFirmwareSettingsPreserveProfileAndBle() {
  // Deliberately preserve v3profile, wifiap, wifista, s3xy and s3xyreg. t2meta is internal
  // schema metadata and is also preserved so a settings reset cannot replay
  // old migrations.
  static const char *const clearNamespaces[] = {
    "nag", "summon", "lab3f8", "ulc", "alc293lab", "countrylab", "r79lab", "r79", "lanegraph",
    "researchcap", "features", "labv3fd", "preheat"
  };
  bool ok = true;
  for (const char *ns : clearNamespaces) {
    Preferences p;
    if (!p.begin(ns, false)) { ok = false; continue; }
    if (!p.clear()) ok = false;
    p.end();
  }
  return ok;
}

static bool factoryResetAllNvs() {
  const esp_err_t eraseErr = nvs_flash_erase();
  if (eraseErr != ESP_OK) return false;
  const esp_err_t initErr = nvs_flash_init();
  if (initErr != ESP_OK) return false;
  // Explicit Factory Reset is not an OTA migration, so do not show the
  // MAJOR FIRMWARE UPDATE notice on the resulting setup screen.
  return vehicleProfileWriteBootstrapMarker(false);
}

static constexpr const char *NVS_KEEP_BLE_RESET_GUARD_NAMESPACE = "t2reset";
static constexpr const char *NVS_KEEP_BLE_RESET_GUARD_KEY = "pending";

static bool resetNvsKeepBleGuardRead(bool &active) {
  active = false;
  CheckedPreferences p;
  // A missing guard is normal; a read error must block destructive recovery.
  if (!p.begin(NVS_KEEP_BLE_RESET_GUARD_NAMESPACE, true)) return false;
  active = p.getBool(NVS_KEEP_BLE_RESET_GUARD_KEY, false);
  const bool ok = p.ok();
  p.end();
  return ok;
}

static bool resetNvsKeepBleGuardWrite(bool active) {
  Preferences p;
  if (!p.begin(NVS_KEEP_BLE_RESET_GUARD_NAMESPACE, false)) return false;
  const bool ok = active
      ? p.putBool(NVS_KEEP_BLE_RESET_GUARD_KEY, true) > 0u
      : p.clear();
  p.end();
  return ok;
}

static bool resetNvsKeepBleClearApplicationNamespaces() {
  // Explicit application allowlist: S3XY settings/registry and opaque BLE
  // stack bond namespaces are intentionally absent.
  static const char *const clearNamespaces[] = {
    "v3profile", "wifiap", "nag", "summon", "lab3f8", "ulc",
    "alc293lab", "countrylab", "r79lab", "r79", "lanegraph", "researchcap", "features",
    "canDiag", "t2meta", "labv3fd", "preheat"
  };
  static_assert(
      sizeof(clearNamespaces) / sizeof(clearNamespaces[0]) ==
          NVS_KEEP_BLE_APPLICATION_NAMESPACE_COUNT_PURE,
      "keep-BLE reset allowlist count must match the failure model");
  bool ok = true;
  for (const char *ns : clearNamespaces) {
    Preferences p;
    if (!p.begin(ns, false)) { ok = false; continue; }
    if (!p.clear()) ok = false;
    p.end();
  }
  return ok;
}

static bool resetNvsKeepBleFinalize() {
  if (!resetNvsKeepBleClearApplicationNamespaces()) return false;
  if (!vehicleProfileWriteBootstrapMarker(false)) return false;
  return resetNvsKeepBleGuardWrite(false);
}

static bool resetNvsKeepBleRecoverIfNeeded() {
  bool active = false;
  if (!resetNvsKeepBleGuardRead(active)) return false;
  return !active || resetNvsKeepBleFinalize();
}

static void httpResetNvsPreserveS3xyBle() {
  if (!prepareCanForMaintenance()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"CAN stop not confirmed; retry reboot\"}");
    return;
  }

  if (!resetNvsKeepBleGuardWrite(true)) {
    server.send(500, "application/json",
                "{\"ok\":false,\"error\":\"BLE-preserving reset guard write failed; nothing was cleared\"}");
    return;
  }
  setCanTxAdministrativeHold(true);
  if (!vehicleProfileSetupMode && !vehicleProfileNvsError)
    invalidateCanTxStateForFullRecovery();
  const bool completed = resetNvsKeepBleFinalize();
  if (!completed) {
    server.send(500, "application/json",
                "{\"ok\":false,\"rebooting\":true,\"error\":\"BLE-preserving reset interrupted; boot recovery will retry without erasing BLE\"}");
  } else {
    server.send(200, "application/json",
                "{\"ok\":true,\"rebooting\":true,\"profileSetup\":true,\"blePreserved\":true}");
  }
  delay(300);
  restartT2CanSafely();
}

static void httpResetFirmwareSettings() {
  if (vehicleProfileSetupMode || vehicleProfileNvsError) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"not available in setup mode\"}");
    return;
  }
  if (!prepareCanForMaintenance()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"CAN stop not confirmed; retry reboot\"}");
    return;
  }
  setCanTxAdministrativeHold(true);
  invalidateCanTxStateForFullRecovery();
  tlsscRestoreEnabled = false;
  if (!resetFirmwareSettingsPreserveProfileAndBle()) {
    setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"settings reset failed\"}");
    return;
  }
  const FeatureConfigV37Pure defaults = featureConfigV37DefaultsPure();
  if (!featureConfigWriteSchema3Values(defaults) ||
      !featureConfigSchema3ReadBackMatches(defaults)) {
    setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"settings defaults write failed\"}");
    return;
  }
  portENTER_CRITICAL(&r79LabMux);
  r79Bit18Policy = defaults.r79Bit18Mode;
  r79FixedQuietState = {};
  portEXIT_CRITICAL(&r79LabMux);
  portENTER_CRITICAL(&blinkAMux);
  blinkANoaStabilizationSeconds = defaults.noaStabilizationSeconds;
  blinkACancelPauseSeconds = defaults.cancelPauseSeconds;
  autoBlinkerNoaSessionResetPure(autoBlinkerNoaSessionState);
  autoBlinkerCancelPauseResetPure(autoBlinkerCancelPauseState);
  portEXIT_CRITICAL(&blinkAMux);
  server.send(200, "application/json", "{\"ok\":true,\"rebooting\":true,\"profilePreserved\":true,\"blePreserved\":true}");
  delay(300);
  restartT2CanSafely();
}

static void httpFactoryReset() {
  if (!prepareCanForMaintenance()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"CAN stop not confirmed; retry reboot\"}");
    return;
  }

  setCanTxAdministrativeHold(true);
  if (!vehicleProfileSetupMode && !vehicleProfileNvsError) invalidateCanTxStateForFullRecovery();
  const bool ok = factoryResetAllNvs();
  server.send(ok ? 200 : 500, "application/json",
              ok ? "{\"ok\":true,\"rebooting\":true}"
                 : "{\"ok\":false,\"error\":\"factory reset failed; rebooting safe\"}");
  delay(300);
  restartT2CanSafely();
}

static void httpCanHardReinit() {
  if (canMaintenanceActive()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"CAN stopped for maintenance; reboot required\"}");
    return;
  }
  requestCanSubsystemRestart(CAN_SUP_HARD_MANUAL, CAN_REC_MANUAL);
  server.send(202, "application/json", "{\"ok\":true,\"action\":\"hard-can-reinit-requested\"}");
}

static void httpRebootT2Can() {
  if (!prepareCanForMaintenance()) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"CAN stop not confirmed; retry reboot\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true,\"action\":\"rebooting\"}");
  delay(250);
  restartT2CanSafely();
}

static void httpRoot() {
  captiveClientNote((uint32_t)server.client().remoteIP());
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", (const char*)INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
}

// Catch-all for the captive portal. Real routes are matched before this one.
static void httpNotFound() {
  const bool handled = captiveHandleNotFound(
      server.uri(), server.hostHeader(), server.header("User-Agent"),
      (uint32_t)server.client().remoteIP());
  if (handled) return;
  server.send(404, "text/plain", "Not found");
}
static void httpAppleTouchIcon() {
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "image/png", (const char*)APPLE_TOUCH_ICON, APPLE_TOUCH_ICON_LEN);
}
static void httpNagConfig() { server.send(200, "application/json", nagCfgToJson()); }
static void httpNagStats()  { server.send(200, "application/json", nagStatsToJson()); }

static void httpNagSetMode() {
  if (!activeProfileNagTorqueSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Torque NAG unavailable for current topology\"}");
    return;
  }
  int m = server.arg("m").toInt();
  bool enabled, ignoreApState;
  bool pauseAtZero = false;
  uint8_t method = NAG_METHOD_DEFAULT_PURE;
  uint8_t tsl9Sequence = TSL9_SEQUENCE_DEFAULT_PURE;
  uint8_t tsl9Window = TSL9_DOWNGRADE_WINDOW_DEFAULT_PURE;
  uint8_t tsl9InputMode = TSL9_INPUT_MODE_DEFAULT_PURE;
  uint8_t tsl9LegacyRoute = TSL9_LEGACY_ROUTE_DEFAULT_PURE;
  portENTER_CRITICAL(&nagCfgMux);
  enabled = nagCfg.enabled;
  ignoreApState = nagCfg.ignoreApState;
  pauseAtZero = nagCfg.pauseAtZeroSpeed;
  method = nagMethodSanitizePure(nagCfg.method);
  tsl9Sequence = tsl9SequenceSanitizePure(nagCfg.tsl9Sequence);
  tsl9Window = tsl9DowngradeWindowSanitizePure(
      nagCfg.tsl9DowngradeWindow);
  tsl9InputMode = tsl9InputModeSanitizePure(nagCfg.tsl9InputMode);
  tsl9LegacyRoute = tsl9LegacyRouteSanitizePure(nagCfg.tsl9LegacyRoute);
  portEXIT_CRITICAL(&nagCfgMux);

  NagConfig nc;
  if      (m == MODE_B) nagCfgDefaultsModeB(nc);
  else if (m == MODE_C) nagCfgDefaultsModeC(nc);
  else if (m == MODE_H) nagCfgDefaultsModeH(nc);
  else                  nagCfgDefaultsModeA(nc);
  // Pause-at-zero is a common NAG policy, not a mode waveform parameter.
  // Preserve it when switching modes. Explicit NAG reset still restores OFF.
  nc.enabled = enabled;
  nc.ignoreApState = ignoreApState;
  nc.pauseAtZeroSpeed = pauseAtZero;
  nc.method = method;
  nc.tsl9Sequence = tsl9Sequence;
  nc.tsl9DowngradeWindow = tsl9Window;
  nc.tsl9InputMode = tsl9InputMode;
  nc.tsl9LegacyRoute = tsl9LegacyRoute;
  if (!nagCfgSaveCandidate(nc)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  nagCfgCommit(nc);
  server.send(200, "application/json", nagCfgToJson());
}

static void httpNagSetHumanVariant() {
  server.send(410, "application/json", "{\"ok\":false,\"error\":\"Mode H profiles retired; Mode H uses one engine\"}");
}

static void httpNagUpdate() {
  NagConfig nc;
  portENTER_CRITICAL(&nagCfgMux); nc = nagCfg; portEXIT_CRITICAL(&nagCfgMux);
  const NagConfig previous = nc;
  bool torqueRightScrollEnabled, tsl9RightPeriodicEnabled;
  uint16_t torqueRightScrollInterval, tsl9RightPeriodicInterval;
  uint8_t torqueRightScrollPattern, torqueRightScrollTarget;
  portENTER_CRITICAL(&nagRightScrollMux);
  torqueRightScrollEnabled = nagTorqueRightScrollEnabled;
  torqueRightScrollInterval = nagTorqueRightScrollIntervalSeconds;
  torqueRightScrollPattern =
      nagRightScrollPatternSanitize(nagTorqueRightScrollPattern);
  torqueRightScrollTarget =
      nagRightScrollTargetSanitize(nagTorqueRightScrollTarget);
  tsl9RightPeriodicEnabled = nagTsl9RightPeriodicEnabled;
  tsl9RightPeriodicInterval = nagTsl9RightPeriodicIntervalSeconds;
  portEXIT_CRITICAL(&nagRightScrollMux);
  const bool previousTorqueRightScrollEnabled = torqueRightScrollEnabled;
  const uint16_t previousTorqueRightScrollInterval = torqueRightScrollInterval;
  const uint8_t previousTorqueRightScrollPattern = torqueRightScrollPattern;
  const uint8_t previousTorqueRightScrollTarget = torqueRightScrollTarget;
  const bool previousTsl9RightPeriodicEnabled = tsl9RightPeriodicEnabled;
  const uint16_t previousTsl9RightPeriodicInterval = tsl9RightPeriodicInterval;
  nagCfgApplyActiveProfilePolicy(nc, false);
  if (server.hasArg("ignoreApState") && !httpBoolArg("ignoreApState", nc.ignoreApState)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid ignoreApState\"}");
    return;
  }
  if (server.hasArg("enabled"))
    nc.enabled = (server.arg("enabled") == "1");
  if (server.hasArg("method")) {
    const String raw = server.arg("method");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"method-must-be-0-or-1\"}");
      return;
    }
    const uint8_t requested = nagMethodSanitizePure((uint8_t)raw.toInt());
    if ((requested == NAG_METHOD_TORQUE_PURE && !activeProfileNagTorqueSupported()) ||
        (requested == NAG_METHOD_TSL9_PURE && !activeProfileNagTsl9Supported())) {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"NAG method unavailable for current topology\"}");
      return;
    }
    nc.method = requested;
  }
  if (server.hasArg("tsl9Sequence")) {
    const String raw = server.arg("tsl9Sequence");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"tsl9Sequence-must-be-0-or-1\"}");
      return;
    }
    nc.tsl9Sequence = tsl9SequenceSanitizePure((uint8_t)raw.toInt());
  }
  if (server.hasArg("tsl9Window")) {
    const String raw = server.arg("tsl9Window");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"tsl9Window-must-be-0-or-1\"}");
      return;
    }
    nc.tsl9DowngradeWindow =
        tsl9DowngradeWindowSanitizePure((uint8_t)raw.toInt());
  }
  if (server.hasArg("tsl9InputMode")) {
    const String raw = server.arg("tsl9InputMode");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"tsl9InputMode-must-be-0-or-1\"}");
      return;
    }
    nc.tsl9InputMode = tsl9InputModeSanitizePure((uint8_t)raw.toInt());
  }
  if (server.hasArg("torqueRightScrollEnabled")) {
    const String raw = server.arg("torqueRightScrollEnabled");
    if (raw != "0" && raw != "1" && raw != "false" && raw != "true") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid torqueRightScrollEnabled\"}");
      return;
    }
    torqueRightScrollEnabled = httpBoolValue(raw, HttpBoolPolicy::LegacyOneTrue);
  }
  if (server.hasArg("torqueRightScrollIntervalSeconds")) {
    uint16_t value;
    if (!httpDecimalU16InRange(
            server.arg("torqueRightScrollIntervalSeconds"), 1u, 600u,
            value)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"torqueRightScrollIntervalSeconds must be 1..600\"}");
      return;
    }
    torqueRightScrollInterval = value;
  }
  if (server.hasArg("torqueRightScrollPattern")) {
    const String raw = server.arg("torqueRightScrollPattern");
    if (raw != "0" && raw != "1" && raw != "2") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"torqueRightScrollPattern must be 0, 1 or 2\"}");
      return;
    }
    torqueRightScrollPattern =
        nagRightScrollPatternSanitize((uint8_t)raw.toInt());
  }
  if (server.hasArg("torqueRightScrollTarget")) {
    const String raw = server.arg("torqueRightScrollTarget");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"torqueRightScrollTarget must be 0 (volume) or 1 (speed)\"}");
      return;
    }
    torqueRightScrollTarget =
        nagRightScrollTargetSanitize((uint8_t)raw.toInt());
  }
  if (!nagTorqueScrollTargetSupported(torqueRightScrollTarget) &&
      (server.hasArg("torqueRightScrollTarget") ||
       (server.hasArg("torqueRightScrollEnabled") && torqueRightScrollEnabled))) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Volume scroll is unavailable on this profile\"}");
    return;
  }
  if (server.hasArg("tsl9RightPeriodicEnabled")) {
    const String raw = server.arg("tsl9RightPeriodicEnabled");
    if (raw != "0" && raw != "1" && raw != "false" && raw != "true") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid tsl9RightPeriodicEnabled\"}");
      return;
    }
    tsl9RightPeriodicEnabled = httpBoolValue(raw, HttpBoolPolicy::LegacyOneTrue);
  }
  if (server.hasArg("tsl9RightPeriodicIntervalSeconds")) {
    uint16_t value;
    if (!httpDecimalU16InRange(
            server.arg("tsl9RightPeriodicIntervalSeconds"), 1u, 600u,
            value)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"tsl9RightPeriodicIntervalSeconds must be 1..600\"}");
      return;
    }
    tsl9RightPeriodicInterval = value;
  }
  if (server.hasArg("tsl9LegacyRoute")) {
    const String raw = server.arg("tsl9LegacyRoute");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"tsl9LegacyRoute-must-be-0-or-1\"}");
      return;
    }
    if (!vehicleProfileLegacyTsl9RouteSelectable(
            activeVehicleProfile, activeVehicleTopology)) {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"Legacy TSL9 route selector unavailable for current profile\"}");
      return;
    }
    nc.tsl9LegacyRoute = tsl9LegacyRouteSanitizePure(
        (uint8_t)raw.toInt());
  }
  if (server.hasArg("pauseAtZeroSpeed"))
    nc.pauseAtZeroSpeed = (server.arg("pauseAtZeroSpeed") == "1" || server.arg("pauseAtZeroSpeed") == "true");
  if (server.hasArg("modeHStopBehavior")) {
    int val = server.arg("modeHStopBehavior").toInt();
    if (val < 0 || val > 255 || !nagModeHStopBehaviorValidPure((uint8_t)val)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid Mode H stop behavior\"}");
      return;
    }
    nc.modeHStopBehavior = (uint8_t)val;
  }
  if (server.hasArg("targetId")) {
    char* endptr;
    long val = strtol(server.arg("targetId").c_str(), &endptr, 0);
    if (*endptr == '\0' && val > 0 && val <= 0x7FF)
      nc.targetId = (uint16_t)val;
  }
  if (server.hasArg("hoRatePct")) {
    int val = server.arg("hoRatePct").toInt();
    if (val >= 0 && val <= 100) nc.hoRatePct = (uint8_t)val;
  }
  if (server.hasArg("burstMs")) {
    int val = server.arg("burstMs").toInt();
    if (val >= 50 && val <= 10000) nc.burstMs = (uint16_t)val;
  }
  if (server.hasArg("pauseMs")) {
    int val = server.arg("pauseMs").toInt();
    if (val >= 0 && val <= 10000) nc.pauseMs = (uint16_t)val;
  }
  if (server.hasArg("apStateId")) {
    char* endptr;
    long val = strtol(server.arg("apStateId").c_str(), &endptr, 0);
    if (*endptr == '\0' && val > 0 && val <= 0x7FF)
      nc.apStateId = (uint16_t)val;
  }
  if (server.hasArg("steeringId")) {
    char* endptr;
    long val = strtol(server.arg("steeringId").c_str(), &endptr, 0);
    if (*endptr == '\0' && val > 0 && val <= 0x7FF)
      nc.steeringId = (uint16_t)val;
  }
  if (server.hasArg("count")) {
    uint8_t n = (uint8_t)server.arg("count").toInt();
    if (n > NAG_MAX_TORQUE_ENTRIES) n = NAG_MAX_TORQUE_ENTRIES;
    if (n < 1) n = 1;
    for (uint8_t i = 0; i < n; i++) {
      String k2 = "b2_" + String(i);
      String k3 = "b3_" + String(i);
      if (server.hasArg(k2)) {
        char* endptr;
        long val = strtol(server.arg(k2).c_str(), &endptr, 0);
        if (*endptr == '\0' && val >= 0 && val <= 255)
          nc.torqueB2[i] = (uint8_t)val;
      }
      if (server.hasArg(k3)) {
        char* endptr;
        long val = strtol(server.arg(k3).c_str(), &endptr, 0);
        if (*endptr == '\0' && val >= 0 && val <= 255)
          nc.torqueB3[i] = (uint8_t)val;
      }
    }
    nc.torqueCount = n;
  }
  nagCfgClampAll(nc);
  const bool tsl9TransportChanged =
      previous.enabled != nc.enabled ||
      nagMethodSanitizePure(previous.method) !=
          nagMethodSanitizePure(nc.method) ||
      tsl9InputModeSanitizePure(previous.tsl9InputMode) !=
          tsl9InputModeSanitizePure(nc.tsl9InputMode) ||
      tsl9LegacyRouteSanitizePure(previous.tsl9LegacyRoute) !=
          tsl9LegacyRouteSanitizePure(nc.tsl9LegacyRoute);
  const bool rightScrollChanged =
      previousTorqueRightScrollEnabled != torqueRightScrollEnabled ||
      previousTorqueRightScrollInterval != torqueRightScrollInterval ||
      previousTorqueRightScrollPattern != torqueRightScrollPattern ||
      previousTorqueRightScrollTarget != torqueRightScrollTarget ||
      previousTsl9RightPeriodicEnabled != tsl9RightPeriodicEnabled ||
      previousTsl9RightPeriodicInterval != tsl9RightPeriodicInterval ||
      nagMethodSanitizePure(previous.method) != nagMethodSanitizePure(nc.method) ||
      tsl9InputModeSanitizePure(previous.tsl9InputMode) !=
          tsl9InputModeSanitizePure(nc.tsl9InputMode);
  const bool inputTransportChanged =
      tsl9TransportChanged || rightScrollChanged;
  if (inputTransportChanged && !tsl9InputQuiesceForConfig()) {
    server.send(503, "application/json",
                "{\"ok\":false,\"error\":\"TSL9 input cleanup pending; retry after a fresh MUX1 frame\"}");
    return;
  }
  if (inputTransportChanged) setCanTxAdministrativeHold(true);
  const NagScrollStoredSnapshot nextScroll = {torqueRightScrollEnabled,
      torqueRightScrollInterval, torqueRightScrollPattern,
      tsl9RightPeriodicEnabled, tsl9RightPeriodicInterval};
  if (!nagCfgSaveCandidateWithScroll(nc, nextScroll)) {
    if (inputTransportChanged) setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  if (torqueRightScrollTarget != previousTorqueRightScrollTarget) {
    // The knob choice lives in its own key, outside the versioned blob.
    if (!nagRightScrollTargetPersist(torqueRightScrollTarget)) {
      if (inputTransportChanged) setCanTxAdministrativeHold(false);
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Scroll target could not be saved\"}"); return;
    }
  }
  if (torqueRightScrollPattern != previousTorqueRightScrollPattern) {
    // The owner picked a waveform in the panel. From now on the stored choice
    // wins and the DOWN-UP default stops forcing itself on every boot.
    if (!nagRightScrollOwnerChoicePersist()) {
      if (inputTransportChanged) setCanTxAdministrativeHold(false);
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Scroll waveform could not be saved\"}"); return;
    }
  }
  portENTER_CRITICAL(&nagRightScrollMux);
  nagTorqueRightScrollTarget = torqueRightScrollTarget;
  portEXIT_CRITICAL(&nagRightScrollMux);
  nagScrollRuntimeRestore(nextScroll);
  if (tsl9TransportChanged) nagTsl9RuntimeReset();
  nagCfgCommit(nc);
  if (previous.ignoreApState != nc.ignoreApState) {
    nagExactEchoReset();
    nagHumanRuntimeReset(false);
  }
  if (inputTransportChanged) {
    tsl9InputHardResetAfterQuiesce(false);
    setCanTxAdministrativeHold(false);
  }
  server.send(200, "application/json", nagCfgToJson());
}

static void httpNagReset() {
  if (!tsl9InputQuiesceForConfig()) {
    server.send(503, "application/json",
                "{\"ok\":false,\"error\":\"TSL9 input cleanup pending; retry after a fresh MUX1 frame\"}");
    return;
  }
  setCanTxAdministrativeHold(true);
  NagConfig nc;
  nagCfgDefaultsModeH(nc);
  nagCfgApplyActiveProfilePolicy(nc, true);
  const NagScrollStoredSnapshot defaultScroll = {false,
      AP_RIGHT_SCROLL_DEFAULT_INTERVAL_S_PURE, NAG_RIGHT_SCROLL_PATTERN_DEFAULT,
      false, AP_RIGHT_SCROLL_DEFAULT_INTERVAL_S_PURE};
  if (!nagCfgPersistSnapshot(nc, modeHDefaultConfigPure(),
          nagModeHDefaultVariantPure(), defaultScroll)) {
    setCanTxAdministrativeHold(false);
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  nagHumanRuntimeLoadDefaults();
  nagScrollRuntimeRestore(defaultScroll);
  nagCfgCommit(nc);
  nagRxFrames = nagEchoCount = mcpTxOk = mcpTxFail = 0;
  portENTER_CRITICAL(&nagDiagMux);
  nagTxOk=nagTxFail=0; nagSkipDisabled=nagSkipBootDelay=nagSkipWarmup=nagSkipSelfFrame=0;
  nagSkipHandsOn=nagSkipApInvalid=nagSkipApInactive=nagSkipDecision=nagSkipStopped=nagSkipSpeedStale=0; nagSkipApAborting=nagSkipDriverTorque=nagStopCarrierTxOk=0;
  nagBlockMutex=nagBlockMcpNotReady=nagBlockEpoch=nagBlockFreshMask=nagBlockInvalidMsg=nagSendError=0;
  nagLastTxOkMs=nagMaxTxGapMs=nagSessionTxOk=0; nagSessionStartMs=0;
  nagLastSkipReason=NAG_SKIP_NONE; nagLastSkipMs=0; nagLastTxBlockReason=MCP_TX_OK; nagLastTxBlockMs=0;
  portEXIT_CRITICAL(&nagDiagMux);
  portENTER_CRITICAL(&nagExactEchoMux);
  nagExactEchoLastTxValid=false; nagExactEchoLastTxMs=0; memset(nagExactEchoLastTxRaw,0,sizeof(nagExactEchoLastTxRaw));
  portEXIT_CRITICAL(&nagExactEchoMux);
  portENTER_CRITICAL(&nagTsl9Mux);
  nagTsl9State = {};
  nagTsl9Rx = nagTsl9Modified = nagTsl9HandsOnModified =
      nagTsl9TxOk = nagTsl9TxFail = 0;
  portEXIT_CRITICAL(&nagTsl9Mux);
  portENTER_CRITICAL(&nagRightScrollMux);
  nagTorqueRightScrollEnabled = false;
  nagTorqueRightScrollIntervalSeconds =
      AP_RIGHT_SCROLL_DEFAULT_INTERVAL_S_PURE;
  nagTorqueRightScrollPattern = NAG_RIGHT_SCROLL_PATTERN_DEFAULT;
  nagTsl9RightPeriodicEnabled = false;
  nagTsl9RightPeriodicIntervalSeconds =
      AP_RIGHT_SCROLL_DEFAULT_INTERVAL_S_PURE;
  portEXIT_CRITICAL(&nagRightScrollMux);
  tsl9InputHardResetAfterQuiesce(true);
  setCanTxAdministrativeHold(false);
  server.send(200, "application/json", nagCfgToJson());
}

static void httpSummonStats()  { server.send(200, "application/json", summonStatsToJson()); }
static void httpSummonTlsscEnable() {
    if (!setTlsscEnabled(true, true)) {
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
    }
    server.send(200, "application/json", summonStatsToJson());
}
static void httpSummonTlsscDisable() {
    if (!setTlsscEnabled(false, true)) {
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
    }
    server.send(200, "application/json", summonStatsToJson());
}
static void httpSummonTlsscHighwayGate() {
  SummonCfgSnapshot next = summonCfgRuntimeSnapshot();
    if (!server.hasArg("enabled")) {
      server.send(400, "text/plain", "missing enabled");
      return;
    }
    const String arg = server.arg("enabled");
    if (arg != "0" && arg != "1") {
      server.send(400, "text/plain", "invalid enabled");
      return;
    }
    const bool enabled = (arg == "1");
  next.highway = enabled;
    if (!summonCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  summonCfgRuntimeRestore(next);
    server.send(200, "application/json", summonStatsToJson());
}

static void httpSummonTlsscNoaBlock() {
  SummonCfgSnapshot next = summonCfgRuntimeSnapshot();
    bool enabled;
    if (!httpBoolArg("enabled", enabled)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
      return;
    }
  next.noa = enabled;
    if (!summonCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  summonCfgRuntimeRestore(next);
  portENTER_CRITICAL(&stateMux);
  if (enabled && gateNOAActive && tlsscInjectedActive) tlsscClearPending = true;
  portEXIT_CRITICAL(&stateMux);
    server.send(200, "application/json", summonStatsToJson());
}

static void httpDasTelemetryStats() {
  server.send(200, "application/json", dasTelemetryStatsToJson());
}


static bool httpRequireLab() {
  return true; // Compatibility wrapper; the LAB master gate has been retired.
}


static String driverWindowLabStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  const DriverWindowArmResultPure availability = driverWindowLabAvailability(now);
  bool pending, stockValid, lastTxValid;
  uint8_t framesSent, lastArm, lastConsume, lastState;
  uint32_t stockMs, lastTxMs, requests, completed, txOk, txFail, blocked;
  uint8_t stockRaw[8], lastTxRaw[8];
  portENTER_CRITICAL(&driverWindowLabMux);
  pending = driverWindowLabState.pending;
  framesSent = driverWindowLabState.framesSent;
  stockValid = driverWindowLabStockValid;
  stockMs = driverWindowLabStockMs;
  memcpy(stockRaw, driverWindowLabStockRaw, sizeof(stockRaw));
  lastTxValid = driverWindowLabLastTxValid;
  lastTxMs = driverWindowLabLastTxMs;
  memcpy(lastTxRaw, driverWindowLabLastTxRaw, sizeof(lastTxRaw));
  requests = driverWindowLabRequests;
  completed = driverWindowLabCompleted;
  txOk = driverWindowLabTxOk;
  txFail = driverWindowLabTxFail;
  blocked = driverWindowLabBlocked;
  lastArm = driverWindowLabLastArmResult;
  lastConsume = driverWindowLabLastConsumeReason;
  lastState = driverWindowLabLastResult;
  portEXIT_CRITICAL(&driverWindowLabMux);

  const char *lastResult = "IDLE";
  if (pending || lastState == DRIVER_WINDOW_RESULT_ARMED) lastResult = "PENDING";
  else if (lastState == DRIVER_WINDOW_RESULT_COMPLETED) lastResult = "COMPLETED";
  else if (lastState == DRIVER_WINDOW_RESULT_CANCELED) lastResult = "CANCELED";
  else if (lastState == DRIVER_WINDOW_RESULT_BLOCKED)
    lastResult = driverWindowLabConsumeReasonName(lastConsume);
  else if (lastState == DRIVER_WINDOW_RESULT_REJECTED)
    lastResult = driverWindowLabArmResultName(lastArm);
  String j;
  j.reserve(512);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("supported", driverWindowLabProfileSupported());
  jw.boolean("available", availability == DRIVER_WINDOW_ARM_OK);
  jw.boolean("pending", pending);
  jw.u32("framesSent", framesSent);
  jw.u32("stockAgeMs", stockValid ? (uint32_t)(now - stockMs) : 999999u);
  jw.u32("lastTxAgeMs", lastTxValid ? (uint32_t)(now - lastTxMs) : 999999u);
  jw.u32("requests", requests);
  jw.u32("completed", completed);
  jw.u32("txOk", txOk);
  jw.u32("txFail", txFail);
  jw.u32("blocked", blocked);
  jw.string("availability", driverWindowLabArmResultName(availability));
  jw.string("lastResult", lastResult);
  jw.string("stockRaw", lab3f8RawHex(stockRaw, stockValid ? 8u : 0u));
  jw.string("lastTxRaw", lab3f8RawHex(lastTxRaw, lastTxValid ? 8u : 0u));
  jw.finish();
  return j;
}

static void httpDriverWindowLabStats() {
  if (!httpRequireLab()) return;
  server.send(200, "application/json", driverWindowLabStatsToJson());
}

static void httpDriverWindowLabOpen() {
  if (!httpRequireLab()) return;
  const DriverWindowArmResultPure result = driverWindowLabRequestOpen();
  server.send(result == DRIVER_WINDOW_ARM_OK ? 202 : 409,
              "application/json", driverWindowLabStatsToJson());
}

// Physical BODY route: Standard BODY+CHASSIS = A, YL/SX VH = B.
static uint8_t serviceModeBodyBus() {
  if (!vehicleProfileTopologyValid(activeVehicleProfile, activeVehicleTopology)) return 0u;
  if (activeProfileUsesYlTopology()) return 2u;
  return activeCanAIsBody() ? 1u : 0u;
}
static bool serviceModeValidateRoute(uint8_t bus) {
  return labMenuEnabled && bus != 0u && serviceModeBodyBus() == bus;
}
static bool serviceModeValidateCanA(struct can_frame *, void *context) {
  return serviceModeValidateRoute(*static_cast<uint8_t *>(context));
}
static bool serviceModeValidateCanB(twai_message_t *, void *context) {
  return serviceModeValidateRoute(*static_cast<uint8_t *>(context));
}
static void httpServiceModeStats() {
  const uint8_t bus = serviceModeBodyBus();
  String json;
  JsonWriterArduino jw(json);
  jw.boolean("ok", true);
  jw.boolean("supported", bus != 0u);
  jw.boolean("available", labMenuEnabled && bus != 0u &&
      !canTxAdministrativeHold && (bus == 1u ? mcpReady : twaiReady));
  jw.string("bus", bus == 1u ? "CAN A" : bus == 2u ? "CAN B" : "Unavailable");
  jw.finish();
  server.send(200, "application/json", json);
}
static void httpServiceModeSend() {
  if (!httpRequireLab()) return;
  bool enabled = false;
  if (!httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"error\":\"Invalid enabled value\"}");
    return;
  }
  uint8_t bus = serviceModeBodyBus();
  if (bus == 0u) {
    server.send(409, "application/json", "{\"error\":\"BODY bus unavailable for this topology\"}");
    return;
  }
  const uint32_t epoch = canTxEpochSnapshot();
  bool sent = false;
  if (bus == 1u) {
    struct can_frame frame = {};
    frame.can_id = 0x339u;
    frame.can_dlc = 8u;
    frame.data[5] = enabled ? 0x80u : 0x00u;
    MCP2515::ERROR err = MCP2515::ERROR_FAIL;
    sent = canTxMcpSendValidated(&frame, epoch, serviceModeValidateCanA, &bus, err) &&
        err == MCP2515::ERROR_OK;
  } else {
    twai_message_t frame = {};
    frame.identifier = 0x339u;
    frame.data_length_code = 8u;
    frame.data[5] = enabled ? 0x80u : 0x00u;
    sent = canTxTwaiTransmitValidated(&frame, epoch, CAN_TX_FRESH_BOTH,
        serviceModeValidateCanB, &bus) == ESP_OK;
  }
  if (!sent) {
    server.send(503, "application/json", "{\"error\":\"CAN send blocked or failed\"}");
    return;
  }
  String json;
  JsonWriterArduino jw(json);
  jw.boolean("ok", true);
  jw.string("bus", bus == 1u ? "CAN A" : "CAN B");
  jw.finish();
  server.send(200, "application/json", json);
}

// ===========================================================================
// Battery preheat (Actions tab).
//
// The field names below are the contract the tab reads; see
// docs/actions_tab/README.md. Adding fields is safe,
// renaming any of them breaks the tab silently.
// ===========================================================================
static String preheatStatsToJson() {
  PreheatRuntimeSnapshot s = {};
  preheatRuntimeSnapshot((uint32_t)millis(), s);

  String j;
  j.reserve(1400);
  JsonWriterArduino jw(j);
  jw.boolean("ok", true);
  jw.boolean("supported", s.supported);
  jw.boolean("enabled", s.enabled);
  // Auto-off target, in tenths of a degree Celsius rendered with one decimal.
  // The tab posts it back as targetC, and reads targetReached from the same
  // predicate the engine switches itself off with - the pack average reaching
  // the target - so the two cannot disagree.
  jw.fixed("targetC", (int32_t)s.targetCx10, 1);
  jw.boolean("targetReached", s.targetReached);
  // The payload is a fixed constant, so there is no mode to report: the tab reads
  // lastTxRaw to see what actually went out.
  jw.boolean("active", s.active);
  // The live gate, not the history: lastSkipReason still reads BOOT_DELAY
  // minutes after boot, so a tab that used it could not tell a stalled engine
  // from a transmitting one. blocked is true exactly when the engine is armed
  // and a gate is holding it back - the state the strip must never paint as
  // "Heating" - and blockedReason names that gate. evalAgeMs grows only when the
  // CAN service stage itself stops running, which the skip counters cannot show
  // because they freeze along with it.
  jw.boolean("blocked", s.blocked);
  jw.string("blockedReason", preheatSkipReasonName(s.evalReason));
  jw.u32("evalAgeMs", s.evalAgeMs);
  // The spec declares this field but never defines its threshold, and the car's
  // own gate (0x212 bit 5) never rises on this firmware - all 268 captured
  // frames were byte-identical while the pack heated at 8 kW. Reporting false
  // keeps row 1 on the real state instead of guessing "Battery warm"; the pack
  // temperature itself is row 2 and the heating state is row 5.
  jw.boolean("batteryWarm", false);
  jw.u32("txOk", s.txOk);
  jw.u32("txFail", s.txFail);
  jw.u32("lastReason", s.lastReason);
  jw.boolean("sourceSeen", s.sourceSeen);
  jw.u32("skipNoSource", s.sourceSkipped);
  // Witness fields, for a field report that has no CAN log. tripId is the ID the
  // car's own trip planning was seen on - "0x082", "0x347" on HW4, or "unknown"
  // until the car has sent one (blockedReason NO_TRIP_ID). srcRaw is the last frame
  // the car itself sent on it, lastTxRaw the frame this engine sent - a constant
  // per ID, "AB 50 C8 13 FF 03 8E 14" on 0x082 and "AF 24 9D 1D FF 03 F2 07" on
  // 0x347, every 100 ms - so the src* booleans describe the car's own claim rather
  // than a decision this feature made on it.
  jw.string("tripId", preheatTripIdName(s.tripId));
  jw.string("srcRaw", s.sourceSeen ? lab3f8RawHex(s.srcRaw, PREHEAT_DLC) : String());
  jw.u32("srcAgeMs", s.sourceAgeMs);
  jw.boolean("srcEnergiesValid", s.srcEnergiesValid);
  jw.boolean("srcRouteBits", s.srcRouteBits);
  jw.boolean("energyCacheValid", s.energyCacheValid);
  jw.string("lastTxRaw", s.lastTxValid ? lab3f8RawHex(s.lastTxRaw, PREHEAT_DLC) : String());
  jw.boolean("packSeen", s.packSeen);
  jw.fixed("packTempMinC", s.packTempMinCx10, 1);
  jw.fixed("packTempMaxC", s.packTempMaxCx10, 1);
  // The car's own average, BMS_thermistorTAvg (0x332 mux 0). It is the number the
  // auto-off compares AND the one the PACK TEMP cell prints, and the cell
  // alternates it with the range above. It is read from the car rather than
  // computed from min/max: across 180 mux-0 frames of the eight captures the
  // derived pair disagrees with what the car sends in 111 of them, by up to
  // 0.5 C. The tab does no arithmetic on sensor readings, so it could not be
  // derived in the browser anyway.
  jw.fixed("packTempAvgC", s.packAvgCx10, 1);
  jw.boolean("bmsSeen", s.bmsSeen);
  jw.boolean("bmsPreconditionAllowed", s.bmsAllowed);
  jw.boolean("bmsHeatingWorthwhile", s.bmsWorthwhile);
  jw.boolean("bmsKeepWarmRequest", s.bmsKeepWarm);
  // 0x252 BMS_maxStationaryHeatPower: what the BMS will ALLOW the pack to be
  // heated with, not what is flowing. It is a raw telemetry row now rather than
  // the HEAT POWER cell, because the two are not the same number: a PASSIVE log
  // read 0.00 kW here in all 1213 of its frames while the drive units held 3.60 kW
  // each for 34 seconds, and a research capture read 5.00 kW in the
  // home-route segment where nothing was heating at all. The value is served as
  // ptHeatLimitKw with the age of the frame it came from.
  jw.boolean("coolantSeen", s.coolantSeen);
  jw.fixed("coolantFlowLpm", (int32_t)s.coolantLpmX10, 1);
  jw.boolean("heatingSeen", s.heatingSeen);
  // Stator heating, from the drive units' own 10 Hz power frames (0x2E5 front,
  // 0x266 rear) - the only kW reading of pack heating that decodes on this bus.
  // The strip prints the two sides as a pair and the HEAT POWER cell as their
  // sum; statorHeatKw is that sum, computed here so the tab does no arithmetic on
  // sensor readings.
  jw.boolean("statorFrontSeen", s.statorFrontSeen);
  jw.u32("statorFrontAgeMs", s.statorFrontAgeMs);
  jw.fixed("statorHeatFrontKw", (int32_t)s.statorFrontKwx100, 2);
  jw.boolean("statorRearSeen", s.statorRearSeen);
  jw.u32("statorRearAgeMs", s.statorRearAgeMs);
  jw.fixed("statorHeatRearKw", (int32_t)s.statorRearKwx100, 2);
  jw.fixed("statorHeatKw",
           (int32_t)(s.statorFrontKwx100 + s.statorRearKwx100), 2);
  jw.boolean("heatingActive", s.heatingActive);
  // Why the engine last switched itself off. The payload is a constant, so a
  // stator stall is the one failure a field report cannot see in lastTxRaw: the
  // frame looks correct on the way out and nothing heats. autoOffReason reads
  // "STATOR_STALL" for exactly that case. This is the ONLY surface of it: the tab
  // shows the reason in the status chip and paints nothing else -
  // no red row and no count of the silence - so a stall is read here.
  jw.string("autoOffReason", preheatAutoOffReasonName(s.autoOffReason));
  // Per-signal telemetry, each value next to the age of the frame it came from.
  // The seven signals live in four different IDs, so a single freshness figure
  // for the card would hide a stale row behind a fresh one.
  jw.boolean("ptAvgSeen", s.avgSeen);
  jw.u32("ptAvgAgeMs", s.avgAgeMs);
  jw.fixed("ptPackAvgC", (int32_t)s.packAvgCx10, 1);
  jw.boolean("ptMaxPackSeen", s.maxPackSeen);
  jw.u32("ptMaxPackAgeMs", s.maxPackAgeMs);
  jw.fixed("ptMaxPackC", (int32_t)s.maxPackCx10, 1);
  jw.boolean("ptFlowReqSeen", s.flowReqSeen);
  jw.u32("ptFlowReqAgeMs", s.flowReqAgeMs);
  jw.fixed("ptFlowReqLpm", (int32_t)s.flowReqLpmX4 * 25, 2);
  jw.boolean("ptCellTargetSeen", s.cellTargetSeen);
  jw.u32("ptCellTargetAgeMs", s.cellTargetAgeMs);
  jw.fixed("ptCellTargetC", (int32_t)s.cellTargetCx4 * 25, 2);
  jw.boolean("ptHpPowerSeen", s.hpPowerSeen);
  jw.u32("ptHpPowerAgeMs", s.hpPowerAgeMs);
  jw.u32("ptHpPowerW", s.hpPowerW);
  jw.boolean("ptPumpSeen", s.pumpSeen);
  jw.u32("ptPumpAgeMs", s.pumpAgeMs);
  jw.u32("ptPumpRpm", s.pumpRpm);
  // 0x321 byte3 VCFRONT_tempAmbient: the car's own outside-air reading. A witness
  // for the strip's AMBIENT cell, measured constant per session in the captures
  // (8.5 C in the reference capture, 11.5 C in a PASSIVE capture).
  jw.boolean("ptAmbientSeen", s.ambientSeen);
  jw.u32("ptAmbientAgeMs", s.ambientAgeMs);
  jw.fixed("ptAmbientC", (int32_t)s.ambientCx10, 1);
  // 0x252 BMS_maxStationaryHeatPower: a permission from the BMS, not a flow.
  jw.boolean("ptHeatLimitSeen", s.heatSeen);
  jw.u32("ptHeatLimitAgeMs", s.heatAgeMs);
  jw.fixed("ptHeatLimitKw", (int32_t)s.heatKwx100, 2);
  // Diagnostics past the contract, for the read-only support card.
  jw.u32("echoCount", s.echoCount);
  jw.u32("latUs", s.latUs);
  jw.u32("lastTxAgeMs", s.lastTxAgeMs);
  jw.u32("maxTxGapMs", s.maxTxGapMs);
  jw.u32("autoOffCount", s.autoOffCount);
  jw.string("lastSkipReason", preheatSkipReasonName(s.lastSkipReason));
  jw.u32("skipDisabled", preheatRuntimeSkipCount(PREHEAT_SKIP_DISABLED));
  jw.u32("skipUnsupported", preheatRuntimeSkipCount(PREHEAT_SKIP_UNSUPPORTED));
  jw.u32("skipBootDelay", preheatRuntimeSkipCount(PREHEAT_SKIP_BOOT_DELAY));
  jw.u32("skipWarmup", preheatRuntimeSkipCount(PREHEAT_SKIP_WARMUP));
  jw.u32("skipBusSilent", preheatRuntimeSkipCount(PREHEAT_SKIP_BUS_SILENT));
  jw.u32("skipNoTripId", preheatRuntimeSkipCount(PREHEAT_SKIP_NO_TRIP_ID));
  // Immediate reassertion, counted per armed session. carConflict is how many of
  // the car's own trip frames disagreed with ours, replyTx how many of them we
  // answered, replyLat* how long that took from the car's frame. heatDrops counts
  // hot->cold edges of the heat witness while transmitting, heatDropsNearCar those
  // within 3 s of a disagreeing car frame - the field verdict on this revision.
  jw.u32("carConflict", s.carConflict);
  jw.u32("replyTx", s.replyTx);
  jw.u32("replyFail", s.replyFail);
  jw.u32("replyLatLastMs", s.replyLatLastMs);
  jw.u32("replyLatMaxMs", s.replyLatMaxMs);
  jw.u32("heatDrops", s.heatDrops);
  jw.u32("heatDropsNearCar", s.heatDropsNearCar);
  // Thermal schematic: the tab's own drawing of the service "Thermal" screen. Each
  // value carries the age of its source frame (UINT32_MAX = never seen); the tab
  // prints a dash for anything older than its window (5 s for the 10 Hz frames,
  // 15 s for the slow ones). C and LPM are x10 fixed point.
  jw.u32("thVitalsAgeMs", s.thVitalsAgeMs);
  jw.u32("thPumpBatRpm", s.thPumpBatRpm);
  jw.u32("thPumpPtRpm", s.thPumpPtRpm);
  jw.u32("thFanRpm", s.thFanRpm);
  // Coolant valve, 0x201 index 1: where it is (0 SERIES, 1 PARALLEL, 2 BLEND,
  // 3 AMBIENT_SOURCE) and what the heat pump asks (2 SERIES_BYPASS, 4 AMBIENT...);
  // thHeatPump from 0x3A1 says Octovalve (true) or the legacy 4-way valve.
  jw.u32("thModeAgeMs", s.thModeAgeMs);
  jw.u32("thValveMode", s.thValveMode);
  jw.u32("thHpReq", s.thHpReq);
  jw.u32("thSysAgeMs", s.thSysAgeMs);
  jw.boolean("thHeatPump", s.thHeatPump);
  jw.u32("thInletsAgeMs", s.thInletsAgeMs);
  jw.fixed("thBatInletC", s.thBatInletCx10, 1);
  jw.fixed("thPtInletC", s.thPtInletCx10, 1);
  jw.u32("thFlowsAgeMs", s.thFlowsAgeMs);
  jw.fixed("thFlowBatLpm", (int32_t)s.thFlowBatLpmX10, 1);
  jw.fixed("thFlowPtLpm", (int32_t)s.thFlowPtLpmX10, 1);
  jw.u32("thPcsAgeMs", s.thPcsAgeMs);
  jw.fixed("thDcdcC", s.thDcdcCx10, 1);
  jw.fixed("thChargerC", s.thChargerCx10, 1);
  jw.u32("thInvFrontAgeMs", s.thInvFrontAgeMs);
  jw.i32("thInvFrontC", s.thInvFrontC);
  jw.u32("thInvRearAgeMs", s.thInvRearAgeMs);
  jw.i32("thInvRearC", s.thInvRearC);
  jw.u32("thApAgeMs", s.thApAgeMs);
  jw.i32("thApC", s.thApC);
  jw.u32("thInfoAgeMs", s.thInfoAgeMs);
  jw.i32("thInfoC", s.thInfoC);
  // True once more answers went out in a second than the car could ever ask for:
  // a loop, and the engine then runs on the 10 Hz frame alone for the session.
  jw.boolean("replyBreaker", s.replyBreaker);
  jw.finish();
  return j;
}

static void httpPreheatStats() {
  server.send(200, "application/json", preheatStatsToJson());
}

// Accepts enabled, targetC, or both. The two are applied in that order's
// reverse on purpose: a request that raises the target and enables in one call
// must not be undone by the auto-shutoff acting on the old target.
static void httpPreheatSet() {
  const bool hasEnabled = server.hasArg("enabled");
  const bool hasTarget = server.hasArg("targetC");
  if (!hasEnabled && !hasTarget) {
    server.send(400, "application/json",
                "{\"ok\":false,\"error\":\"enabled or targetC is required\"}");
    return;
  }
  bool enabled = false;
  if (hasEnabled && !httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}");
    return;
  }
  int32_t targetCx10 = 0;
  if (hasTarget &&
      !httpDecimalTenthsInRange(server.arg("targetC"), PREHEAT_TARGET_MIN_CX10,
                                PREHEAT_TARGET_MAX_CX10, targetCx10)) {
    server.send(400, "application/json",
                "{\"ok\":false,\"error\":\"targetC must be 20.0..50.0\"}");
    return;
  }
  // Turning the engine off is always allowed, so an unsupported profile can
  // still be returned to a safe state.
  if (((hasEnabled && enabled) || hasTarget) &&
      !activeProfilePreheatSupported()) {
    server.send(409, "application/json",
                "{\"ok\":false,\"error\":\"preheat requires the Vehicle/Body CAN\"}");
    return;
  }
  if (hasTarget && !preheatSetTargetCx10(targetCx10)) {
    server.send(500, "application/json",
                "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  if (hasEnabled && !preheatSetEnabled(enabled)) {
    server.send(500, "application/json",
                "{\"ok\":false,\"error\":\"Settings could not be saved\"}");
    return;
  }
  server.send(200, "application/json", preheatStatsToJson());
}

static String fsdLabStatsToJson() {
  FsdLabSignal signals[2];
  portENTER_CRITICAL(&fsdLabMux);
  signals[0] = fsdLabSignals[0];
  signals[1] = fsdLabSignals[1];
  const bool pauseOnAp = fsdLabPauseOnAp;
  portEXIT_CRITICAL(&fsdLabMux);
  const uint32_t now = (uint32_t)millis();
  String json;
  JsonWriterArduino jw(json);
  jw.boolean("ok", true);
  jw.boolean("supported", fsdLabSupported());
  jw.boolean("labEnabled", labMenuEnabled);
  jw.boolean("pauseOnAp", pauseOnAp);
  jw.boolean("apBlocked", fsdLabApBlocked());
  jw.boolean("enableEcho", signals[0].enabled);
  jw.u32("enableValue", signals[0].value);
  jw.i32("enableOriginal", signals[0].stockValid ? signals[0].stock : -1);
  jw.u32("enableAgeMs", signals[0].stockValid ? (uint32_t)(now - signals[0].stockMs) : 999999u);
  jw.u32("enableRx", signals[0].rx);
  jw.u32("enableTxOk", signals[0].txOk);
  jw.u32("enableTxFail", signals[0].txFail);
  jw.boolean("profileEcho", signals[1].enabled);
  jw.u32("profileValue", signals[1].value);
  jw.i32("profileOriginal", signals[1].stockValid ? signals[1].stock : -1);
  jw.u32("profileAgeMs", signals[1].stockValid ? (uint32_t)(now - signals[1].stockMs) : 999999u);
  jw.u32("profileRx", signals[1].rx);
  jw.u32("profileTxOk", signals[1].txOk);
  jw.u32("profileTxFail", signals[1].txFail);
  jw.finish();
  return json;
}
static void httpFsdLabStats() {
  server.send(200, "application/json", fsdLabStatsToJson());
}
static void httpFsdLabUpdate() {
  const String field = server.arg("field");
  const String value = server.arg("value");
  bool enabled = false;
  if ((field != "enable" && field != "profile" && field != "pauseOnAp") ||
      !httpBoolArg("enabled", enabled) ||
      (value != "0" && value != "1" && !(field == "profile" && value == "2"))) {
    server.send(400, "application/json", "{\"error\":\"Invalid FSD field, enabled or value\"}");
    return;
  }
  if (!fsdLabSupported() || (enabled && !labMenuEnabled)) {
    server.send(409, "application/json", "{\"error\":\"Requires LAB and Chassis CAN B; unavailable on Model S/X\"}");
    return;
  }
  if (!(field == "pauseOnAp" ? fsdLabSetPauseOnAp(enabled) :
        fsdLabApply(field == "enable" ? 0u : 1u, enabled, (uint8_t)value.toInt()))) {
    server.send(503, "application/json", "{\"error\":\"FSD update unavailable\"}");
    return;
  }
  server.send(200, "application/json", fsdLabStatsToJson());
}

static void writeNagHumanV1ConfigJson(JsonWriterArduino &jw,
                                      const ModeHBaseConfigPure &config) {
  jw.raw("tuningEditable", "true");
  jw.fixed("peakMinNm", (int32_t)config.peakMinRaw, 2u);
  jw.fixed("peakMaxNm", (int32_t)config.peakMaxRaw, 2u);
  jw.u32("waitMinMs", (uint32_t)config.waitMinMs);
  jw.u32("waitMaxMs", (uint32_t)config.waitMaxMs);
  jw.u32("refractoryMinMs", (uint32_t)config.refractoryMinMs);
  jw.u32("refractoryMaxMs", (uint32_t)config.refractoryMaxMs);
}

static void writeNagHumanV1StateJson(JsonWriterArduino &jw,
                                     const ModeHBaseStatePure &state,
                                     uint16_t outputRaw,
                                     uint8_t stopBehavior) {
  jw.string("phase", modeHBasePhaseNamePure(state.phase));
  jw.string("motion", modeHBaseMotionNamePure(state.motion));
  jw.string("eventType", modeHBaseEventTypeNamePure(state.event.type));
  jw.fixed("activeEventPeakNm", (int32_t)state.event.peakRaw, 2u);
  jw.u32("eventCount", (uint32_t)state.eventCount);
  jw.fixed("outputNm", (int32_t)outputRaw - 2050, 2u);
  jw.boolean("carrier", state.carrier);
  jw.boolean("stopCarrierActive",
             state.phase == MH_PAUSED_STOPPED &&
                 stopBehavior == H_STOP_STOCK_CARRIER);
}

static String nagHumanProfileStatsToJson() {
  const uint8_t variant = nagHumanVariantSnapshot();
  uint8_t stopBehavior = nagModeHDefaultStopBehaviorPure();
  uint32_t stopCarrierTxOk = 0;
  portENTER_CRITICAL(&nagCfgMux);
  stopBehavior = nagModeHStopBehaviorValidPure(nagCfg.modeHStopBehavior)
      ? nagCfg.modeHStopBehavior : nagModeHDefaultStopBehaviorPure();
  portEXIT_CRITICAL(&nagCfgMux);
  portENTER_CRITICAL(&nagDiagMux);
  stopCarrierTxOk = nagStopCarrierTxOk;
  portEXIT_CRITICAL(&nagDiagMux);
  String j;
  j.reserve(1300);
  JsonWriterArduino jw(j);
  jw.u32("variant", (uint32_t)(variant));
  jw.string("variantCode", nagModeHVariantCodePure(variant));
  jw.string("variantLabel", nagModeHVariantLabelPure(variant));
  jw.u32("stopBehavior", (uint32_t)(stopBehavior));
  jw.string("stopBehaviorName", nagModeHStopBehaviorNamePure(stopBehavior));
  jw.u32("stopCarrierTxOk", stopCarrierTxOk);
{
    const ModeHConfigPure c = modeHRuntimeConfigSnapshot();
    const ModeHStatePure state = modeHRuntimeSnapshot();
    const uint16_t outputRaw = state.base.outputRaw != 0u ? state.base.outputRaw : MODE_H_BASE_TORQUE_CENTER_RAW;
    writeNagHumanV1ConfigJson(jw, c.base);
    jw.fixed("carrierMinNm", (int32_t)c.carrierMinRaw, 2u);
    jw.fixed("carrierMaxNm", (int32_t)c.carrierMaxRaw, 2u);
    jw.u32("hoPolicy", (uint32_t)c.hoPolicy);
    jw.string("hoPolicyName", modeHHandsOnHoPolicyNamePure(c.hoPolicy));
    jw.fixed("ho1ThresholdNm", (int32_t)c.ho1ThresholdRaw, 2u);
    jw.fixed("ho2ThresholdNm", (int32_t)c.ho2ThresholdRaw, 2u);
    jw.raw("negativeBiasPct", "80");
    jw.fixed("stockDeadbandNm", (int32_t)MODE_H_STOCK_DEADBAND_RAW, 2u);
    jw.string("carrierMode", "OPPOSITE_STOCK_PER_RX");
    jw.boolean("visualRescueEnabled", c.visualRescueEnabled);
    jw.u32("visualRescueDelayMs", (uint32_t)c.visualRescueDelayMs);
    jw.boolean("visualRescuePending", state.visualRescuePending);
    jw.u32("visualRescueCount", state.visualRescueCount);
    jw.fixed("carrierSampleNm", (int32_t)state.lastCarrierMagnitudeRaw, 2u);
    jw.boolean("carrierApplied", state.lastCarrierApplied);
    writeNagHumanV1StateJson(jw, state.base, outputRaw, stopBehavior);
  }
  jw.finish();
  return j;
}

static bool httpParseHumanNm(const String &arg, uint16_t &rawOut) {
  String text = arg;
  text.trim();
  return parseUnsignedCentiPure(text.c_str(), rawOut, 10000u);
}

static void httpNagHumanProfileStats() {
  if (!activeProfileNagTorqueSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"NAG unavailable for current topology\"}");
    return;
  }
  server.send(200, "application/json", nagHumanProfileStatsToJson());
}

static void httpNagHumanProfileUpdate() {
  if (!activeProfileNagTorqueSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"NAG unavailable for current topology\"}");
    return;
  }


  auto parse16=[&](const char* name,uint16_t& dst)->bool{
    if(!server.hasArg(name)) return true;
    String v=server.arg(name); char* e=nullptr; long n=strtol(v.c_str(),&e,10);
    if(!e||*e!='\0'||n<0||n>65535) return false;
    dst=(uint16_t)n; return true;
  };

{
    ModeHConfigPure c = modeHRuntimeConfigSnapshot();
    uint16_t peakMinRaw=c.base.peakMinRaw, peakMaxRaw=c.base.peakMaxRaw;
    uint16_t waitMinMs=c.base.waitMinMs, waitMaxMs=c.base.waitMaxMs;
    uint16_t refMinMs=c.base.refractoryMinMs, refMaxMs=c.base.refractoryMaxMs;
    uint16_t carrierMinRaw=c.carrierMinRaw, carrierMaxRaw=c.carrierMaxRaw;
    uint16_t ho1Raw=c.ho1ThresholdRaw, ho2Raw=c.ho2ThresholdRaw;
    uint16_t visualRescueDelayMs=c.visualRescueDelayMs;
    uint8_t hoPolicy=c.hoPolicy;
    bool visualRescueEnabled=c.visualRescueEnabled;
    if (server.hasArg("peakMinNm") && !httpParseHumanNm(server.arg("peakMinNm"), peakMinRaw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid peakMinNm\"}"); return; }
    if (server.hasArg("peakMaxNm") && !httpParseHumanNm(server.arg("peakMaxNm"), peakMaxRaw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid peakMaxNm\"}"); return; }
    if (server.hasArg("carrierMinNm") && !httpParseHumanNm(server.arg("carrierMinNm"), carrierMinRaw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid carrierMinNm\"}"); return; }
    if (server.hasArg("carrierMaxNm") && !httpParseHumanNm(server.arg("carrierMaxNm"), carrierMaxRaw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid carrierMaxNm\"}"); return; }
    if (server.hasArg("ho1ThresholdNm") && !httpParseHumanNm(server.arg("ho1ThresholdNm"), ho1Raw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid ho1ThresholdNm\"}"); return; }
    if (server.hasArg("ho2ThresholdNm") && !httpParseHumanNm(server.arg("ho2ThresholdNm"), ho2Raw)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid ho2ThresholdNm\"}"); return; }
    if (!parse16("waitMinMs",waitMinMs)||!parse16("waitMaxMs",waitMaxMs)||!parse16("refractoryMinMs",refMinMs)||!parse16("refractoryMaxMs",refMaxMs)||!parse16("visualRescueDelayMs",visualRescueDelayMs)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid Mode H timing\"}"); return; }
    if (server.hasArg("hoPolicy")) { int v=server.arg("hoPolicy").toInt(); if(v<0||v>255||!modeHHandsOnHoPolicyValidPure((uint8_t)v)){server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid hoPolicy\"}");return;} hoPolicy=(uint8_t)v; }
    if (server.hasArg("visualRescueEnabled") && !httpBoolArg("visualRescueEnabled", visualRescueEnabled)) { server.send(400,"application/json","{\"ok\":false,\"error\":\"invalid visualRescueEnabled\"}"); return; }
    c.base.peakMinRaw=peakMinRaw; c.base.peakMaxRaw=peakMaxRaw;
    c.base.waitMinMs=waitMinMs; c.base.waitMaxMs=waitMaxMs;
    c.base.refractoryMinMs=refMinMs; c.base.refractoryMaxMs=refMaxMs;
    c.base.hoOverridePct=0u; c.carrierMinRaw=carrierMinRaw; c.carrierMaxRaw=carrierMaxRaw;
    c.hoPolicy=hoPolicy; c.ho1ThresholdRaw=ho1Raw; c.ho2ThresholdRaw=ho2Raw;
    c.visualRescueEnabled=visualRescueEnabled; c.visualRescueDelayMs=visualRescueDelayMs;
    if (!modeHConfigValidPure(c)) {
      server.send(400,"application/json","{\"ok\":false,\"error\":\"Rev.4 ranges invalid: peak 1.00..3.00 Nm, carrier 0.10..0.80 Nm, HO thresholds 0.10..3.00 Nm with HO1 <= HO2, wait 0.3..5.0 s, refractory 0.3..2.5 s, rescue delay 0..2.0 s\"}");
      return;
    }
    NagConfig config;
    portENTER_CRITICAL(&nagCfgMux); config = nagCfg; portEXIT_CRITICAL(&nagCfgMux);
    if (!nagCfgPersist(config, c, nagHumanVariant)) {
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
    }
    (void)modeHRuntimeSetLabTuning(peakMinRaw,peakMaxRaw,waitMinMs,waitMaxMs,refMinMs,refMaxMs,
        carrierMinRaw,carrierMaxRaw,hoPolicy,ho1Raw,ho2Raw,visualRescueEnabled,visualRescueDelayMs);
  }
  server.send(200,"application/json",nagHumanProfileStatsToJson());
}

static void httpNagHumanProfileReset() {
  if (!activeProfileNagTorqueSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"NAG unavailable for current topology\"}");
    return;
  }
{
    const ModeHConfigPure d = modeHDefaultConfigPure();
    NagConfig config;
    portENTER_CRITICAL(&nagCfgMux); config = nagCfg; portEXIT_CRITICAL(&nagCfgMux);
    if (!nagCfgPersist(config, d, nagHumanVariant)) {
      server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
    }
    (void)modeHRuntimeSetLabTuning(d.base.peakMinRaw,d.base.peakMaxRaw,
        d.base.waitMinMs,d.base.waitMaxMs,d.base.refractoryMinMs,d.base.refractoryMaxMs,
        d.carrierMinRaw,d.carrierMaxRaw,d.hoPolicy,d.ho1ThresholdRaw,d.ho2ThresholdRaw,
        d.visualRescueEnabled,d.visualRescueDelayMs);
  }
  server.send(200, "application/json", nagHumanProfileStatsToJson());
}

static void httpR79ApControlStats() {
  server.send(200, "application/json", r79ApControlStatsToJson());
}

static void httpR79ApControlUpdate() {
  if (!labMenuEnabled) {
    server.send(403, "application/json", "{\"error\":\"lab-disabled\"}");
    return;
  }
  if (!server.hasArg("enabled") || !server.hasArg("mode") ||
      !server.hasArg("delaySeconds") || !server.hasArg("allowManualDriving")) {
    server.send(400, "application/json", "{\"error\":\"missing-ap-control-setting\"}");
    return;
  }
  const String enabled = server.arg("enabled");
  const String mode = server.arg("mode");
  const String delay = server.arg("delaySeconds");
  const String allowManual = server.arg("allowManualDriving");
  uint16_t seconds = 0u;
  if ((enabled != "0" && enabled != "1") ||
      (mode != "0" && mode != "1") ||
      (allowManual != "0" && allowManual != "1") ||
      !r79DelayTextParsePure(delay.c_str(), 10u, seconds) || seconds < 2u) {
    server.send(400, "application/json", "{\"error\":\"invalid-ap-control-setting\"}");
    return;
  }
  const R79ApGateConfigPure next = {enabled == "1", (uint8_t)(mode == "1"), (uint8_t)seconds, allowManual == "1"};
  if (!r79ApControlApply(next)) {
    server.send(503, "application/json", "{\"error\":\"ap-control-save-failed\"}");
    return;
  }
  server.send(200, "application/json", r79ApControlStatsToJson());
}

static void httpR79Stats() { server.send(200, "application/json", r79StatsToJson()); }
static void httpR79Update() {
  if (server.hasArg("hw3Enabled")) {
    // One scalar transaction; do not partially commit a mixed settings request.
    if (server.hasArg("mode") || server.hasArg("bit18Mode") ||
        server.hasArg("mode1TxWaitMode") || server.hasArg("mode1Reinject") ||
        server.hasArg("mode1DelayMs") || server.hasArg("mode2Reinject") ||
        server.hasArg("mode2DelayMs")) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"mixed-hw3-settings\"}");
      return;
    }
    const String raw = server.arg("hw3Enabled");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"hw3Enabled-must-be-0-or-1\"}");
      return;
    }
    if (raw == "1" && !activeProfileR79Hw3Supported()) {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"hw3-unsupported-profile\"}");
      return;
    }
    if (!r79Hw3Apply(raw == "1")) {
      server.send(503, "application/json", "{\"ok\":false,\"error\":\"hw3-save-failed\"}");
      return;
    }
    server.send(200, "application/json", r79StatsToJson());
    return;
  }
  const bool hasMode = server.hasArg("mode");
  const bool hasBit18 = server.hasArg("bit18Mode");
  const bool hasMode1Wait = server.hasArg("mode1TxWaitMode");
  const bool hasMode1Reinject = server.hasArg("mode1Reinject");
  const bool hasMode1Delay = server.hasArg("mode1DelayMs");
  const bool hasMode2Reinject = server.hasArg("mode2Reinject");
  const bool hasMode2Delay = server.hasArg("mode2DelayMs");
  if (!hasMode && !hasBit18 && !hasMode1Wait && !hasMode1Reinject && !hasMode1Delay &&
      !hasMode2Reinject && !hasMode2Delay) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing-r79-setting\"}");
    return;
  }
  uint8_t nextMode, nextBit18, nextMode1Wait;
  bool nextMode1Reinject, nextMode2Reinject;
  uint16_t nextMode1Delay, nextMode2Delay;
  portENTER_CRITICAL(&r79LabMux);
  nextMode = r79TransportMode;
  nextBit18 = r79Bit18Policy;
  nextMode1Wait = r79Mode1TxWaitMode;
  nextMode1Reinject = r79Mode1ReinjectEnabled;
  nextMode1Delay = r79Mode1DelayMs;
  nextMode2Reinject = r79Mode2ReinjectEnabled;
  nextMode2Delay = r79Mode2DelayMs;
  portEXIT_CRITICAL(&r79LabMux);
  if (hasMode) {
    const String raw = server.arg("mode");
    if (raw != "1" && raw != "2") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode-must-be-1-or-2\"}");
      return;
    }
    nextMode = (uint8_t)raw.toInt();
  }
  if (hasBit18) {
    const String raw = server.arg("bit18Mode");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"bit18Mode-must-be-0-or-1\"}");
      return;
    }
    nextBit18 = (uint8_t)raw.toInt();
  }
  if (hasMode1Wait) {
    const String raw = server.arg("mode1TxWaitMode");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode1TxWaitMode-must-be-0-or-1\"}");
      return;
    }
    nextMode1Wait = (uint8_t)raw.toInt();
  }
  if (hasMode1Reinject) {
    const String raw = server.arg("mode1Reinject");
    if (raw != "0" && raw != "1" && raw != "false" && raw != "true") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid-mode1Reinject\"}");
      return;
    }
    nextMode1Reinject = httpBoolValue(raw, HttpBoolPolicy::LegacyOneTrue);
  }
  if (hasMode1Delay) {
    const String rawText = server.arg("mode1DelayMs");
    uint16_t raw = 0u;
    if (!r79DelayTextParsePure(
            rawText.c_str(), R79_FIXED_QUIET_HARD_END_MS_PURE, raw)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode1DelayMs-must-be-0-to-340\"}");
      return;
    }
    nextMode1Delay = raw;
  }
  if (hasMode2Reinject) {
    const String raw = server.arg("mode2Reinject");
    if (raw != "0" && raw != "1" && raw != "false" && raw != "true") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid-mode2Reinject\"}");
      return;
    }
    nextMode2Reinject = httpBoolValue(raw, HttpBoolPolicy::LegacyOneTrue);
  }
  if (hasMode2Delay) {
    const String rawText = server.arg("mode2DelayMs");
    uint16_t raw = 0u;
    if (!r79DelayTextParsePure(
            rawText.c_str(), R79_MODE2_DELAY_MAX_MS_PURE, raw)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"mode2DelayMs-must-be-0-to-2000\"}");
      return;
    }
    nextMode2Delay = raw;
  }

  uint8_t currentMode, currentBit18, currentMode1Wait;
  bool currentMode1Reinject, currentMode2Reinject;
  uint16_t currentMode1Delay, currentMode2Delay;
  portENTER_CRITICAL(&r79LabMux);
  currentMode = r79TransportMode;
  currentBit18 = r79Bit18Policy;
  currentMode1Wait = r79Mode1TxWaitMode;
  currentMode1Reinject = r79Mode1ReinjectEnabled;
  currentMode1Delay = r79Mode1DelayMs;
  currentMode2Reinject = r79Mode2ReinjectEnabled;
  currentMode2Delay = r79Mode2DelayMs;
  portEXIT_CRITICAL(&r79LabMux);
  const bool onlyMode1ReinjectChanged =
      nextMode1Reinject != currentMode1Reinject &&
      nextMode == currentMode && nextBit18 == currentBit18 &&
      nextMode1Wait == currentMode1Wait &&
      nextMode1Delay == currentMode1Delay &&
      nextMode2Reinject == currentMode2Reinject &&
      nextMode2Delay == currentMode2Delay;
  const bool disablingMode1Reinject =
      currentMode1Reinject && !nextMode1Reinject;

  const R79CfgSnapshot next = {nextBit18, nextMode, nextMode1Wait,
      nextMode1Reinject, nextMode1Delay, nextMode2Reinject, nextMode2Delay};
  if (!r79CfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  if (!onlyMode1ReinjectChanged) setCanTxAdministrativeHold(true);
  portENTER_CRITICAL(&r79LabMux);
  r79TransportMode = r79ModeSanitizePure(nextMode);
  r79Bit18Policy = r79Bit18PolicySanitizePure(nextBit18);
  r79Mode1TxWaitMode = r79Mode1WaitModeSanitizePure(nextMode1Wait);
  r79Mode1ReinjectEnabled = nextMode1Reinject;
  r79Mode1DelayMs = r79FixedQuietDelaySanitizePure(nextMode1Delay);
  r79Mode2ReinjectEnabled = nextMode2Reinject;
  r79Mode2DelayMs = r79Mode2DelaySanitizePure(nextMode2Delay);
  r79FixedQuietState = {};
  if (onlyMode1ReinjectChanged) {
    if (disablingMode1Reinject &&
        r79Mode1DisableCancelsRetryPure(
            r79RetryPending, r79RetryOriginKind == R79LAB_TX_PERIODIC)) {
      r79RetryPending = false;
      r79RetryIndex = 0;
      r79RetryOriginKind = R79LAB_TX_NONE;
      r79RetryDueMs = 0;
      r79RetryGeneration = 0u;
    }
  } else {
    r79Mode2DelayedState = {};
    r79RetryPending = false;
    r79RetryIndex = 0;
    r79RetryOriginKind = R79LAB_TX_NONE;
    r79RetryDueMs = 0;
    r79RetryGeneration = 0u;
  }
  portEXIT_CRITICAL(&r79LabMux);
  if (disablingMode1Reinject)
    canTxCancellationGenerationAdvance(&r79Mode1PostMux2Generation);

  if (!onlyMode1ReinjectChanged) setCanTxAdministrativeHold(false);
  server.send(200, "application/json", r79StatsToJson());
}
static void httpUlcStats() {
  server.send(200, "application/json", ulcStatsToJson());
}

static void httpUlcUpdate() {
  FeatureConfigMigrationPure before = featureConfigRuntimeSnapshot();
  FeatureConfigMigrationPure next = before;
  bool any = false;
  if (server.hasArg("alcOff")) {
    bool enabled;
    if (!httpBoolArg("alcOff", enabled)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid alcOff\"}"); return;
    }
    next.ulc.alcOffHighwayEnabled = enabled; any = true;
  }
  if (server.hasArg("blind")) {
    const String arg = server.arg("blind");
    if (arg == "stock") next.ulc.blindSpotMode = LAB3F8_STOCK;
    else if (arg == "0" || arg == "1" || arg == "2") next.ulc.blindSpotMode = (uint8_t)arg.toInt();
    else { server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid blind\"}"); return; }
    any = true;
  }
  if (server.hasArg("ulcOff")) {
    const String arg = server.arg("ulcOff");
    if (arg == "stock") next.ulc.ulcOffHighwayMode = LAB3F8_STOCK;
    else if (arg == "0" || arg == "1") next.ulc.ulcOffHighwayMode = (uint8_t)arg.toInt();
    else { server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid ulcOff\"}"); return; }
    any = true;
  }
  if (server.hasArg("confirm")) {
    if (!httpBoolArg("confirm", next.ulc.confirmFreeEnabled)) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid confirm\"}"); return;
    }
    if (next.ulc.confirmFreeEnabled && !activeProfileUlcNoConfirmSupported()) {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"Confirm-Free unsupported\"}"); return;
    }
    any = true;
  }
  if (server.hasArg("timing")) {
    const String arg = server.arg("timing");
    if (arg != "0" && arg != "1") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid timing\"}"); return;
    }
    next.ulc.confirmFreeTiming = (uint8_t)arg.toInt(); any = true;
  }
  if (!any) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"no setting supplied\"}"); return;
  }

  if (!ulcCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}"); return;
  }
  portENTER_CRITICAL(&lab3f8Mux);
  lab3f8AlcMode = next.ulc.alcOffHighwayEnabled ? LAB3F8_ALC_FORCE_ON : LAB3F8_ALC_STOCK;
  lab3f8UlcBlindMode = next.ulc.blindSpotMode;
  lab3f8UlcOffHighwayMode = next.ulc.ulcOffHighwayMode;
  ulcNoConfirmEnabled = next.ulc.confirmFreeEnabled;
  ulcNoConfirmTimingMode = next.ulc.confirmFreeTiming;
  portEXIT_CRITICAL(&lab3f8Mux);

  if (next.ulc.confirmFreeEnabled) {
    portENTER_CRITICAL(&blinkAMux);
    autoBlinkerClearPendingLocked();
    oneShotTurn = STALK_IDLE; oneShotUntil = 0; oneShotReleaseAt = 0; activeTurn = STALK_IDLE;
    portEXIT_CRITICAL(&blinkAMux);
  }
  server.send(200, "application/json", ulcStatsToJson());
}

static void httpAutoLaneChangeLabStats() {
  if (!httpRequireLab()) return;
  server.send(200, "application/json", ulcStatsToJson());
}


static void httpVisionControlStats() {
  server.send(200, "application/json", getVisionControlStatsJson());
}

static void httpVisionControlUpdate() {
  if (!visionControlSupported()) {
    server.send(409, "application/json", "{\"error\":\"unsupported-profile\"}"); return;
  }
  const bool hasDisabled = server.hasArg("disabled"), hasBus = server.hasArg("bus");
  if ((!hasDisabled && !hasBus) || server.args() != (int)hasDisabled + (int)hasBus) {
    server.send(400, "application/json", "{\"error\":\"disabled-or-bus-only\"}"); return;
  }
  bool disabled = visionControlRequestDisabled();
  uint8_t bus = visionControlBusSnapshot();
  if (hasDisabled) {
    const String raw = server.arg("disabled");
    if (raw != "0" && raw != "1" && raw != "false" && raw != "true") {
      server.send(400, "application/json", "{\"error\":\"invalid-disabled\"}"); return;
    }
    disabled = httpBoolValue(raw, HttpBoolPolicy::LegacyOneTrue);
  }
  if (hasBus) {
    const String raw = server.arg("bus");
    if (raw != "0" && raw != "1") {
      server.send(400, "application/json", "{\"error\":\"invalid-bus\"}"); return;
    }
    bus = raw == "1" ? 1u : 0u;
  }
  if (!visionControlBusSupported(bus)) {
    server.send(409, "application/json", "{\"error\":\"unsupported-bus\"}"); return;
  }
  if (!visionControlApplySettings(disabled, bus)) {
    server.send(503, "application/json", "{\"error\":\"save-failed\"}"); return;
  }
  server.send(200, "application/json", getVisionControlStatsJson());
}


static void httpAutoLaneChangeLabUpdate() {
  if (!httpRequireLab()) return;
  const bool hasEnabled = server.hasArg("enabled");
  const bool hasBus = server.hasArg("bus");
  if (!hasEnabled && !hasBus) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"enabled or bus required\"}"); return;
  }
  FeatureConfigMigrationPure before = featureConfigRuntimeSnapshot();
  bool enabled = before.autoLaneChange.enabled;
  uint8_t targetBus = before.autoLaneChange.bus;
  if (hasEnabled && !httpBoolArg("enabled", enabled)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid enabled\"}"); return;
  }
  if (hasBus) {
    const String arg = server.arg("bus");
    if (arg != "1" && arg != "2" && arg != "3") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid bus\"}"); return;
    }
    targetBus = (uint8_t)arg.toInt();
  }
  FeatureConfigMigrationPure next = before;
  next.autoLaneChange.enabled = enabled; next.autoLaneChange.bus = targetBus;
  if (!autoLaneChangeLabCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}"); return;
  }
  portENTER_CRITICAL(&autoLc293Mux);
  uiAutoLaneChangeEnabled = enabled;
  uiAutoLaneChangeTargetBus = targetBus;
  portEXIT_CRITICAL(&autoLc293Mux);

  server.send(200, "application/json", ulcStatsToJson());
}

static String countryOverrideStatsToJson() {
  const uint32_t now = (uint32_t)millis();
  uint8_t mode, mapMode, lastBus, lastPage, lastResult;
  uint16_t lastId;
  uint32_t rx238, rx7ffA, rx7ffB, blocked, txOk, txFail, lastMs;
  bool lastValid;
  uint8_t lastRaw[8];
  portENTER_CRITICAL(&countryOverrideMux);
  mode = countryOverrideMode;
  mapMode = countryOverrideMapMode;
  rx238 = countryOverrideRx238;
  rx7ffA = countryOverrideRx7ffA;
  rx7ffB = countryOverrideRx7ffB;
  blocked = countryOverrideBlocked;
  txOk = countryOverrideTxOk;
  txFail = countryOverrideTxFail;
  lastValid = countryOverrideLastValid;
  lastResult = countryOverrideLastResult;
  lastBus = countryOverrideLastBus;
  lastPage = countryOverrideLastPage;
  lastId = countryOverrideLastId;
  lastMs = countryOverrideLastMs;
  memcpy(lastRaw, countryOverrideLastRaw, sizeof(lastRaw));
  portEXIT_CRITICAL(&countryOverrideMux);

  bool r79StockValid;
  uint32_t r79StockMs, r79StockRx;
  uint8_t r79StockRaw[8];
  portENTER_CRITICAL(&r79LabMux);
  r79StockValid = r79LabStockValid;
  r79StockMs = r79LabLastStockMs;
  r79StockRx = r79Lab3fdRx;
  memcpy(r79StockRaw, r79LabLastStockRaw, sizeof(r79StockRaw));
  portEXIT_CRITICAL(&r79LabMux);

  String s;
  s.reserve(820);
  JsonWriterArduino jw(s);
  jw.boolean("countrySupported",
      vehicleProfileTopologyValid(activeVehicleProfile, activeVehicleTopology));
  jw.i32("countryMode", (int32_t)mode);
  jw.string("countryModeName", mode == COUNTRY_OVERRIDE_US_PURE ? "US" :
      mode == COUNTRY_OVERRIDE_KR_PURE ? "KOREA" :
      mode == COUNTRY_OVERRIDE_NZ_PURE ? "NEW ZEALAND" : "STOCK");
  const bool gate = countryOverrideGateOpen();
  jw.i32("mode", (int32_t)mode);
  jw.string("modeName", mode == 1u ? "US" : mode == 2u ? "KOREA" : mode == 3u ? "NEW ZEALAND" : "STOCK");
  jw.i32("mapMode", (int32_t)mapMode);
  jw.string("mapModeName", mapMode == 1u ? "US" : mapMode == 2u ? "KOREA" : "STOCK");
  jw.boolean("gateAllowed", gate);
  jw.boolean("countryActive", gate && mode != 0u);
  jw.boolean("mapActive", gate && mapMode != 0u);
  jw.string("countryCanAName", activeProfileCanAName());
  jw.string("countryCanBName", activeProfileCanBName());
  jw.boolean("countryGateOpen", countryOverrideGateOpen());
  jw.u32("countryRx238", rx238);
  jw.u32("countryRx7ffA", rx7ffA);
  jw.u32("countryRx7ffB", rx7ffB);
  jw.u32("countryBlocked", blocked);
  jw.u32("countryTxOk", txOk);
  jw.u32("countryTxFail", txFail);
  jw.boolean("countryLastValid", lastValid);
  jw.string("countryLastResult", lastResult == 1u ? "QUEUED" : lastResult == 2u ? "FAILED" : "NONE");
  jw.i32("countryLastBus", (int32_t)lastBus);
  jw.i32("countryLastId", (int32_t)lastId);
  jw.i32("countryLastPage", lastValid && lastPage != 0xFFu ? (int32_t)lastPage : -1);
  jw.u32("countryLastAgeMs", !lastValid || lastMs == 0 ? 999999UL : (uint32_t)(now - lastMs));
  jw.string("countryLastRaw", lastValid ? lab3f8RawHex(lastRaw, 8) : String());
  jw.boolean("r79StockValid", r79StockValid);
  jw.u32("r79StockBit19", r79StockValid ? ((r79StockRaw[2] >> 3) & 0x01u) : 0u);
  jw.u32("r79StockBit47", r79StockValid ? ((r79StockRaw[5] >> 7) & 0x01u) : 0u);
  jw.u32("r79StockAgeMs", !r79StockValid || r79StockMs == 0
      ? 999999UL : (uint32_t)(now - r79StockMs));
  jw.u32("r79StockRx", r79StockRx);
  jw.string("r79StockRaw", r79StockValid ? lab3f8RawHex(r79StockRaw, 8) : String());
  jw.finish();
  return s;
}

static void httpCountryOverrideStats() {
  server.send(200, "application/json", countryOverrideStatsToJson());
}

static void httpCountryOverrideUpdate() {
  if (!vehicleProfileTopologyValid(activeVehicleProfile, activeVehicleTopology)) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Invalid vehicle topology\"}"); return;
  }
  const bool hasCountry = server.hasArg("countryMode"), hasLegacy = server.hasArg("mode");
  const bool hasMap = server.hasArg("mapMode");
  if ((!hasCountry && !hasLegacy && !hasMap) || (hasCountry && hasLegacy)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"countryMode or mapMode required\"}"); return;
  }
  uint8_t country = countryOverrideModeSnapshot(), map = countryOverrideMapModeSnapshot();
  if (hasCountry || hasLegacy) {
    const String arg = server.arg(hasCountry ? "countryMode" : "mode");
    if (arg != "0" && arg != "1" && arg != "2" && arg != "3") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid countryMode\"}"); return;
    }
    country = (uint8_t)arg.toInt();
  }
  if (hasMap) {
    const String arg = server.arg("mapMode");
    if (arg != "0" && arg != "1" && arg != "2") {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid mapMode\"}"); return;
    }
    map = (uint8_t)arg.toInt();
  }
  if (!countryOverrideApplySelection(country, map)) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"settings save failed\"}"); return;
  }
  server.send(200, "application/json", countryOverrideStatsToJson());
}

static void httpBlinkAStats() {
  server.send(200, "application/json", blinkAStatsToJson());
}

static void httpBlinkAEnable() {
  if (!activeProfileAdvancedEapSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Advanced EAP unavailable for current topology\"}");
    return;
  }
  if (!setAutoBlinkerEnabled(true, true)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  server.send(200, "application/json", blinkAStatsToJson());
}

static void httpBlinkADisable() {
  if (!setAutoBlinkerEnabled(false, true)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  server.send(200, "application/json", blinkAStatsToJson());
}

static void httpBlinkADelay() {
  SummonCfgSnapshot next = summonCfgRuntimeSnapshot();
  if (!activeProfileAdvancedEapSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Advanced EAP unavailable for current topology\"}");
    return;
  }
  int v = server.hasArg("ms") ? server.arg("ms").toInt() : (int)BLINKA_AUTO_DELAY_DEFAULT_MS;
  v = constrain(v, 0, 30000);
  next.delayMs = (uint32_t)v;
  if (!summonCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  summonCfgRuntimeRestore(next);
  server.send(200, "application/json", blinkAStatsToJson());
}

static void httpBlinkATiming() {
  if (!activeProfileAdvancedEapSupported()) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Advanced EAP unavailable for current topology\"}");
    return;
  }
  const bool hasNoa = server.hasArg("noaStabilizationSeconds");
  const bool hasPause = server.hasArg("cancelPauseSeconds");
  if (!hasNoa && !hasPause) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"no timing setting supplied\"}");
    return;
  }

  uint8_t previousNoa, nextNoa, nextPause;
  portENTER_CRITICAL(&blinkAMux);
  previousNoa = blinkANoaStabilizationSeconds;
  nextNoa = previousNoa;
  nextPause = blinkACancelPauseSeconds;
  portEXIT_CRITICAL(&blinkAMux);
  if (hasNoa) {
    const int value = server.arg("noaStabilizationSeconds").toInt();
    if (value < BLINKA_NOA_STABILIZE_MIN_S_PURE ||
        value > BLINKA_NOA_STABILIZE_MAX_S_PURE) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"noaStabilizationSeconds must be 1..20\"}");
      return;
    }
    nextNoa = (uint8_t)value;
  }
  if (hasPause) {
    const int value = server.arg("cancelPauseSeconds").toInt();
    if (value < BLINKA_CANCEL_PAUSE_MIN_S_PURE ||
        value > BLINKA_CANCEL_PAUSE_MAX_S_PURE) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"cancelPauseSeconds must be 10..100\"}");
      return;
    }
    nextPause = (uint8_t)value;
  }

  SummonCfgSnapshot next = summonCfgRuntimeSnapshot();
  next.stabilize = nextNoa; next.pause = nextPause;
  if (!summonCfgPersistCandidate(next)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings could not be saved\"}"); return;
  }
  const uint32_t now = (uint32_t)millis();
  portENTER_CRITICAL(&blinkAMux);
  if (hasNoa && nextNoa != previousNoa)
    autoBlinkerNoaReconfigurePure(autoBlinkerNoaSessionState, now, nextNoa);
  blinkANoaStabilizationSeconds = nextNoa;
  blinkACancelPauseSeconds = nextPause;
  portEXIT_CRITICAL(&blinkAMux);
  server.send(200, "application/json", blinkAStatsToJson());
}

static void httpBlinkATxMode() {
  if (!server.hasArg("mode")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing mode\"}");
    return;
  }
  const String modeArg = server.arg("mode");
  if (modeArg != "0" && modeArg != "1") {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid mode\"}");
    return;
  }
  const uint8_t requested = (uint8_t)modeArg.toInt();
  if (!blinkerTxModePersist(requested)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"NVS write failed\"}");
    return;
  }
  if (!blinkerTxSetMode(requested)) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"runtime mode update failed\"}");
    return;
  }
  server.send(200, "application/json", blinkAStatsToJson());
}


// Adaptive dashboard snapshots. These serializers are display-only consumers:
// they never change CAN state, injection decisions, BLE behavior, or recovery state.
// HOME uses one request at the selected 250/500/1000 ms rate and conditionally
// includes slow/on-demand groups so HTTP requests never overlap just to refresh UI.
static String homeFastSnapshotToJson() {
  const uint32_t now = (uint32_t)millis();

  bool apActive, noaRaw, dasValid;
  uint8_t dasState4;
  ApDisplayHoldPure apDisplayHoldLocal;
  portENTER_CRITICAL(&stateMux);
  apActive = gateAPActive;
  noaRaw = gateNOAActive;
  dasValid = dasAutopilotStateValid;
  dasState4 = dasAutopilotState4;
  apDisplayHoldLocal = apDisplayHold;
  portEXIT_CRITICAL(&stateMux);
  const bool canReinitializing = canSubsystemBusy;
  const ApDisplayValuePure apDisplay = apDisplayResolvePure(
      apDisplayHoldLocal, dasValid, dasState4, canReinitializing, now);

  NagContext nagHomeCtx;
  portENTER_CRITICAL(&nagCtxMux); nagHomeCtx = nagCtx; portEXIT_CRITICAL(&nagCtxMux);
  bool nagPauseZero;
  uint8_t nagModeHome;
  uint8_t nagStopBehaviorHome;
  portENTER_CRITICAL(&nagCfgMux);
  nagPauseZero = nagCfg.pauseAtZeroSpeed;
  nagModeHome = nagCfg.mode;
  nagStopBehaviorHome = nagModeHStopBehaviorValidPure(nagCfg.modeHStopBehavior)
      ? nagCfg.modeHStopBehavior : nagModeHDefaultStopBehaviorPure();
  portEXIT_CRITICAL(&nagCfgMux);
  const uint32_t nagSpeedAge = nagHomeCtx.lastVehicleSpeedMs ? (uint32_t)(now - nagHomeCtx.lastVehicleSpeedMs) : 999999UL;
  const bool nagSpeedFresh = nagHomeCtx.vehicleSpeedValid && nagHomeCtx.lastVehicleSpeedMs != 0 && nagSpeedAge <= NAG_SPEED_FRESH_MS;
  bool nagHumanPaused = false;
  if (nagModeHome == MODE_H) {
    nagHumanPaused = modeHRuntimeSnapshot().base.phase == MH_PAUSED_STOPPED;
  }
  const bool nagStoppedGate = nagPauseAtZeroBlocksPure(nagPauseZero, nagHomeCtx.vehicleSpeedValid, nagSpeedFresh, nagHomeCtx.vehicleSpeedRaw) || nagHumanPaused;
  const bool nagStopCarrierActive = nagModeHome == MODE_H && nagHumanPaused && nagStopBehaviorHome == H_STOP_STOCK_CARRIER;

  bool blinkEnabled, blinkCancelPaused;
  AutoBlinkerNoaPhasePure blinkNoaPhase;
  uint32_t blinkNoaRemainingMs, blinkNoaExitRemainingMs;
  portENTER_CRITICAL(&blinkAMux);
  blinkEnabled = blinkAEnabled;
  blinkNoaPhase = autoBlinkerNoaPhasePure(autoBlinkerNoaSessionState, now);
  blinkNoaRemainingMs = autoBlinkerNoaRemainingMsPure(
      autoBlinkerNoaSessionState, now);
  blinkNoaExitRemainingMs = autoBlinkerNoaExitRemainingMsPure(
      autoBlinkerNoaSessionState, now);
  blinkCancelPaused = autoBlinkerPauseActivePure(
      autoBlinkerCancelPauseState, now);
  portEXIT_CRITICAL(&blinkAMux);
  const bool noaActive = dasValid && noaRaw;

  bool r79LastTxValidLocal;
  uint32_t r79TxOkLocal, r79TxFailLocal, r79LastTxMsLocal;
  portENTER_CRITICAL(&r79LabMux);
  r79LastTxValidLocal = r79LabLastTxValid;
  r79TxOkLocal = r79LabTxOk;
  r79TxFailLocal = r79LabTxFail;
  r79LastTxMsLocal = r79LabLastTxMs;
  portEXIT_CRITICAL(&r79LabMux);
  const R79RuntimeStatus r79RuntimeLocal = r79RuntimeStatusSnapshot(now);
  const char *r79TxReasonLocal = r79RuntimeReasonNameForUi(r79RuntimeLocal);

  const CanTrafficUiSnapshot traffic = canTrafficUiSnapshot();
  twai_status_info_t twaiHome = {};
  const bool twaiHomeOk = twai_get_status_info(&twaiHome) == ESP_OK;

  String j; j.reserve(820);
  JsonWriterArduino jw(j);
  jw.beginObject("nag");
  jw.fixed("torque", (int32_t)nagRealTorqueCenti, 2u);
  jw.u32("handsOnState", nagHomeCtx.handsOnState);
  jw.boolean("stoppedGate", nagStoppedGate);
  jw.boolean("stopCarrierActive", nagStopCarrierActive);
  jw.boolean("apActive", dasValid && apActive);
  jw.i32("canAState", (int32_t)mcpState);
  jw.endObject();
  jw.beginObject("blink");
  jw.boolean("enabled", blinkEnabled);
  jw.boolean("noaActive", noaActive);
  jw.u32("noaSessionState", (uint32_t)blinkNoaPhase);
  jw.string("noaSessionStateName",
            autoBlinkerNoaSessionStateName(blinkNoaPhase));
  jw.u32("noaStabilizationRemainingMs", blinkNoaRemainingMs);
  jw.u32("noaExitRemainingMs", blinkNoaExitRemainingMs);
  jw.boolean("cancelPaused", blinkCancelPaused);
  jw.boolean("dasStateValid", dasValid);
  jw.u32("dasState", dasState4);
  jw.boolean("displayStateValid", apDisplay.valid);
  jw.u32("displayState", apDisplay.state);
  jw.boolean("canReinitializing", canReinitializing);
  jw.endObject();
  jw.beginObject("summon");
  jw.i32("canState", twaiHomeOk ? (int32_t)twaiHome.state : -1);
  jw.string("canStateName", twaiHomeOk ? twaiStateName(twaiHome.state) : "UNAVAILABLE");
  jw.endObject();
  jw.beginObject("cantraffic");
  writeCanAStartupDiagnostics(jw);
  jw.boolean("mcpTrafficSeen", traffic.mcpSeen);
  jw.boolean("mcpTrafficOnline", traffic.mcpOnline);
  jw.u32("mcpTrafficAgeMs", traffic.mcpAgeMs);
  jw.boolean("twaiTrafficSeen", traffic.twaiSeen);
  jw.boolean("twaiTrafficOnline", traffic.twaiOnline);
  jw.u32("twaiTrafficAgeMs", traffic.twaiAgeMs);
  jw.endObject();
  jw.beginObject("r79");
  jw.string("txState", r79RuntimeStateName(r79RuntimeLocal.state));
  jw.u32("apWaitRemainingMs", r79RuntimeLocal.apGate.remainingMs);
  jw.string("apGateReason", r79ApGateReasonName(r79RuntimeLocal.apGate.reason));
  jw.string("txReason", r79TxReasonLocal);
  jw.string("gearName", r79RuntimeLocal.gearValid ? r79GearName(r79RuntimeLocal.gearRaw) : "UNKNOWN");
  jw.u32("dasState", r79RuntimeLocal.dasState4);
  jw.boolean("dasStateValid", r79RuntimeLocal.dasValid);
  jw.u32("txOk", r79TxOkLocal);
  jw.u32("txFail", r79TxFailLocal);
  jw.boolean("lastTxValid", r79LastTxValidLocal);
  jw.u32("lastTxAgeMs", r79LastTxMsLocal ? now - r79LastTxMsLocal : 999999UL);
  jw.endObject();
  jw.finish();
  return j;
}

static String homeSlowSnapshotToJson() {
  bool blinkEnabled, tlssc;
  uint32_t blinkDelayMsLocal;
  portENTER_CRITICAL(&blinkAMux);
  blinkEnabled = blinkAEnabled;
  blinkDelayMsLocal = blinkADelayMs;
  portEXIT_CRITICAL(&blinkAMux);
  portENTER_CRITICAL(&stateMux); tlssc = tlsscEnabled; portEXIT_CRITICAL(&stateMux);

  bool btEnabled;
  uint8_t s3Paired = 0, s3Connected = 0;
  portENTER_CRITICAL(&s3xyMux);
  btEnabled = s3xyBluetoothEnabled;
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; i++) {
    if (!s3xyDevices[i].used) continue;
    s3Paired++;
    if (s3xyDevices[i].connected) s3Connected++;
  }
  portEXIT_CRITICAL(&s3xyMux);

  uint8_t r79Smart, alcModeLocal;
  portENTER_CRITICAL(&r79LabMux); r79Smart = r79Bit18Policy; portEXIT_CRITICAL(&r79LabMux);
  portENTER_CRITICAL(&lab3f8Mux); alcModeLocal = lab3f8AlcMode; portEXIT_CRITICAL(&lab3f8Mux);

  String j; j.reserve(360);
  JsonWriterArduino jw(j);
  jw.beginObject("blink");
  jw.boolean("enabled", blinkEnabled);
  jw.u32("delayMs", blinkDelayMsLocal);
  jw.endObject();
  jw.beginObject("summon");
  jw.boolean("tlssc", tlssc);
  jw.endObject();
  jw.beginObject("s3xy");
  jw.boolean("bluetoothEnabled", btEnabled);
  jw.u32("pairedCount", s3Paired);
  jw.u32("connectedCount", s3Connected);
  jw.endObject();
  jw.beginObject("r79");
  jw.u32("smartMode", r79Smart);
  jw.endObject();
  jw.beginObject("lab3f8");
  jw.u32("alcMode", alcModeLocal);
  jw.endObject();
  jw.finish();
  return j;
}

static String settingsLiteSnapshotToJson() {
  bool blinkEnabled, tlssc, summonSession;
  uint32_t blinkDelayMsLocal;
  portENTER_CRITICAL(&blinkAMux);
  blinkEnabled = blinkAEnabled;
  blinkDelayMsLocal = blinkADelayMs;
  portEXIT_CRITICAL(&blinkAMux);
  portENTER_CRITICAL(&stateMux);
  tlssc = tlsscEnabled;
  summonSession = gateSummoning;
  portEXIT_CRITICAL(&stateMux);

  bool btEnabled, autoEnabled;
  uint8_t paired = 0, connected = 0;
  portENTER_CRITICAL(&s3xyMux);
  btEnabled = s3xyBluetoothEnabled;
  autoEnabled = s3xyAutoEnabled;
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; i++) {
    if (!s3xyDevices[i].used) continue;
    paired++;
    if (s3xyDevices[i].connected) connected++;
  }
  portEXIT_CRITICAL(&s3xyMux);

  uint8_t alcModeLocal;
  portENTER_CRITICAL(&lab3f8Mux); alcModeLocal = lab3f8AlcMode; portEXIT_CRITICAL(&lab3f8Mux);

  String j; j.reserve(500);
  JsonWriterArduino jw(j);
  jw.beginObject("system");
  jw.string("fwVersion", FW_VERSION);
  jw.endObject();
  jw.beginObject("blink");
  jw.boolean("enabled", blinkEnabled);
  jw.u32("delayMs", blinkDelayMsLocal);
  jw.endObject();
  jw.beginObject("summon");
  jw.boolean("tlssc", tlssc);
  jw.boolean("sessionActive", summonSession);
  jw.endObject();
  jw.beginObject("s3xy");
  jw.boolean("bluetoothEnabled", btEnabled);
  jw.boolean("autoEnabled", autoEnabled);
  jw.u32("pairedCount", paired);
  jw.u32("connectedCount", connected);
  jw.endObject();
  jw.beginObject("lab3f8");
  jw.u32("alcMode", alcModeLocal);
  jw.endObject();
  jw.finish();
  return j;
}

static String labLiteSnapshotToJson() {
  const uint32_t now = (uint32_t)millis();
  uint8_t dasState4;
  bool dasStateValid;
  uint32_t dasLast;
  portENTER_CRITICAL(&stateMux);
  dasState4 = dasAutopilotState4;
  dasStateValid = dasAutopilotStateValid;
  dasLast = lastDASStatusMillis;
  portEXIT_CRITICAL(&stateMux);
  const R79RuntimeStatus r79Runtime = r79RuntimeStatusSnapshot(now);
  const char *r79TxReason = r79RuntimeReasonNameForUi(r79Runtime);
  bool dmsNagEnabled, dmsStockValid, dmsTxValid;
  uint8_t dmsStockBit43, dmsTxBit43;
  dmsNagEnabled = driverMonitoringControlSnapshot();
  portENTER_CRITICAL(&r79LabMux);
  dmsStockValid = r79LabStockValid;
  dmsTxValid = r79LabLastTxValid;
  dmsStockBit43 = r79LabStockCabinCamera;
  dmsTxBit43 = r79LabEffectiveCabinCamera;
  portEXIT_CRITICAL(&r79LabMux);

  ResearchCaptureLatest lane239 = {};
  ResearchCaptureLatest alc399 = {};
  portENTER_CRITICAL(&researchCaptureMux);
  if (researchCaptureLatest) {
    lane239 = researchCaptureLatest[researchCaptureStateIndex(RESEARCH_CAPTURE_BUS_PARTY, 0x239)];
    alc399 = researchCaptureLatest[researchCaptureStateIndex(RESEARCH_CAPTURE_BUS_PARTY, 0x399)];
  }
  portEXIT_CRITICAL(&researchCaptureMux);

  const bool alcValid = alc399.valid && alc399.dlc >= 7;
  const DasLane239Decoded laneDecoded = dasLane239DecodePure(lane239.data, lane239.dlc);
  const uint8_t alcRaw = alcValid ? das399ReadAlcPure(alc399.data, alc399.dlc) : 0xFF;
  const uint32_t laneAge = lane239.valid ? (uint32_t)(now - lane239.lastSeenMs) : 999999UL;
  const uint32_t alcAge = alc399.valid ? (uint32_t)(now - alc399.lastSeenMs) : 999999UL;

  String j; j.reserve(680);
  JsonWriterArduino jw(j);
  jw.beginObject("r79");
  jw.string("txState", r79RuntimeStateName(r79Runtime.state));
  jw.u32("apWaitRemainingMs", r79Runtime.apGate.remainingMs);
  jw.string("apGateReason", r79ApGateReasonName(r79Runtime.apGate.reason));
  jw.string("txReason", r79TxReason);
  jw.boolean("txEnabled", r79Runtime.state == R79_TX_STATE_ACTIVE);
  jw.boolean("manualSuppressed", r79Runtime.decision.manualSuppressed);
  jw.u32("gearRaw", r79Runtime.gearRaw);
  jw.string("gearName", r79Runtime.gearValid ? r79GearName(r79Runtime.gearRaw) : "UNKNOWN");
  jw.u32("dasState", dasState4);
  jw.boolean("dasStateValid", dasStateValid);
  jw.u32("dasAgeMs", dasLast ? now - dasLast : 999999UL);
  jw.endObject();
  jw.beginObject("dmsNag");
  jw.boolean("supported", activeProfileDmsNagSupported());
  jw.boolean("enabled", dmsNagEnabled);
  jw.boolean("active", r79DmsControlActive());
  jw.boolean("stockValid", dmsStockValid);
  jw.u32("stockBit43", dmsStockBit43);
  jw.boolean("txValid", dmsTxValid);
  jw.u32("txBit43", dmsTxBit43);
  jw.endObject();
  jw.beginObject("alc");
  jw.boolean("alcValid", alcValid);
  jw.u32("alcRaw", alcRaw);
  jw.u32("alcAgeMs", alcAge);
  jw.boolean("lane239Valid", laneDecoded.valid);
  jw.u32("lane239AgeMs", laneAge);
  jw.u32("leftLaneExists", laneDecoded.valid ? (laneDecoded.leftLaneExists ? 1u : 0u) : 255u);
  jw.u32("rightLaneExists", laneDecoded.valid ? (laneDecoded.rightLaneExists ? 1u : 0u) : 255u);
  jw.u32("leftLineUsageRaw", laneDecoded.valid ? laneDecoded.leftLineUsage : 255u);
  jw.u32("rightLineUsageRaw", laneDecoded.valid ? laneDecoded.rightLineUsage : 255u);
  jw.u32("leftForkRaw", laneDecoded.valid ? laneDecoded.leftFork : 255u);
  jw.u32("rightForkRaw", laneDecoded.valid ? laneDecoded.rightFork : 255u);
  jw.endObject();
  jw.finish();
  return j;
}

// Lightweight HOME snapshot. The HOME page is polled at 250/500/1000 ms,
// so avoid building the full diagnostics payloads that are only needed inside
// feature/detail panels. This keeps visible HOME behavior unchanged while
// reducing transient String allocation, JSON serialization and Wi-Fi payload.
static String homeSnapshotToJson() {
  const uint32_t now = (uint32_t)millis();

  // Shared vehicle/AP/Summon state in one short stateMux snapshot.
  bool apActive, noaRaw, dasValid, parked, summon, aca, spr, tlssc;
  uint8_t dasState4;
  uint32_t sumTxOkLocal, sumTxFailLocal;
  portENTER_CRITICAL(&stateMux);
  apActive = gateAPActive;
  noaRaw = gateNOAActive;
  dasValid = dasAutopilotStateValid;
  dasState4 = dasAutopilotState4;
  parked = gateParked;
  summon = gateSummoning;
  aca = lastAca;
  spr = sprSeen;
  tlssc = tlsscEnabled;
  sumTxOkLocal = sumTxOk;
  sumTxFailLocal = sumTxFail;
  portEXIT_CRITICAL(&stateMux);

  // NAG HOME telemetry only.
  NagContext nagHomeCtx;
  portENTER_CRITICAL(&nagCtxMux); nagHomeCtx = nagCtx; portEXIT_CRITICAL(&nagCtxMux);
  uint32_t nagTxOkLocal, nagTxFailLocal, nagLastTxLocal, nagMaxGapLocal;
  portENTER_CRITICAL(&nagDiagMux);
  nagTxOkLocal = nagTxOk; nagTxFailLocal = nagTxFail;
  nagLastTxLocal = nagLastTxOkMs; nagMaxGapLocal = nagMaxTxGapMs;
  portEXIT_CRITICAL(&nagDiagMux);
  bool nagPauseZero;
  uint8_t nagModeHome;
  uint8_t nagStopBehaviorHome;
  portENTER_CRITICAL(&nagCfgMux);
  nagPauseZero = nagCfg.pauseAtZeroSpeed;
  nagModeHome = nagCfg.mode;
  nagStopBehaviorHome = nagModeHStopBehaviorValidPure(nagCfg.modeHStopBehavior)
      ? nagCfg.modeHStopBehavior : nagModeHDefaultStopBehaviorPure();
  portEXIT_CRITICAL(&nagCfgMux);
  const uint32_t nagSpeedAge = nagHomeCtx.lastVehicleSpeedMs ? (uint32_t)(now - nagHomeCtx.lastVehicleSpeedMs) : 999999UL;
  const bool nagSpeedFresh = nagHomeCtx.vehicleSpeedValid && nagHomeCtx.lastVehicleSpeedMs != 0 && nagSpeedAge <= NAG_SPEED_FRESH_MS;
  bool nagHumanPaused = false;
  if (nagModeHome == MODE_H) {
    nagHumanPaused = modeHRuntimeSnapshot().base.phase == MH_PAUSED_STOPPED;
  }
  const bool nagStoppedGate = nagPauseAtZeroBlocksPure(nagPauseZero, nagHomeCtx.vehicleSpeedValid, nagSpeedFresh, nagHomeCtx.vehicleSpeedRaw) || nagHumanPaused;
  const bool nagStopCarrierActive = nagModeHome == MODE_H && nagHumanPaused && nagStopBehaviorHome == H_STOP_STOCK_CARRIER;

  // Auto Blinker HOME telemetry only.
  bool blinkEnabled, blinkCancelPaused;
  AutoBlinkerNoaPhasePure blinkNoaPhase;
  uint32_t blinkDelayMsLocal, blinkRx249Local;
  uint32_t blinkNoaRemainingMs, blinkNoaExitRemainingMs;
  portENTER_CRITICAL(&blinkAMux);
  blinkEnabled = blinkAEnabled;
  blinkDelayMsLocal = blinkADelayMs;
  blinkRx249Local = rx249;
  blinkNoaPhase = autoBlinkerNoaPhasePure(autoBlinkerNoaSessionState, now);
  blinkNoaRemainingMs = autoBlinkerNoaRemainingMsPure(
      autoBlinkerNoaSessionState, now);
  blinkNoaExitRemainingMs = autoBlinkerNoaExitRemainingMsPure(
      autoBlinkerNoaSessionState, now);
  blinkCancelPaused = autoBlinkerPauseActivePure(
      autoBlinkerCancelPauseState, now);
  portEXIT_CRITICAL(&blinkAMux);
  const bool noaActive = dasValid && noaRaw;

  // S3XY HOME telemetry only; no device registry JSON or diagnostics. Snapshot
  // the three-device registry in one short lock instead of taking separate
  // locks for master/registered/connected counts every HOME poll.
  bool btEnabled;
  uint8_t s3Paired = 0, s3Connected = 0;
  portENTER_CRITICAL(&s3xyMux);
  btEnabled = s3xyBluetoothEnabled;
  for (uint8_t i = 0; i < S3XY_MAX_DEVICES; i++) {
    if (!s3xyDevices[i].used) continue;
    s3Paired++;
    if (s3xyDevices[i].connected) s3Connected++;
  }
  portEXIT_CRITICAL(&s3xyMux);
  uint32_t ulcTxOkLocal, ulcTxFailLocal;
  portENTER_CRITICAL(&ulcSnoozeMux);
  ulcTxOkLocal = ulcSnoozeTxOk;
  ulcTxFailLocal = ulcSnoozeTxFail;
  portEXIT_CRITICAL(&ulcSnoozeMux);

  // R79 HOME telemetry only.
  uint8_t r79Smart;
  bool r79LastTxValidLocal;
  uint32_t r79TxOkLocal, r79TxFailLocal, r79LastTxMsLocal;
  portENTER_CRITICAL(&r79LabMux);
  r79Smart = r79Bit18Policy;
  r79LastTxValidLocal = r79LabLastTxValid;
  r79TxOkLocal = r79LabTxOk;
  r79TxFailLocal = r79LabTxFail;
  r79LastTxMsLocal = r79LabLastTxMs;
  portEXIT_CRITICAL(&r79LabMux);
  const R79RuntimeStatus r79RuntimeLocal = r79RuntimeStatusSnapshot(now);
  const char *r79TxReasonLocal = r79RuntimeReasonNameForUi(r79RuntimeLocal);

  uint8_t alcModeLocal;
  portENTER_CRITICAL(&lab3f8Mux); alcModeLocal = lab3f8AlcMode; portEXIT_CRITICAL(&lab3f8Mux);

  const CanTrafficUiSnapshot traffic = canTrafficUiSnapshot();
  twai_status_info_t twaiHome = {};
  const bool twaiHomeOk = twai_get_status_info(&twaiHome) == ESP_OK;

  String j;
  j.reserve(1550);
  JsonWriterArduino jw(j);
  jw.beginObject("nag");
  jw.fixed("torque", (int32_t)nagRealTorqueCenti, 2u);
  jw.u32("ho", nagRealHo);
  jw.fixed("injNm", (int32_t)nagLastInjectedCenti, 2u);
  jw.u32("injHo", nagLastInjectedHo);
  jw.u32("rx", nagRxFrames);
  jw.u32("txOk", nagTxOkLocal);
  jw.u32("txFail", nagTxFailLocal);
  jw.u32("lastTxAgeMs", nagLastTxLocal ? now - nagLastTxLocal : 999999UL);
  jw.u32("maxTxGapMs", nagMaxGapLocal);
  jw.boolean("stoppedGate", nagStoppedGate);
  jw.boolean("stopCarrierActive", nagStopCarrierActive);
  jw.boolean("apActive", dasValid && apActive);
  jw.i32("canAState", (int32_t)mcpState);
  jw.endObject();

  jw.beginObject("blink");
  jw.boolean("enabled", blinkEnabled);
  jw.u32("delayMs", blinkDelayMsLocal);
  jw.boolean("noaActive", noaActive);
  jw.u32("noaSessionState", (uint32_t)blinkNoaPhase);
  jw.string("noaSessionStateName",
            autoBlinkerNoaSessionStateName(blinkNoaPhase));
  jw.u32("noaStabilizationRemainingMs", blinkNoaRemainingMs);
  jw.u32("noaExitRemainingMs", blinkNoaExitRemainingMs);
  jw.boolean("cancelPaused", blinkCancelPaused);
  jw.boolean("dasStateValid", dasValid);
  jw.u32("dasState", dasState4);
  jw.u32("rx249", blinkRx249Local);
  jw.endObject();

  jw.beginObject("summon");
  jw.boolean("tlssc", tlssc);
  jw.boolean("sessionActive", summon);
  jw.boolean("loadSheddingActive", summon);
  jw.boolean("parked", parked);
  jw.boolean("aca", aca);
  jw.boolean("spr", spr);
  jw.u32("txQueueNow", twaiTxQueueNow);
  jw.u32("txQueueMax", twaiTxQueueMax);
  jw.u32("txOk", sumTxOkLocal);
  jw.u32("txFail", sumTxFailLocal);
  jw.i32("canState", twaiHomeOk ? (int32_t)twaiHome.state : -1);
  jw.string("canStateName", twaiHomeOk ? twaiStateName(twaiHome.state) : "UNAVAILABLE");
  jw.endObject();

  jw.beginObject("s3xy");
  jw.boolean("bluetoothEnabled", btEnabled);
  jw.u32("pairedCount", s3Paired);
  jw.u32("connectedCount", s3Connected);
  jw.u32("ulcTxOk", ulcTxOkLocal);
  jw.u32("ulcTxFail", ulcTxFailLocal);
  jw.endObject();

  jw.beginObject("cantraffic");
  writeCanAStartupDiagnostics(jw);
  jw.boolean("mcpTrafficSeen", traffic.mcpSeen);
  jw.boolean("mcpTrafficOnline", traffic.mcpOnline);
  jw.u32("mcpTrafficAgeMs", traffic.mcpAgeMs);
  jw.boolean("twaiTrafficSeen", traffic.twaiSeen);
  jw.boolean("twaiTrafficOnline", traffic.twaiOnline);
  jw.u32("twaiTrafficAgeMs", traffic.twaiAgeMs);
  jw.endObject();

  jw.beginObject("r79");
  jw.u32("smartMode", r79Smart);
  jw.string("txState", r79RuntimeStateName(r79RuntimeLocal.state));
  jw.u32("apWaitRemainingMs", r79RuntimeLocal.apGate.remainingMs);
  jw.string("apGateReason", r79ApGateReasonName(r79RuntimeLocal.apGate.reason));
  jw.string("txReason", r79TxReasonLocal);
  jw.boolean("txEnabled", r79RuntimeLocal.state == R79_TX_STATE_ACTIVE);
  jw.boolean("manualSuppressed", r79RuntimeLocal.decision.manualSuppressed);
  jw.u32("gearRaw", r79RuntimeLocal.gearRaw);
  jw.string("gearName", r79RuntimeLocal.gearValid ? r79GearName(r79RuntimeLocal.gearRaw) : "UNKNOWN");
  jw.u32("dasState", r79RuntimeLocal.dasState4);
  jw.boolean("dasStateValid", r79RuntimeLocal.dasValid);
  jw.boolean("summonSessionActive", r79RuntimeLocal.summonSessionActive);
  jw.boolean("remoteStartupEvidence", r79RuntimeLocal.remoteStartupEvidence);
  jw.boolean("manualLatchActive", r79RuntimeLocal.manualLatchActive);
  jw.u32("txOk", r79TxOkLocal);
  jw.u32("txFail", r79TxFailLocal);
  jw.boolean("lastTxValid", r79LastTxValidLocal);
  jw.u32("lastTxAgeMs", r79LastTxMsLocal ? now - r79LastTxMsLocal : 999999UL);
  jw.endObject();

  jw.beginObject("lab3f8");
  jw.u32("alcMode", alcModeLocal);
  jw.endObject();
  jw.finish();
  return j;
}

static bool snapshotGroupRequested(const String &groups, const char *name) {
  if (!name || !name[0]) return false;
  if (groups == "all") return true;
  const int len = (int)groups.length();
  const int nameLen = (int)strlen(name);
  int pos = 0;
  while ((pos = groups.indexOf(name, pos)) >= 0) {
    const int end = pos + nameLen;
    const bool leftOk = (pos == 0) || groups.charAt(pos - 1) == ',';
    const bool rightOk = (end == len) || groups.charAt(end) == ',';
    if (leftOk && rightOk) return true;
    pos = end;
  }
  return false;
}

static void snapshotSendGroup(bool &first, const char *name, const String &payload) {
  if (!first) server.sendContent(",");
  server.sendContent("\"");
  server.sendContent(name);
  server.sendContent("\":");
  server.sendContent(payload);
  first = false;
}

using SnapshotJsonBuilder = String (*)();
struct SnapshotGroupSpec {
  const char *name;
  SnapshotJsonBuilder build;
};

static const SnapshotGroupSpec SNAPSHOT_GROUP_SPECS[] = {
  {"nag", nagStatsToJson},
  {"blink", blinkAStatsToJson},
  {"das", dasTelemetryStatsToJson},
  {"summon", summonStatsToJson},
  {"s3xy", s3xyStatsToJson},
  {"system", systemStatsToJson},
  {"cantraffic", canTrafficStatsToJson},
  {"ulc", ulcStatsToJson},
  {"r79", r79StatsToJson},
  {"researchcapture", researchCaptureStatsToJson},
};
static constexpr size_t SNAPSHOT_GROUP_SPEC_COUNT = sizeof(SNAPSHOT_GROUP_SPECS) / sizeof(SNAPSHOT_GROUP_SPECS[0]);

static void httpSnapshot() {
  String groups;
  groups.reserve(80);
  groups = server.hasArg("groups") ? server.arg("groups") : "home";
  if (groups == "home-fast") {
    const bool includeSlow = server.hasArg("slow") && server.arg("slow") == "1";
    server.sendHeader("Cache-Control", "no-store");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "application/json", "");
    server.sendContent("{\"fast\":");
    server.sendContent(homeFastSnapshotToJson());
    if (includeSlow) { server.sendContent(",\"slow\":"); server.sendContent(homeSlowSnapshotToJson()); }
    server.sendContent("}");
    server.sendContent("");
    return;
  }
  if (groups == "lab-lite") {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", labLiteSnapshotToJson());
    return;
  }
  if (groups == "settings-lite") {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", settingsLiteSnapshotToJson());
    return;
  }
  if (groups == "heartbeat") {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (groups == "home-lite") {
    // Backward compatibility for cached v3.3b4 dashboards.
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", homeSnapshotToJson());
    return;
  }
  if (groups == "home") groups = "nag,blink,summon,s3xy,cantraffic,r79,lab3f8";
  else if (groups == "lab") groups = "lab3f8,r79,researchcapture";
  else if (groups == "settings") groups = "system,s3xy,lab3f8";

  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  server.sendContent("{");
  bool first = true;
  for (size_t i = 0; i < SNAPSHOT_GROUP_SPEC_COUNT; ++i) {
    const SnapshotGroupSpec &spec = SNAPSHOT_GROUP_SPECS[i];
    if (snapshotGroupRequested(groups, spec.name)) snapshotSendGroup(first, spec.name, spec.build());
  }
  server.sendContent("}");
  server.sendContent("");
}

// Reset only diagnostic/session counters. No NVS/configuration, live feature state,
// CAN liveness timestamps, or mcpRxCount warmup state is modified.
static bool resetRuntimeStats() {
  const bool durableCleared = canBusOffPersistenceClear();
  if (!durableCleared) return false;
  nagRxFrames = 0;
  nagEchoCount = 0;
  mcpTxOk = 0;
  mcpTxFail = 0;
  mcpRxOverflowReset();
  nagEchoLatUs = 0;
  portENTER_CRITICAL(&nagDiagMux);
  nagTxOk=nagTxFail=0; nagSkipDisabled=nagSkipBootDelay=nagSkipWarmup=nagSkipSelfFrame=0;
  nagSkipHandsOn=nagSkipApInvalid=nagSkipApInactive=nagSkipDecision=nagSkipStopped=nagSkipSpeedStale=0; nagSkipApAborting=nagSkipDriverTorque=nagStopCarrierTxOk=0;
  nagBlockMutex=nagBlockMcpNotReady=nagBlockEpoch=nagBlockFreshMask=nagBlockInvalidMsg=nagSendError=0;
  nagLastTxOkMs=nagMaxTxGapMs=nagSessionTxOk=0; nagSessionStartMs=0;
  nagLastSkipReason=NAG_SKIP_NONE; nagLastSkipMs=0; nagLastTxBlockReason=MCP_TX_OK; nagLastTxBlockMs=0;
  portEXIT_CRITICAL(&nagDiagMux);

  portENTER_CRITICAL(&stateMux);
  sumTxOk = 0;
  sumTxFail = 0;
  sumRx280 = 0;
  sumRx390 = 0;
  sumRx921 = 0;
  sumRx1016 = 0;
  summonConfirmedGearTransitions = 0;
  portEXIT_CRITICAL(&stateMux);

  portENTER_CRITICAL(&r79LabMux);
  r79LabTxOk = 0;
  r79LabTxFail = 0;
  r79LabPeriodicTxOk = 0;
  r79LabPeriodicTxFail = 0;
  r79RetryScheduled = 0;
  r79RetryTxOk = 0;
  r79RetryTxFail = 0;
  r79RetryExhausted = 0;
  r79LastRetryMs = 0;
  r79EmergencyQueueFlushCount = 0;
  r79FlushTriggeredRetryOk = 0;
  r79FlushTriggeredRetryFail = 0;
  r79LabBit43Rx0 = 0;
  r79LabBit43Rx1 = 0;
  r79LabBit43Changes = 0;
  r79DmsOnlyTxOk = 0;
  r79DmsOnlyTxFail = 0;
  r79DmsOnlyBlockedByR79 = 0;
  r79QuietArmCount = 0;
  r79QuietFireCount = 0;
  r79QuietGuardSkip = 0;
  r79FixedQuietState = {};
  r79FastEchoAttempts = 0;
  r79FastEchoTxOk = 0;
  r79FastEchoTxFail = 0;
  portEXIT_CRITICAL(&r79LabMux);

  portENTER_CRITICAL(&blinkAMux);
  rx249 = 0;
  blkATxOk = 0;
  blkATxFail = 0;
  blinkerTxRequestCount = 0;
  blinkerTxBlockedCount = 0;
  blinkerTxLastDir = 0;
  blinkerTxLastSource = BLINKER_TX_SOURCE_NONE_PURE;
  blinkerTxLastResult = 0;
  autoRetryCount = 0;
  portEXIT_CRITICAL(&blinkAMux);
  portENTER_CRITICAL(&driverWindowLabMux);
  driverWindowLabRequests = 0;
  driverWindowLabCompleted = 0;
  driverWindowLabTxOk = 0;
  driverWindowLabTxFail = 0;
  driverWindowLabBlocked = 0;
  driverWindowLabLastTxValid = false;
  driverWindowLabLastTxMs = 0;
  driverWindowLabLastResult = DRIVER_WINDOW_RESULT_IDLE;
  memset(driverWindowLabLastTxRaw, 0, sizeof(driverWindowLabLastTxRaw));
  portEXIT_CRITICAL(&driverWindowLabMux);
  tsl9InputResetCounters();
  visualDebugRxCount = 0;

  portENTER_CRITICAL(&lab3f8Mux);
  lab3f8TxOk = 0;
  lab3f8TxFail = 0;
  lab3f8GateBlocked = 0;
  ulcOffHighwayTxOk = ulcOffHighwayTxFail = ulcOffHighwayGateBlocked = 0;
  ulcOffHighwayLastTxValid = false;
  ulcOffHighwayLastTxMs = 0;
  ulcNoConfirmTxOk = 0;
  ulcNoConfirmTxFail = 0;
  ulcNoConfirmTxBOk = ulcNoConfirmTxBFail = 0;
  ulcNoConfirmGateBlocked = 0;
  ulcNoConfirmGateBlockedB = 0;
  ulcNoConfirmLastTxValid = false;
  ulcNoConfirmLastTxMs = 0;
  lab3f8CanBRx = 0;
  lab3f8CanBValid = false;
  lab3f8CanBLastMs = 0;
  lab3f8CanBPeriodMs = 0;
  portEXIT_CRITICAL(&lab3f8Mux);
  portENTER_CRITICAL(&autoLc293Mux);
  uiAutoLaneChangeRxA = uiAutoLaneChangeRxB = 0;
  uiAutoLaneChangeTxAOk = uiAutoLaneChangeTxAFail = 0;
  uiAutoLaneChangeTxBOk = uiAutoLaneChangeTxBFail = 0;
  uiAutoLaneChangeGateBlockedA = uiAutoLaneChangeGateBlockedB = 0;
  uiAutoLaneChangeLastTxValid = false;
  uiAutoLaneChangeLastTxMs = 0;
  portEXIT_CRITICAL(&autoLc293Mux);

  portENTER_CRITICAL(&countryOverrideMux);
  countryOverrideRx238 = 0;
  countryOverrideRx7ffA = countryOverrideRx7ffB = 0;
  countryOverrideBlocked = 0;
  countryOverrideTxOk = countryOverrideTxFail = 0;
  countryOverrideLastValid = false;
  countryOverrideLastResult = 0;
  countryOverrideLastMs = 0;
  portEXIT_CRITICAL(&countryOverrideMux);


  portENTER_CRITICAL(&roadContextMux);
  tlsscHighwayGateBlockedCount = 0;
  tlsscHighwayTransitions = 0;
  portEXIT_CRITICAL(&roadContextMux);

  twaiReadQueueStatus();
  twaiTxQueueMax = twaiTxQueueNow;
  twaiRxQueueMax = twaiRxQueueNow;
  twaiNonSummonShed = 0;
  twaiParkSoftShed = 0;
  twaiReadyShed = 0;
  twaiActiveShed = 0;

  portENTER_CRITICAL(&canRecoveryMux);
  canHardReinitCount = 0;
  canHardReinitFailCount = 0;
  canRecoverySleepCount = 0;
  canRecoveryWakeCount = 0;
  canLastHardReinitReason = CAN_SUP_NONE;
  canPendingHardDiagReason = CAN_REC_NONE;
  canLastHardDiagReason = CAN_REC_NONE;
  canTaskHeartbeatLastCause = CAN_TASK_HEARTBEAT_NONE;
  canTaskHeartbeatLastAgeAms = 0;
  canTaskHeartbeatLastAgeBms = 0;
  canTaskHeartbeatTimeoutCountA = 0;
  canTaskHeartbeatTimeoutCountB = 0;
  canTaskHeartbeatTimeoutCountBoth = 0;
  canTaskHeartbeatLastSnapshotA = {};
  canTaskHeartbeatLastSnapshotB = {};
  canTwaiBusOffCount = 0;
  canTwaiStoppedCount = 0;
  canTwaiLocalRecoveryStartCount = 0;
  canTwaiRecoveryStartFailCount = 0;
  canTwaiRestartOkCount = 0;
  canTwaiRestartFailCount = 0;
  canTwaiLastEventReason = CAN_REC_NONE;
  canTwaiLastEventMs = 0;
  canBLastRxGapMs = 0;
  canBMaxRxGapMs = 0;
  canTwaiLastBusOffSnapshot = {};
  canTwaiErrorAlertWindow = {};
  canTwaiBusOffAlertEvidence = {};
  portEXIT_CRITICAL(&canRecoveryMux);
  canTaskDiagnosticsResetPure(canTaskMcpDiagnostics);
  canTaskDiagnosticsResetPure(canTaskTwaiDiagnostics);
  canARxDiagnosticsResetPure(canARxDiagnostics);
  canATraceReset();
  canBTraceReset();

  runtimeStatsResetCount++;
  runtimeStatsLastResetMs = (uint32_t)millis();
  return true;
}

static void httpResetRuntimeStats() {
  if (!resetRuntimeStats()) {
    server.send(500, "application/json",
                "{\"ok\":false,\"error\":\"bus-off-persistence-clear-failed\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true,\"action\":\"runtime-stats-reset\"}");
}

static bool wifiStartForBoot() {
  T2CAN_SERIAL_PRINTLN("WiFi: Starting AP...");
  // How long the radio may stay visible after this power-on. Loaded before the
  // AP comes up so the window is already known when the first client joins.
  wifiBootWindowLoad();
  if (!wifiBootWindowService()) return false;
  // AP-first: never wipe the radio before bringing the dashboard AP up. The
  // uplink is optional and is queued only after the AP answers, so a missing
  // car hotspot cannot delay or hide the dashboard after a power-up.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_AP_STA);
  wifiStaForceNoSleep();
  delay(100);
  String ssid, password;
  wifiApLoadConfig(ssid, password);
  // Start the AP on the channel the uplink used last time, so both the radio
  // and the phone's cached channel match from the first beacon.
  wifiApLoadChannel();
  uint8_t apAttempts = 0;
  while (!wifiApActivate(ssid, password, true)) {
    if (!wifiBootWindowService()) return false;
    T2CAN_SERIAL_PRINTLN("WiFi: Failed to start AP, retrying...");
    // Re-creating the AP on a radio that failed to start is not always enough.
    // Cycle the driver once in a while, but never reboot: a unit that cannot
    // raise its AP must not turn into a reboot loop with no way in.
    if (++apAttempts % 5u == 0u) {
      T2CAN_SERIAL_PRINTLN("WiFi: cycling radio after repeated AP start failures");
      WiFi.mode(WIFI_OFF);
      vTaskDelay(pdMS_TO_TICKS(500));
      if (!wifiBootWindowService()) return false;
      WiFi.mode(WIFI_AP_STA);
      vTaskDelay(pdMS_TO_TICKS(500));
    }
    for (uint8_t wait = 0; wait < 3; ++wait) {
      vTaskDelay(pdMS_TO_TICKS(1000));
      if (!wifiBootWindowService()) return false;
    }
  }
  if (!wifiBootWindowService()) return false;
#if T2CAN_SERIAL_DIAGNOSTICS
  IPAddress ip = WiFi.softAPIP();
#endif
  // Bring up the optional uplink only after the AP is answering. A slow or
  // wrong STA join therefore never delays the dashboard.
  wifiStaLoadConfig();
  wifiStaBegin();
  // DNS lure for the dashboard AP: joining T2CAN-XXXX pops the panel instead
  // of leaving the phone on a dead network.
  captivePortalStart();
  bootCaptureMarkOnce(&bootCapWifiReadyMs);
#if T2CAN_SERIAL_DIAGNOSTICS
  T2CAN_SERIAL_PRINTF("AP: SSID=%s IP=%s\n", wifiApActiveSsid.c_str(), ip.toString().c_str());
  if (wifiStaEnabled) {
    T2CAN_SERIAL_PRINTF("STA: configured SSID=%s\n", wifiStaActiveSsid.c_str());
  }
#endif

  return true;
}

static void webTask(void *arg) {
  const bool wifiStarted = wifiStartForBoot();
  server.on("/", HTTP_GET, httpRoot);
  server.on("/apple-touch-icon.png", HTTP_GET, httpAppleTouchIcon);
  server.on("/api/profile/status", HTTP_GET, httpProfileStatus);
  server.on("/api/profile/select", HTTP_POST, httpProfileSelect);
  server.on("/api/system/factory-reset", HTTP_POST, httpFactoryReset);
  server.on("/api/system/reset-nvs-keep-ble", HTTP_POST, httpResetNvsPreserveS3xyBle);
  server.on("/api/system/reboot", HTTP_POST, httpRebootT2Can);
  server.on("/api/wifi/status", HTTP_GET, httpWifiStatus);
  server.on("/api/wifi/scan", HTTP_GET, httpWifiScan);
  server.on("/api/wifi/apply", HTTP_POST, httpWifiApply);
  server.on("/api/wifi/sta/apply", HTTP_POST, httpWifiStaApply);
  server.on("/api/wifi/sta/clear", HTTP_POST, httpWifiStaClear);
  server.on("/api/wifi/sta/napt", HTTP_POST, httpWifiNaptApply);
  server.on("/api/wifi/ap/park", HTTP_POST, httpWifiApParkApply);
  server.on("/api/wifi/boot-window", HTTP_POST, httpWifiBootWindowApply);
  server.on("/api/fwupdate/status", HTTP_GET, httpFwUpdateStatus);
  server.on("/api/fwupdate/check", HTTP_POST, httpFwUpdateCheck);
  server.on("/api/fwupdate/auto", HTTP_POST, httpFwUpdateAuto);
  server.on("/api/fwupdate/install", HTTP_POST, httpFwUpdateInstall);
  server.on("/api/ota/status", HTTP_GET, httpOtaStatus);
  server.on("/update", HTTP_POST, httpOtaFinish, httpOtaUpload);
  server.onNotFound(httpNotFound);

  if (!vehicleProfileSetupMode && !vehicleProfileNvsError) {
    server.on("/api/snapshot", HTTP_GET, httpSnapshot);
    if (activeProfileNagSupported()) {
      server.on("/api/nag/config", HTTP_GET, httpNagConfig);
      server.on("/api/nag/stats", HTTP_GET, httpNagStats);
      server.on("/api/nag/mode", HTTP_POST, httpNagSetMode);
    server.on("/api/nag/h-variant", HTTP_POST, httpNagSetHumanVariant);
      server.on("/api/nag/update", HTTP_POST, httpNagUpdate);
      server.on("/api/nag/reset", HTTP_POST, httpNagReset);
    }
    server.on("/api/driver-monitoring/config", HTTP_GET,
              httpDriverMonitoringControlConfig);
    server.on("/api/driver-monitoring/config", HTTP_POST,
              httpDriverMonitoringControlUpdate);
    server.on("/api/continuous-ap/config", HTTP_GET, httpContinuousApControlConfig);
    server.on("/api/continuous-ap/config", HTTP_POST, httpContinuousApControlUpdate);
    server.on("/api/isa-suppression/config", HTTP_GET,
              httpIsaSuppressionControlConfig);
    server.on("/api/isa-suppression/config", HTTP_POST,
              httpIsaSuppressionControlUpdate);
    server.on("/api/summon/stats", HTTP_GET, httpSummonStats);
    server.on("/api/summon/tlssc-enable", HTTP_POST, httpSummonTlsscEnable);
    server.on("/api/summon/tlssc-disable", HTTP_POST, httpSummonTlsscDisable);
    server.on("/api/summon/tlssc-highway-gate", HTTP_POST, httpSummonTlsscHighwayGate);
    server.on("/api/summon/tlssc-noa-block", HTTP_POST, httpSummonTlsscNoaBlock);
    server.on("/api/blinkA/stats", HTTP_GET, httpBlinkAStats);
    server.on("/api/blinkA/enable", HTTP_POST, httpBlinkAEnable);
    server.on("/api/blinkA/disable", HTTP_POST, httpBlinkADisable);
    server.on("/api/blinkA/delay", HTTP_POST, httpBlinkADelay);
    server.on("/api/blinkA/timing", HTTP_POST, httpBlinkATiming);
    server.on("/api/blinkA/tx-mode", HTTP_POST, httpBlinkATxMode);
    server.on("/api/lab/driver-window/stats", HTTP_GET, httpDriverWindowLabStats);
    server.on("/api/lab/driver-window/open", HTTP_POST, httpDriverWindowLabOpen);
    server.on("/api/features/status", HTTP_GET, httpFeatureStatus);
    server.on("/api/tlssc-replay/status", HTTP_GET, httpTlsscReplayStatus);
    server.on("/api/features/door-cancel", HTTP_POST, httpFeatureDoorCancel);
    server.on("/api/features/ap-drive-profile", HTTP_POST, httpFeatureApDriveProfile);
    server.on("/api/features/banned", HTTP_POST, httpFeatureBanned);
    server.on("/api/features/can-a-absent", HTTP_POST, httpFeatureCanAAbsent);
    server.on("/api/features/tlssc-restore", HTTP_POST, httpFeatureTlsscRestore);
    server.on("/api/features/preheat", HTTP_POST, httpFeaturePreheat);
    server.on("/api/preheat/stats", HTTP_GET, httpPreheatStats);
    server.on("/api/preheat/set", HTTP_POST, httpPreheatSet);
    server.on("/api/features/s3xy", HTTP_POST, httpFeatureS3xy);
    server.on("/api/das/stats", HTTP_GET, httpDasTelemetryStats);
    server.on("/api/r79/stats", HTTP_GET, httpR79Stats);
    server.on("/api/r79/update", HTTP_POST, httpR79Update);
    server.on("/api/r79/ap-control/stats", HTTP_GET, httpR79ApControlStats);
    server.on("/api/r79/ap-control/update", HTTP_POST, httpR79ApControlUpdate);
    server.on("/api/nag/h-profile/stats", HTTP_GET, httpNagHumanProfileStats);
    server.on("/api/nag/h-profile/update", HTTP_POST, httpNagHumanProfileUpdate);
    server.on("/api/nag/h-profile/reset", HTTP_POST, httpNagHumanProfileReset);
    server.on("/api/ulc/stats", HTTP_GET, httpUlcStats);
    server.on("/api/ulc/update", HTTP_POST, httpUlcUpdate);
    server.on("/api/lab/service-mode/stats", HTTP_GET, httpServiceModeStats);
    server.on("/api/lab/service-mode/send", HTTP_POST, httpServiceModeSend);
    server.on("/api/lab/fsd/stats", HTTP_GET, httpFsdLabStats);
    server.on("/api/lab/fsd/update", HTTP_POST, httpFsdLabUpdate);
    server.on("/api/lab/auto-lane-change/stats", HTTP_GET, httpAutoLaneChangeLabStats);
    server.on("/api/lab/auto-lane-change/update", HTTP_POST, httpAutoLaneChangeLabUpdate);
    server.on("/api/vision-control/stats", HTTP_GET, httpVisionControlStats);
    server.on("/api/vision-control/update", HTTP_POST, httpVisionControlUpdate);
    server.on("/api/lab/vision-control/stats", HTTP_GET, httpVisionControlStats);
    server.on("/api/lab/vision-control/update", HTTP_POST, httpVisionControlUpdate);
    server.on("/api/country/stats", HTTP_GET, httpCountryOverrideStats);
    server.on("/api/country/update", HTTP_POST, httpCountryOverrideUpdate);
    server.on("/api/lab/country/stats", HTTP_GET, httpCountryOverrideStats);
    server.on("/api/lab/country/update", HTTP_POST, httpCountryOverrideUpdate);
    server.on("/api/researchcapture/stats", HTTP_GET, httpResearchCaptureStats);
    server.on("/api/researchcapture/start", HTTP_POST, httpResearchCaptureStart);
    server.on("/api/researchcapture/labels", HTTP_POST, httpResearchCaptureLabels);
    server.on("/api/researchcapture/config", HTTP_POST, httpResearchCaptureConfig);
    server.on("/api/researchcapture/mode", HTTP_POST, httpResearchCaptureMode);
    server.on("/api/researchcapture/reset", HTTP_POST, httpResearchCaptureReset);
    server.on("/api/researchcapture/log.csv", HTTP_GET, httpResearchCaptureCsv);
    server.on("/api/drivermonitor/stats", HTTP_GET, httpDriverMonitorStats);
    server.on("/api/drivermonitor/start", HTTP_POST, httpDriverMonitorStart);
    server.on("/api/drivermonitor/reset", HTTP_POST, httpDriverMonitorReset);
    server.on("/api/drivermonitor/log.csv", HTTP_GET, httpDriverMonitorCsv);
    server.on("/api/pedalmap/stats", HTTP_GET, httpPedalMapStats);
    server.on("/api/pedalmap/set", HTTP_POST, httpPedalMapSet);
    server.on("/api/system/stats", HTTP_GET, httpSystemStats);
    server.on("/api/system/boot-capture.csv", HTTP_GET, httpBootCaptureCsv);
    server.on("/api/system/cana-tx.csv", HTTP_GET, httpCanATxTraceCsv);
    server.on("/api/system/canb-tx.csv", HTTP_GET, httpCanBTxTraceCsv);
    server.on("/api/system/reset-stats", HTTP_POST, httpResetRuntimeStats);
    server.on("/api/system/reinit-can", HTTP_POST, httpCanHardReinit);
    server.on("/api/system/reset-settings", HTTP_POST, httpResetFirmwareSettings);
    server.on("/api/s3xy/stats", HTTP_GET, httpS3xyStats);
    server.on("/api/s3xy/bluetooth-enable", HTTP_POST, httpS3xyBluetoothEnable);
    server.on("/api/s3xy/bluetooth-disable", HTTP_POST, httpS3xyBluetoothDisable);
    server.on("/api/s3xy/reset-all", HTTP_POST, httpS3xyResetAllBluetooth);
    server.on("/api/s3xy/scan", HTTP_POST, httpS3xyScan);
    server.on("/api/s3xy/pair", HTTP_POST, httpS3xyPair);
    server.on("/api/s3xy/device/connect", HTTP_POST, httpS3xyDeviceConnect);
    server.on("/api/s3xy/device/disconnect", HTTP_POST, httpS3xyDeviceDisconnect);
    server.on("/api/s3xy/device/forget", HTTP_POST, httpS3xyDeviceForget);
    server.on("/api/s3xy/device/handshake", HTTP_POST, httpS3xyDeviceHandshake);
    server.on("/api/s3xy/device/rename", HTTP_POST, httpS3xyDeviceRename);
    server.on("/api/s3xy/device/action", HTTP_POST, httpS3xyDeviceAction);
    server.on("/api/s3xy/device/auto", HTTP_POST, httpS3xyDeviceAuto);
    server.on("/api/s3xy/auto-enable", HTTP_POST, httpS3xyAutoEnable);
    server.on("/api/s3xy/auto-disable", HTTP_POST, httpS3xyAutoDisable);
    server.on("/api/s3xy/clear", HTTP_POST, httpS3xyClear);
    server.on("/api/s3xy/log.csv", HTTP_GET, httpS3xyLogCsv);
  }
  // A phone that leaves the hotspot without closing its socket used to hold a
  // send for the server's default 5 s ACK window, freezing the dashboard for
  // every other client. The WebServer waits are compile-time macros, so the
  // release build shortens them via -D (see Compile-T2CAN-Variants.ps1 and
  // tools/release.py). CAN runs on its own task and core, so this only bounds
  // dashboard latency, never frame timing.
  if (wifiStarted && wifiBootWindowService()) server.begin();

  uint32_t lastStaServiceMs = 0;
  uint32_t webLastPassMs = (uint32_t)millis();
  uint32_t webPassStartUs = (uint32_t)micros();
  for (;;) {
    uint32_t webStageUs[WEB_STAGE_COUNT] = {0, 0, 0, 0};
    webPassStartUs = (uint32_t)micros();
    uint32_t webStageMark = webPassStartUs;
    const auto webStageClose = [&](uint8_t stage) {
      const uint32_t nowUs = (uint32_t)micros();
      webStageUs[stage] += nowUs - webStageMark;
      webStageMark = nowUs;
    };
    if (wifiBootWindowService()) server.handleClient();
    webStageClose(WEB_STAGE_HTTP);
    if (wifiBootWindowService()) captivePortalService();
    webStageClose(WEB_STAGE_PORTAL);
    // One cheap check per pass; the actual join work is throttled internally.
    if ((uint32_t)(millis() - lastStaServiceMs) >= 1000u) {
      lastStaServiceMs = millis();
      wifiStaService();
      fwUpdateLoadConfig();
      // Optional daily check, deliberately off by default. The TLS handshake
      // can stretch a pass by a second, which is harmless for CAN but not
      // free; only units whose owner opted in pay for it. A finished download
      // reboots on a later pass so the HTTP response leaves the socket first.
      if (fwUpdateAutoEnabled && !otaInProgress && wifiWindowState == WifiWindowState::Open &&
          WiFi.status() == WL_CONNECTED &&
          (!fwUpdateLastCheckMs ||
           (uint32_t)(millis() - fwUpdateLastCheckMs) >= 86400000u)) {
        String ignored;
        fwUpdateLastOk = fwUpdateRunCheck(&ignored);
        fwUpdateLastError = ignored;
      }
      if (fwUpdateInstallState == FW_UPDATE_DONE) {
        fwUpdateInstallState = FW_UPDATE_COMMITTING;
        delay(500);
        restartT2CanSafely();
      }
      // The 0x331 replay cache lives in RAM in the CAN task and is only
      // flushed from this task. Flushing it here (not only when the dashboard
      // is open) is what makes the no-reboot feature survive a power cycle
      // with no phone connected. tlsNrPersistFrame() is a no-op once written.
      if (tlsNrFrameValid && !tlsNrPersisted) tlsNrPersistFrame();
    }
    webStageClose(WEB_STAGE_UPLINK);
    // Loop health: a pass that took longer than WEB_LOOP_SLOW_MS means
    // handleClient() blocked (a client that stopped reading mid-page, or a
    // long CSV export). CAN is on its own task and is not affected; this is
    // here so a "the dashboard was slow once" report can be checked instead
    // of argued about.
    const uint32_t webPassNow = (uint32_t)millis();
    const uint32_t webPassGap = webPassNow - webLastPassMs;
    webLastPassMs = webPassNow;
    webLoopLastGapMs = webPassGap;
    if (webPassGap > webLoopMaxGapMs) webLoopMaxGapMs = webPassGap;
    if (webPassGap >= WEB_LOOP_SLOW_MS) webLoopSlowCount++;
    // Attribute this pass to its slowest stage. webStageUs[IDLE] stays zero
    // here; the scheduler gap is folded in below so a pass delayed by another
    // task is not blamed on the HTTP handler.
    uint8_t slowestStage = WEB_STAGE_HTTP;
    for (uint8_t s = 1; s < WEB_STAGE_COUNT - 1u; s++) {
      if (webStageUs[s] > webStageUs[slowestStage]) slowestStage = s;
    }
    const uint32_t busyUs = webStageUs[WEB_STAGE_HTTP] + webStageUs[WEB_STAGE_PORTAL] +
                            webStageUs[WEB_STAGE_UPLINK] + webStageUs[WEB_STAGE_IDLE];
    const uint32_t passUs = (uint32_t)((uint32_t)micros() - webPassStartUs);
    if (passUs > busyUs) webStageUs[WEB_STAGE_IDLE] = passUs - busyUs;
    if (passUs > webLoopMaxGapUs) {
      webLoopMaxGapUs = passUs;
      webLoopMaxGapStage = webStageUs[WEB_STAGE_IDLE] > webStageUs[slowestStage]
          ? WEB_STAGE_IDLE : slowestStage;
    }
    for (uint8_t s = 0; s < WEB_STAGE_COUNT; s++) {
      if (webStageUs[s] > webLoopStageMaxUs[s]) webLoopStageMaxUs[s] = webStageUs[s];
      if (webStageUs[s] >= WEB_STAGE_SLOW_US) webLoopSlowStageCount[s]++;
    }
    webBeat++;
    vTaskDelay(1);
  }
}
