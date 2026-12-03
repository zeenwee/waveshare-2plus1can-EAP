// ─────────────────────────────────────────────────────────────
// TLSSC 0x331 补发（no-reboot）—— t2can 移植版
//
// 解决的问题
// ----------
// TLSSC Restore（vehicle_logic.h 的 doInjectTlsscRestore）只做「车发一帧、
// 我们改一帧」的旁路改写：收到车自己发的 0x331 DAS_autopilotConfig，把
// byte0 低 6 位改成 0x1B（SELF_DRIVING）再补发一份改过的。
//
// 但车机（MCU）只在自己启动时读一次 DAS 配置并锁存：若那一刻总线上还没有
// 被改过的 0x331，车机就锁存「封禁」，必须人工重启车机让它重读 —— 这就是
// 每轮上电/休眠唤醒都要捅一次的根因。
//
// 本模块做的事（与 P4 版 feifan_eap_norestart.h 一致，去掉 P4 专有依赖）：
//   1) 把「上一次成功补丁过的 0x331 载荷」缓存到 NVS（每上电周期最多写一次）。
//   2) 每次上电（CAN B 就绪）后开 60 秒窗口，10 Hz 把缓存帧补发回总线——
//      不等车先发。车机启动读配置时总线上已经有 SELF_DRIVING 的 0x331。
//   3) 车自己开始发 0x331（2 秒内有新鲜帧）立刻停手，回到原厂跟随模式。
//   4) 车辆休眠唤醒（0x331 长时间消失后重现）重新开窗，覆盖车机重读场景。
//
// 安全边界
// --------
//   · 只在「被封车辆 bannedCar + TLSSC 恢复 tlsscRestoreEnabled」都开时动作。
//   · 只走 CAN B（chassis / VH），与 0x331 原生路由一致。
//   · 单次持锁完成「读 epoch → 判屏障 → 发送」，消除两次拿锁的 epoch 竞态
//     （rebootfix 核心）；设 TLS_NR_REBOOTFIX=false 恢复旧行为做 A/B。
//   · 屏障只要求 VH fresh：0x331 只在 CAN B 上发，冷启动 CAN A 晚到不会
//     再让整个窗口被拒。设 TLS_NR_VH_ONLY_BARRIER=false 恢复双新鲜。
//   · Model Y L 不缓存、不补发（该模型 0x331 路由未验证）。
//   · CAN 任务绝不写 flash：NVS 落盘只由 Web 任务在状态轮询时做。
//   · 无缓存帧（首次使用）什么都不发，不做无依据的合成帧。
//   · 所有发送失败只计数，不阻断 CAN 任务。
//
// 本 t2can 版相对 P4 版去掉：独立开关/NVS 开关 key（默认随 TLSSC restore
// 开启）、灯光优先级让路（t2can 无灯光功能）、p4CanSendB（改用持锁 twai）。
// ─────────────────────────────────────────────────────────────
#pragma once

#define TLS_NR_NS      "t2can"     // NVS 命名空间
#define TLS_NR_KEY_HEX "331replay" // 缓存的 0x331 载荷（8 字节 hex）

#define TLS_NR_WINDOW_MS      60000u  // 每次上电/唤醒的补发窗口
#define TLS_NR_PERIOD_MS        100u  // 补发周期 = 10 Hz
#define TLS_NR_WAKE_FAST_MS    5000u  // 唤醒后的高频段长度
#define TLS_NR_WAKE_PERIOD_MS    50u  // 高频段补发周期 = 20 Hz
#define TLS_NR_MAX_FRAMES       600u  // 单次窗口最多补发帧数
// 本次上电周期的补发总上限：任何一次开窗都不能把它清零。
// 原实现里 tlsNrBurst 会在每次开窗时归零，于是「600 帧上限」这条保险
// 永远达不到；再加上让位判据同时失效，补发就变成了永不收尾的持续注入
// （实测 ~0.94 帧/秒）。这个绝对上限是最后一道兜底：即使前面的判据
// 全部失效，本次上电最多也只补 2400 帧（约 4 分钟 @10 Hz）。
#define TLS_NR_MAX_TOTAL_FRAMES 2400u
#define TLS_NR_STOCK_FRESH_MS  2000u  // 车自己在发：2 秒内有帧就让位
// 0x331 消失超过此值视为休眠唤醒。原值 15 s 太宽：车机唤醒后几秒内就重读 DAS，
// 而 15 s 内重现的 0x331 不会重开窗，那一轮要等下一个休眠周期才补得上。
#define TLS_NR_WAKE_GAP_MS     6000u
// 任意 CAN B 帧静默超过此值，恢复即视为整车唤醒，不必等 0x331 出现才判定。
#define TLS_NR_BUS_IDLE_MS     6000u

// rebootfix 总开关（默认开）。false 恢复旧两次拿锁 + 双新鲜屏障，做 A/B 对比。
static constexpr bool TLS_NR_REBOOTFIX = true;
static constexpr bool TLS_NR_VH_ONLY_BARRIER = true;
static constexpr uint8_t TLS_NR_TX_MASK =
    TLS_NR_VH_ONLY_BARRIER ? CAN_TX_FRESH_VH : CAN_TX_FRESH_BOTH;

// CAN 任务写缓存、Web 任务读缓存并落盘；短临界区取快照避免半更新帧。
static portMUX_TYPE tlsNrMux = portMUX_INITIALIZER_UNLOCKED;

static uint8_t tlsNrFrame[8] = {};
static volatile uint8_t tlsNrFrameLen = 0;
static volatile bool tlsNrFrameValid = false;
static volatile bool tlsNrPersisted = false;
static volatile uint32_t tlsNrStockRx = 0;
static volatile uint32_t tlsNrStockMs = 0;
static volatile uint32_t tlsNrReplayOk = 0;
static volatile uint32_t tlsNrReplayFail = 0;
static volatile uint32_t tlsNrReplayBusy = 0;
static volatile uint32_t tlsNrReplaySkip = 0;
static volatile uint32_t tlsNrGateReject = 0;
static volatile uint32_t tlsNrQueueBusy = 0;
static volatile uint32_t tlsNrYielded = 0;
static volatile uint32_t tlsNrFirstReplayMs = 0;
static volatile uint32_t tlsNrLastReplayMs = 0;
static volatile int16_t tlsNrLastErr = 0;
static volatile uint32_t tlsNrArmedMs = 0;
static volatile uint16_t tlsNrBurst = 0;
// 本次上电周期的补发总计数：只增不减，任何开窗都不能清零。
static volatile uint32_t tlsNrTotalFrames = 0;
// CAN 子系统内部恢复后暂停注入，等真正的总线级唤醒再开窗。
static volatile bool tlsNrSuppressed = false;
// 上一拍功能是否处于激活态：用于识别「刚刚从关闭切到开启」。
static volatile bool tlsNrWasActive = false;
static volatile uint32_t tlsNrInternalRecoveries = 0;
static volatile uint32_t tlsNrWakeRearms = 0;
// 总线静默锁存：进入静默时置位，静默结束后消费一次并重开窗。
static volatile bool tlsNrBusIdleLatched = false;
static volatile uint32_t tlsNrEpochSeen = 0;
static volatile uint32_t tlsNrWakeCountSeen = 0;
static volatile uint32_t tlsNrWakeRearmCount = 0;

// 本模块是否处于工作状态：被封车 + TLSSC 恢复 + 支持该特性 + CHASSIS 拓扑。
static inline bool tlsNrActive() {
  return bannedCar && tlsscRestoreEnabled &&
         activeProfileTlsscRestoreSupported() && activeCanBIsChassis();
}

// ── 开窗：一次上电 / 一次休眠唤醒都重新开始 60 s 补发窗口 ───────────
static void tlsNrArmWindow(const char *why, uint32_t now) {
  portENTER_CRITICAL(&tlsNrMux);
  tlsNrArmedMs = now ? now : 1u;
  tlsNrBurst = 0;
  tlsNrLastReplayMs = 0;
  // 注意：这里刻意「不再」把 tlsNrStockMs 清零。
  // 原实现在开窗时清零它，导致 tlsNrTick() 里的让位判据
  //   if (tlsNrStockMs && (now - tlsNrStockMs) < TLS_NR_STOCK_FRESH_MS)
  // 整个窗口都因为 tlsNrStockMs==0 而被跳过 —— 补发变成无条件抢占，
  // 车自己在发 0x331 时也照发不误。让位判据必须一直有效：
  // 车在发 → 读改重发那条路已经覆盖 → 不与真帧抢总线。
  // tlsNrTotalFrames 是本次上电的绝对上限，开窗也不清零。
  tlsNrSuppressed = false;
  if (tlsNrWakeRearms != UINT32_MAX) tlsNrWakeRearms++;
  tlsNrWakeRearmCount++;
  portEXIT_CRITICAL(&tlsNrMux);
  T2CAN_SERIAL_PRINTF("[TLSSC] replay window re-armed (%s) at %lu ms\n",
                      why, (unsigned long)now);
}

// ── 唤醒判定：总线级唤醒信号 ─────────────────────────────────────
//
// 原实现在这里把「tx epoch 变化」和「recovery wake count 变化」当成整车唤醒。
// 但这两个信号全部来自板子自己的 CAN 子系统硬重启：
//   invalidateCanTxStateForFullRecovery() → epoch++
//   canRecoveryWakeCount++                 → 恢复计数 +1
// 在 CAN A 是死线的情况下它每 11~15 秒变一次，于是窗口被不停重开，
// 而每次重开都把「让位判据」和「600 帧上限」清零 → 补发永不收尾。
//
// 现在：内部恢复不再是唤醒信号，而是「本窗口停手」——
// CAN 子系统刚整体恢复过，总线状态未知，此时不注入是更安全的选择；
// 等真正的总线级唤醒（总线静默后恢复 / 0x331 消失后重现）再开新窗。
static void tlsNrDetectWake(uint32_t now) {
  bool rearm = false;
  const char *why = nullptr;

  const uint32_t epoch = canTxEpochSnapshot();
  const uint32_t wakeCount = canRecoveryWakeCount;
  const bool epochChanged =
      (epoch != 0u && tlsNrEpochSeen != 0u && epoch != tlsNrEpochSeen);
  const bool recoveryChanged =
      (tlsNrWakeCountSeen != 0u && wakeCount != tlsNrWakeCountSeen);
  if (epoch != 0u) tlsNrEpochSeen = epoch;
  tlsNrWakeCountSeen = wakeCount;

  if (epochChanged || recoveryChanged) {
    portENTER_CRITICAL(&tlsNrMux);
    tlsNrSuppressed = true;
    tlsNrLastReplayMs = 0;
    portEXIT_CRITICAL(&tlsNrMux);
    tlsNrInternalRecoveries++;
    T2CAN_SERIAL_PRINTLN("[TLSSC] internal CAN recovery -> replay suppressed until next real wake");
    // 这里不 return：下面的总线静默判定必须继续跑，否则会漏掉「静默 → 恢复」
    // 这个唤醒沿（硬重启会把 lastCanBFrameMs 清零，那一拍的 gap 判据本来就失效）。
    // 若同一拍里真的检测到总线唤醒，armWindow 会解除抑制 —— 那是更真实的事件。
  }

  // 总线静默锁存：只在「静默结束」时触发一次，避免唤醒后每帧都重开窗。
  const uint32_t lastB = lastCanBFrameMs;
  if (lastB != 0u) {
    const uint32_t gap = (uint32_t)(now - lastB);
    if (gap > TLS_NR_BUS_IDLE_MS) {
      tlsNrBusIdleLatched = true;
    } else if (tlsNrBusIdleLatched) {
      tlsNrBusIdleLatched = false;
      rearm = true;
      why = "bus wake";
    }
  }

  if (rearm) tlsNrArmWindow(why ? why : "wake", now);
}

// ── NVS ───────────────────────────────────────────────────────
static void tlsNrLoad() {
  Preferences p;
  // 无论有没有缓存，都要把「唤醒计数基线」对齐到当前值，否则第一帧就会
  // 被当成一次唤醒而多开一个窗口。
  tlsNrWakeCountSeen = canRecoveryWakeCount;
  tlsNrEpochSeen = canTxEpochSnapshot();
  if (!p.begin(TLS_NR_NS, true)) return;
  String hex = p.getString(TLS_NR_KEY_HEX, "");
  p.end();

  if (hex.length() == 16) {
    bool ok = true;
    for (uint8_t i = 0; i < 8; i++) {
      const char hi = hex[i * 2], lo = hex[i * 2 + 1];
      auto nib = [](char c) -> int8_t {
        if (c >= '0' && c <= '9') return (int8_t)(c - '0');
        if (c >= 'a' && c <= 'f') return (int8_t)(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return (int8_t)(c - 'A' + 10);
        return -1;
      };
      const int8_t a = nib(hi), b = nib(lo);
      if (a < 0 || b < 0) { ok = false; break; }
      tlsNrFrame[i] = (uint8_t)((a << 4) | b);
    }
    // 只接受已打过 SELF_DRIVING 补丁的载荷（对齐作者 eapNrRecordValid）。
    if (ok && (tlsNrFrame[0] & 0x3FU) == 0x1BU) {
      tlsNrFrameLen = 8;
      tlsNrFrameValid = true;
    }
  }
  tlsNrPersisted = tlsNrFrameValid;  // 已从 NVS 读回，本轮不必再写
}

// 每上电周期最多写一次；只允许 Web 任务调用，CAN 任务绝不写 flash。
static void tlsNrPersistFrame() {
  if (tlsNrPersisted || !tlsNrFrameValid) return;
  uint8_t frame[8] = {};
  uint8_t len = 0;
  portENTER_CRITICAL(&tlsNrMux);
  if (tlsNrPersisted || !tlsNrFrameValid) { portEXIT_CRITICAL(&tlsNrMux); return; }
  len = tlsNrFrameLen > 8 ? 8 : tlsNrFrameLen;
  memcpy(frame, tlsNrFrame, 8);
  portEXIT_CRITICAL(&tlsNrMux);
  char hex[17];
  for (uint8_t i = 0; i < len; i++)
    snprintf(hex + i * 2, 3, "%02X", frame[i]);
  hex[len * 2] = '\0';
  Preferences p;
  if (!p.begin(TLS_NR_NS, false)) return;
  const size_t n = p.putString(TLS_NR_KEY_HEX, hex);
  p.end();
  if (n > 0) tlsNrPersisted = true;
}

// ── 车端 0x331 观察：记录「车确实在自己发」+ 缓存补丁后载荷 ──
// 由 can_runtime.h 的 CAN B 分发在 doInjectTlsscRestore 之后调用。
// 开关关着也缓存（只写 RAM），用户开启 TLSSC restore 时不会白等一轮上电。
static void tlsNrObserve331(const twai_message_t &f) {
  if (f.extd || f.rtr || f.data_length_code < 1) return;
  if (TLS_NR_REBOOTFIX && activeProfileIsYl()) return;  // YL 路由未验证，不缓存
  const uint32_t now = (uint32_t)millis();
  tlsNrStockRx++;
  // 休眠唤醒：0x331 长时间消失后重现 → 车机 MCU 重启并重读 DAS 配置；
  // t2can 设备没断过电，上电窗口早已过期，这里重新开窗。
  // 总线级的唤醒判定在 tlsNrTick() 里做；这里只补 0x331 自身的静默判据。
  if (tlsNrActive() && tlsNrFrameValid && tlsNrStockMs != 0 &&
      (uint32_t)(now - tlsNrStockMs) >= TLS_NR_WAKE_GAP_MS) {
    tlsNrArmWindow("0x331 gap", now);
  }
  tlsNrStockMs = now;
  // 只缓存要用的形状：byte0 高 2 位保留、低 6 位强制 SELF_DRIVING。
  uint8_t patched[8] = {};
  const uint8_t n = f.data_length_code > 8 ? 8 : f.data_length_code;
  for (uint8_t i = 0; i < n; i++) patched[i] = f.data[i];
  patched[0] = (uint8_t)((patched[0] & 0xC0U) | 0x1BU);
  bool changed = (tlsNrFrameLen != n) || !tlsNrFrameValid;
  for (uint8_t i = 0; i < n && !changed; i++)
    if (tlsNrFrame[i] != patched[i]) changed = true;
  if (changed) {
    portENTER_CRITICAL(&tlsNrMux);
    for (uint8_t i = 0; i < n; i++) tlsNrFrame[i] = patched[i];
    tlsNrFrameLen = n;
    tlsNrFrameValid = true;
    portEXIT_CRITICAL(&tlsNrMux);
    // RX 热路径绝不写 flash；落盘由 Web 任务 tlsNrStatusJson() 完成。
  }
}

// ── 持锁发送：一次拿锁完成「读 epoch → 判屏障 → twai_transmit」────
// 不复用 canTxTwaiTransmit（它内部会再拿一次锁，导致二次拿锁竞态）。
// 调用前必须已持有 canTxBarrierMutex。
static esp_err_t tlsNrTransmitLocked(const twai_message_t *msg) {
  const uint32_t epoch = canTxBarrierState.epoch;
  if (!twaiReady || !canTxPhysicalInputsReadyLocked() ||
      !canTxBarrierAllowsMaskedPure(canTxBarrierState, epoch, TLS_NR_TX_MASK))
    return ESP_ERR_INVALID_STATE;
  return twai_transmit(msg, 0);
}

// ── 周期性补发：由 CAN B 任务的 service 段调用 ─────────────────
static void tlsNrTick() {
  const bool active = tlsNrActive();
  const uint32_t now = (uint32_t)millis();
  // 唤醒判定在门控之外执行：用户关掉开关时也要跟上 epoch / 唤醒计数，
  // 否则下次开启会被当成一次「epoch 变化」而误开窗。
  tlsNrDetectWake(now);
  if (!active) {
    // 功能关闭时不保留抑制状态：下次打开按「上电」处理，开一个新窗口。
    tlsNrSuppressed = false;
    tlsNrWasActive = false;
    return;
  }
  if (!tlsNrWasActive) {
    // 刚从关闭切到开启：等同一次上电，开一个新的 60 s 窗口。
    tlsNrWasActive = true;
    tlsNrArmWindow("feature enabled", now);
  }
  if (!twaiReady || canTxAdministrativeHold || canUsbPassive()) return;

  // 首次上电：开第一个 60 s 窗口（文档的「每次上电补发」主场景）。
  // 这一步同时清掉抑制标志 —— 上电时 CAN 子系统尚未做过任何恢复。
  if (tlsNrArmedMs == 0) {
    tlsNrArmedMs = now ? now : 1u;
    tlsNrSuppressed = false;
  }
  // CAN 子系统刚整体恢复过：总线状态未知，本窗口不注入。
  if (tlsNrSuppressed) return;
  if ((uint32_t)(now - tlsNrArmedMs) > TLS_NR_WINDOW_MS) return;
  if (tlsNrBurst >= TLS_NR_MAX_FRAMES) return;
  // 本次上电的绝对上限：任何一次开窗都不能绕过它。
  if (tlsNrTotalFrames >= TLS_NR_MAX_TOTAL_FRAMES) return;
  if (!tlsNrFrameValid) { tlsNrReplaySkip++; return; }

  // 车自己在发 0x331 就让位：读改重发那条路已覆盖，不与真帧抢总线。
  if (tlsNrStockMs && (uint32_t)(now - tlsNrStockMs) < TLS_NR_STOCK_FRESH_MS) {
    tlsNrYielded++;
    return;
  }
  // 唤醒后前 5 秒用 20 Hz 抢占补发：车机重读 DAS 就发生在这几秒里，
  // 10 Hz 有可能整段错过。之后回落到 10 Hz，总帧数上限不变。
  const uint32_t period = ((uint32_t)(now - tlsNrArmedMs) < TLS_NR_WAKE_FAST_MS)
                              ? TLS_NR_WAKE_PERIOD_MS
                              : TLS_NR_PERIOD_MS;
  if (tlsNrLastReplayMs && (uint32_t)(now - tlsNrLastReplayMs) < period) return;
  if (TLS_NR_REBOOTFIX && activeProfileIsYl()) { tlsNrReplaySkip++; return; }

  twai_message_t out = {};
  out.identifier = 0x331;
  out.extd = 0;
  out.rtr = 0;
  out.data_length_code = tlsNrFrameLen;
  for (uint8_t i = 0; i < tlsNrFrameLen; i++) out.data[i] = tlsNrFrame[i];

  esp_err_t err;
  if (TLS_NR_REBOOTFIX) {
    if (!canTxBarrierMutex || xSemaphoreTake(canTxBarrierMutex, 0) != pdTRUE) {
      tlsNrReplayBusy++;
      tlsNrLastErr = (int16_t)ESP_ERR_TIMEOUT;
      return;
    }
    // 持锁一次完成；TLS_NR_TX_MASK 只要求 VH fresh。
    const bool barrierFresh = canTxBarrierAllowsMaskedPure(
        canTxBarrierState, canTxBarrierState.epoch, TLS_NR_TX_MASK);
    if (!barrierFresh) {
      tlsNrGateReject++;
      err = ESP_ERR_INVALID_STATE;
    } else {
      err = tlsNrTransmitLocked(&out);
    }
    xSemaphoreGive(canTxBarrierMutex);
  } else {
    // A/B 旧行为：两次拿锁 + 双新鲜屏障。
    const uint32_t epoch = canTxEpochSnapshot();
    err = canTxTwaiTransmit(&out, epoch);
  }
  tlsNrLastErr = (int16_t)err;
  if (err == ESP_ERR_TIMEOUT) {
    tlsNrReplayBusy++;
    tlsNrQueueBusy++;
    return;  // 不推进节流、不计入 burst，下个周期自然重试
  }
  tlsNrLastReplayMs = now ? now : 1u;
  tlsNrBurst++;
  tlsNrTotalFrames++;
  if (err == ESP_OK) {
    tlsNrReplayOk++;
    if (tlsNrFirstReplayMs == 0) tlsNrFirstReplayMs = tlsNrLastReplayMs;
  } else {
    tlsNrReplayFail++;
  }
}

// ── 状态 JSON（Web 任务调用；顺便完成 NVS 落盘）────────────────
static String tlsNrStatusJson() {
  tlsNrPersistFrame();  // 只在 Web 任务写 flash
  String j = "{";
  j += "\"active\":"; j += tlsNrActive() ? "true" : "false";
  j += ",\"banned\":"; j += bannedCar ? "true" : "false";
  j += ",\"restore\":"; j += tlsscRestoreEnabled ? "true" : "false";
  j += ",\"cacheValid\":"; j += tlsNrFrameValid ? "true" : "false";
  j += ",\"cacheLen\":"; j += String((unsigned)tlsNrFrameLen);
  j += ",\"stockRx\":"; j += String((unsigned long)tlsNrStockRx);
  j += ",\"replayOk\":"; j += String((unsigned long)tlsNrReplayOk);
  j += ",\"replayFail\":"; j += String((unsigned long)tlsNrReplayFail);
  j += ",\"replayBusy\":"; j += String((unsigned long)tlsNrReplayBusy);
  j += ",\"gateReject\":"; j += String((unsigned long)tlsNrGateReject);
  j += ",\"queueBusy\":"; j += String((unsigned long)tlsNrQueueBusy);
  j += ",\"yielded\":"; j += String((unsigned long)tlsNrYielded);
  j += ",\"firstReplayMs\":"; j += String((unsigned long)tlsNrFirstReplayMs);
  j += ",\"txMask\":"; j += String((unsigned)TLS_NR_TX_MASK);
  j += ",\"burst\":"; j += String((unsigned)tlsNrBurst);
  j += ",\"totalFrames\":"; j += String((unsigned long)tlsNrTotalFrames);
  j += ",\"maxTotalFrames\":"; j += String((unsigned)TLS_NR_MAX_TOTAL_FRAMES);
  j += ",\"maxWindowFrames\":"; j += String((unsigned)TLS_NR_MAX_FRAMES);
  j += ",\"suppressed\":"; j += tlsNrSuppressed ? "true" : "false";
  j += ",\"internalRecoveries\":"; j += String((unsigned long)tlsNrInternalRecoveries);
  j += ",\"wakeRearms\":"; j += String((unsigned long)tlsNrWakeRearms);
  j += ",\"wakeRearmCount\":"; j += String((unsigned long)tlsNrWakeRearmCount);
  j += ",\"busIdleLatched\":"; j += tlsNrBusIdleLatched ? "true" : "false";
  j += ",\"wakeFastPeriodMs\":"; j += String((unsigned)TLS_NR_WAKE_PERIOD_MS);
  j += ",\"wakeFastWindowMs\":"; j += String((unsigned)TLS_NR_WAKE_FAST_MS);
  j += ",\"wakeGapMs\":"; j += String((unsigned)TLS_NR_WAKE_GAP_MS);
  j += ",\"periodMs\":"; j += String((unsigned)TLS_NR_PERIOD_MS);
  j += ",\"lastErr\":"; j += String((int)tlsNrLastErr);
  j += ",\"rebootfix\":"; j += TLS_NR_REBOOTFIX ? "true" : "false";
  j += "}";
  return j;
}
