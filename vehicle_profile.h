#pragma once
#include <stdint.h>
#include "pin_config.h"
#include "ulc_compositor_pure.h"
#include "tsl9_hands_on_0x399_pure.h"

enum VehicleProfileId : uint8_t {
  VEHICLE_PROFILE_NONE = 0,
  VEHICLE_MODEL_YL = 1,
  VEHICLE_MODEL_Y_JUNIPER = 2,
  VEHICLE_MODEL_Y_LEGACY = 3,
  VEHICLE_MODEL_3_HIGHLAND = 4,
  VEHICLE_MODEL_3_LEGACY = 5,
  VEHICLE_MODEL_S_2017 = 6
};

// Shared wiring only; Model S has separate message IDs and stalk encoding.
static inline bool vehicleProfileUsesYlTopology(uint8_t id) {
  return id == VEHICLE_MODEL_YL || id == VEHICLE_MODEL_S_2017;
}

// Model S 2017: legacy STW_ACTN_RQ layout, physical ID 0x045 on CAN A.
// CRC matches all 15 distinct idle payloads in log-model s2.csv.
static inline uint8_t modelS2017StalkCrc(const uint8_t *data) {
  uint8_t crc = 0xFFu;
  for (uint8_t i = 0; i < 7; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (uint8_t)((crc << 1) ^ ((crc & 0x80u) ? 0x1Du : 0u));
  }
  return crc ^ 0xFFu;
}

static inline bool modelS2017StalkPrepare(const uint8_t *stock, uint8_t dlc,
                                         uint8_t counter, uint8_t direction,
                                         uint8_t *out) {
  if (!stock || !out || dlc != 8u || direction > 2u ||
      modelS2017StalkCrc(stock) != stock[7]) return false;
  for (uint8_t i = 0; i < 8; ++i) out[i] = stock[i];
  out[2] = (uint8_t)((out[2] & 0xFCu) | direction);
  out[6] = (uint8_t)((out[6] & 0x0Fu) | ((counter & 0x0Fu) << 4));
  out[7] = modelS2017StalkCrc(out);
  return true;
}

// Model S/X right wheel observed in hw2.5.csv: A 0x045 / B 0x238, DLC 8.
// Signed four-bit scroll delta at bits42..45: +1 = 0x04, -1 = 0x3C in byte5.
// Preserve each bus's own stock context; counter bits52..55, CRC in byte7.
static inline uint8_t modelSRightScrollCrc(const uint8_t *data) {
  return modelS2017StalkCrc(data);
}
static inline bool modelSRightScrollPrepare(const uint8_t *stock, uint8_t dlc,
                                            uint8_t counter, int8_t tick,
                                            uint8_t *out) {
  if (!stock || !out || dlc != 8u || (tick != 1 && tick != -1) ||
      modelSRightScrollCrc(stock) != stock[7]) return false;
  for (uint8_t i = 0; i < 8u; ++i) out[i] = stock[i];
  out[5] = (uint8_t)((out[5] & 0xC3u) | (tick > 0 ? 0x04u : 0x3Cu));
  out[6] = (uint8_t)((out[6] & 0x0Fu) | ((counter & 0x0Fu) << 4));
  out[7] = modelSRightScrollCrc(out);
  return true;
}

enum VehicleCanTopology : uint8_t {
  VEHICLE_TOPOLOGY_NONE = 0,
  VEHICLE_TOPOLOGY_YL_PARTY_VH = 1,
  VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS = 2,
  VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS = 3,
  // Single-bus Party: the only present controller is TWAI (CAN B) and it
  // carries Party. Used by boards whose CAN A slot does not exist
  // (Waveshare ESP32-S3-RS485-CAN). CAN A has no role in this topology.
  VEHICLE_TOPOLOGY_PARTY_ONLY = 4
};

// Which logical vehicle bus a physical CAN slot carries. This is the single
// source of truth for "who is on which wire": every feature gate is derived
// from a role comparison instead of a hard-coded slot name.
enum VehicleBusRole : uint8_t {
  VEHICLE_ROLE_NONE = 0,
  VEHICLE_ROLE_PARTY = 1,
  VEHICLE_ROLE_BODY = 2,
  VEHICLE_ROLE_CHASSIS = 3,
  VEHICLE_ROLE_VH = 4
};

enum TurnSignalVariant : uint8_t {
  TURN_SIGNAL_UNSET = 0,
  TURN_SIGNAL_STALK = 1,
  TURN_SIGNAL_STALKLESS = 2
};

struct VehicleProfileSpec {
  VehicleProfileId id;
  const char *name;
  VehicleCanTopology defaultTopology;
  TurnSignalVariant defaultTurn;
  bool tlsscRestoreSupported;
};

static inline const VehicleProfileSpec *vehicleProfileSpec(uint8_t id) {
  static const VehicleProfileSpec specs[] = {
    {VEHICLE_MODEL_S_2017, "Model S/X MCU2 HW3", VEHICLE_TOPOLOGY_YL_PARTY_VH, TURN_SIGNAL_STALK, true},
    {VEHICLE_MODEL_YL, "Model Y L", VEHICLE_TOPOLOGY_YL_PARTY_VH, TURN_SIGNAL_STALK, true},
    {VEHICLE_MODEL_Y_JUNIPER, "Model Y Juniper", VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS, TURN_SIGNAL_STALK, true},
    {VEHICLE_MODEL_Y_LEGACY, "Model Y Legacy", VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS, TURN_SIGNAL_STALK, true},
    {VEHICLE_MODEL_3_HIGHLAND, "Model 3 Highland", VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS, TURN_SIGNAL_UNSET, true},
    {VEHICLE_MODEL_3_LEGACY, "Model 3 Legacy", VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS, TURN_SIGNAL_STALK, true}
  };
  for (const auto &s : specs) if ((uint8_t)s.id == id) return &s;
  return nullptr;
}

static inline bool vehicleProfileValid(uint8_t id) {
  return vehicleProfileSpec(id) != nullptr;
}

static inline VehicleCanTopology vehicleProfileDefaultTopology(uint8_t id) {
  const VehicleProfileSpec *s = vehicleProfileSpec(id);
  return s ? s->defaultTopology : VEHICLE_TOPOLOGY_NONE;
}

// Which CAN controllers a topology needs. A topology that needs a controller
// the board does not have cannot be selected on that board.
static inline uint8_t vehicleProfileTopologyControllers(uint8_t topology) {
  switch (topology) {
    case VEHICLE_TOPOLOGY_YL_PARTY_VH:
    case VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS:
    case VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS:
      return CAN_CTRL_MCP | CAN_CTRL_TWAI;
    case VEHICLE_TOPOLOGY_PARTY_ONLY:
      return CAN_CTRL_TWAI;
    default:
      return 0u;
  }
}

// Vehicle × topology compatibility, independent of which board runs it.
// Kept separate from vehicleProfileTopologyValid() so the role table stays a
// pure, board-independent mapping that can be unit-tested everywhere.
static inline bool vehicleProfileTopologySemanticValid(uint8_t id, uint8_t topology) {
  if (!vehicleProfileValid(id)) return false;
  if (vehicleProfileUsesYlTopology(id))
    return topology == VEHICLE_TOPOLOGY_YL_PARTY_VH;
  return topology == VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS ||
         topology == VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS ||
         topology == VEHICLE_TOPOLOGY_PARTY_ONLY;
}

// A topology is valid on this board when the vehicle supports it AND the
// board actually owns every CAN controller the topology needs.
static inline bool vehicleProfileTopologyValid(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologySemanticValid(id, topology)) return false;
  return (vehicleProfileTopologyControllers(topology) & ~BOARD_CAN_CONTROLLERS) == 0u;
}

// The role each physical slot carries under a topology. CAN A / CAN B keep
// their physical meaning (A = MCP2515, B = TWAI); the role says what the
// resulting wire is on the car.
static inline VehicleBusRole vehicleProfileCanARole(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologySemanticValid(id, topology)) return VEHICLE_ROLE_NONE;
  switch (topology) {
    case VEHICLE_TOPOLOGY_YL_PARTY_VH:            return VEHICLE_ROLE_PARTY;
    case VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS:  return VEHICLE_ROLE_BODY;
    case VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS: return VEHICLE_ROLE_PARTY;
    case VEHICLE_TOPOLOGY_PARTY_ONLY:             return VEHICLE_ROLE_NONE;
    default: return VEHICLE_ROLE_NONE;
  }
}

static inline VehicleBusRole vehicleProfileCanBRole(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologySemanticValid(id, topology)) return VEHICLE_ROLE_NONE;
  switch (topology) {
    case VEHICLE_TOPOLOGY_YL_PARTY_VH:            return VEHICLE_ROLE_VH;
    case VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS:  return VEHICLE_ROLE_CHASSIS;
    case VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS: return VEHICLE_ROLE_CHASSIS;
    case VEHICLE_TOPOLOGY_PARTY_ONLY:             return VEHICLE_ROLE_PARTY;
    default: return VEHICLE_ROLE_NONE;
  }
}

// Default topology for the board that is actually flashed. A board without
// the MCP2515 can only run the single-bus Party topology, so it must not
// fall back to a topology that needs the controller it does not own.
static inline VehicleCanTopology vehicleProfileDefaultTopologyForBoard(uint8_t id) {
  if ((BOARD_CAN_CONTROLLERS & CAN_CTRL_MCP) == 0u &&
      vehicleProfileTopologySemanticValid(id, VEHICLE_TOPOLOGY_PARTY_ONLY))
    return VEHICLE_TOPOLOGY_PARTY_ONLY;
  return vehicleProfileDefaultTopology(id);
}

// Compatibility helper: this is the legacy/default topology for a model, not
// the selected runtime topology. Runtime code should use activeVehicleTopology.

static inline TurnSignalVariant vehicleProfileDefaultTurn(uint8_t id) {
  const VehicleProfileSpec *s = vehicleProfileSpec(id);
  return s ? s->defaultTurn : TURN_SIGNAL_UNSET;
}

static inline bool vehicleProfileCanAIsParty(uint8_t id, uint8_t topology) {
  return vehicleProfileCanARole(id, topology) == VEHICLE_ROLE_PARTY;
}

static inline bool vehicleProfileCanAIsBody(uint8_t id, uint8_t topology) {
  return vehicleProfileCanARole(id, topology) == VEHICLE_ROLE_BODY;
}

static inline bool vehicleProfileCanBIsChassis(uint8_t id, uint8_t topology) {
  return vehicleProfileCanBRole(id, topology) == VEHICLE_ROLE_CHASSIS;
}

// Party on the TWAI slot. The single-bus Party topology (PARTY_ONLY) puts the
// Party wire on CAN B, because CAN A does not exist on boards that use it.
static inline bool vehicleProfileCanBIsParty(uint8_t id, uint8_t topology) {
  return vehicleProfileCanBRole(id, topology) == VEHICLE_ROLE_PARTY;
}

// Party is reachable on either slot.
static inline bool vehicleProfileHasParty(uint8_t id, uint8_t topology) {
  return vehicleProfileCanAIsParty(id, topology) ||
         vehicleProfileCanBIsParty(id, topology);
}

// CAN B carries a Chassis-like bus: Chassis on the Standard layouts, the
// Model Y L Vehicle/Body "VH" wire on the YL layout. Every feature that
// injects on the chassis bus (EU Unlock, R79, ULC 0x3F8, TLSSC restore)
// needs this.
static inline bool vehicleProfileChassisLikeOnCanB(uint8_t id, uint8_t topology) {
  const VehicleBusRole role = vehicleProfileCanBRole(id, topology);
  return role == VEHICLE_ROLE_CHASSIS || role == VEHICLE_ROLE_VH;
}

static inline bool vehicleProfileTsl9InputSupported(uint8_t id, uint8_t topology) {
  return vehicleProfileTopologyValid(id, topology) &&
         (vehicleProfileUsesYlTopology(id) || vehicleProfileCanBIsChassis(id, topology));
}

// Standard Body+Chassis profiles use the Body CAN scroll control. Model YL
// and Standard Party+Chassis retain their existing CAN B routes.
static inline bool vehicleProfileTsl9InputOnBodyCanA(uint8_t id,
                                                     uint8_t topology) {
  return vehicleProfileCanAIsBody(id, topology);
}

static inline bool vehicleProfileNagTorqueSupported(uint8_t id, uint8_t topology) {
  // Party can sit on either slot: CAN A on the dual-CAN board, CAN B on the
  // single-bus Party topology.
  return vehicleProfileHasParty(id, topology);
}

// ISA owns a fixed DAS_status route independent of Nag method and Legacy route.
// YL uses Party CAN A; every valid Standard topology exposes Chassis CAN B.
static inline bool vehicleProfileIsaSuppressionSupported(uint8_t id,
                                                          uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  // Model Y L injects on Party CAN A; every Standard layout injects on
  // Chassis CAN B. A Party-only board has neither of those routes.
  if (vehicleProfileUsesYlTopology(id)) return vehicleProfileCanAIsParty(id, topology);
  return vehicleProfileCanBIsChassis(id, topology);
}

static inline bool vehicleProfileNagTsl9Supported(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  return vehicleProfileUsesYlTopology(id) || vehicleProfileCanAIsBody(id, topology);
}

// Only pre-refresh Legacy 3/Y uses the gateway-translated DAS_status 0x39B
// TSL9 route on Body CAN A. YL, Juniper, and Highland retain their proven
// 0x399 transports.
// An explicit Legacy-user selection; no automatic FSD/HW classification.
static inline bool vehicleProfileR79Hw3Supported(uint8_t id, uint8_t topology) {
  // The R79 transport rides the CAN B chassis bus.
  return vehicleProfileTopologyValid(id, topology) &&
         (id == VEHICLE_MODEL_Y_LEGACY || id == VEHICLE_MODEL_3_LEGACY) &&
         vehicleProfileChassisLikeOnCanB(id, topology);
}

static inline bool vehicleProfileLegacyTsl9RouteSelectable(
    uint8_t id, uint8_t topology) {
  return vehicleProfileCanAIsBody(id, topology) &&
         (id == VEHICLE_MODEL_Y_LEGACY || id == VEHICLE_MODEL_3_LEGACY);
}

static inline bool vehicleProfileNagTsl9OnBody39B(
    uint8_t id, uint8_t topology, uint8_t legacyRoute) {
  return vehicleProfileLegacyTsl9RouteSelectable(id, topology) &&
      tsl9LegacyRouteSanitizePure(legacyRoute) ==
          TSL9_LEGACY_ROUTE_BODY_39B_PURE;
}

// Compatibility/default policy for older pure callers.
static inline bool vehicleProfileNagTsl9OnBody39B(uint8_t id,
                                                   uint8_t topology) {
  return vehicleProfileNagTsl9OnBody39B(
      id, topology, TSL9_LEGACY_ROUTE_DEFAULT_PURE);
}

static inline bool vehicleProfileNagSupported(uint8_t id, uint8_t topology) {
  return vehicleProfileNagTorqueSupported(id, topology) ||
         vehicleProfileNagTsl9Supported(id, topology);
}

static inline bool vehicleProfileAdvancedEapSupported(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  // YL keeps its existing Party+VH split-bus implementation. Standard 3/Y
  // requires Body CAN on CAN A for Advanced EAP/Auto Blinker.
  return vehicleProfileUsesYlTopology(id) || topology == VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS;
}

static inline bool vehicleProfileEuUnlockSupported(uint8_t id, uint8_t topology) {
  // Current Universal v3.2 hotfix EU Unlock/Summon-R79 path is available on the
  // supported YL Party+VH layout and on both Standard 3/Y Chassis layouts.
  // All of them ride the CAN B chassis transport, so CAN B must carry a
  // Chassis-like bus: a Party-only board does not have one.
  return vehicleProfileTopologyValid(id, topology) &&
         vehicleProfileChassisLikeOnCanB(id, topology);
}

// LAB 0x3FD mux1 bit43 DMS/NAG experiment rides the same CAN-B 0x3FD/R79
// transport as EU Unlock. Therefore it is supported on every currently valid
// Universal profile/topology that has that route: Model Y L, Model Y Juniper,
// Model Y Legacy, Model 3 Highland, and Model 3 Legacy.
static inline bool vehicleProfileDmsNagSupported(uint8_t id, uint8_t topology) {
  return vehicleProfileEuUnlockSupported(id, topology);
}

static inline bool vehicleProfileBodyControlsSupported(uint8_t id, uint8_t topology) {
  return vehicleProfileTopologyValid(id, topology) &&
         topology == VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS;
}

// 0x334 UI_powertrainControl / UI_pedalMap routing. Model Y L exposes the
// validated frame on VH CAN (CAN B). Standard Model 3/Y exposes the same
// pedal-map field on Vehicle/Body CAN, so it is available only when CAN A is
// wired as Body. Party+Chassis intentionally has no Body 0x334 path.
static inline bool vehicleProfilePedalMapSupported(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  if (vehicleProfileUsesYlTopology(id)) return topology == VEHICLE_TOPOLOGY_YL_PARTY_VH;
  return topology == VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS;
}

// AP Drive Profile uses the same supported 0x334 route as PedalMap. YL/VH is
// real-car validated; Standard Model 3/Y Body+Chassis uses the Body 0x334 path.
// Party+Chassis has no Body 0x334 route and remains blocked.
static inline bool vehicleProfileApDriveProfileSupported(uint8_t id, uint8_t topology) {
  return vehicleProfilePedalMapSupported(id, topology);
}

// ---------------------------------------------------------------------------
// Vehicle/Body (VH) bus resolver.
//
// Imported 3/Y + YL protocol; Model S/X is intentionally excluded.
// This bus carries every frame the battery-preheat feature needs:
//   0x082 UI_tripPlanning   (RX source frame / TX target)
//   0x212 BMS_status        (bmsSeen, precondition flags)
//   0x241 VCFRONT_coolant   (battery coolant flow + flow reason)
//   0x252 BMS_powerAvailable(max stationary heat power)
//   0x2E1 VCFRONT_status    (isActiveHeatingBattery, mux 0)
//   0x332 BattBrickMinMax   (pack temperature min/max, mux 0)
//
// BODY == VEHICLE == VH: one bus, three names. PARTY is a different bus and
// never carries these frames. The physical channel therefore depends on the
// topology:
//   STANDARD_BODY_CHASSIS  -> Vehicle/Body is CAN A   (MCP2515)
//   YL_PARTY_VH            -> Vehicle/Body is CAN B   (TWAI, exposed as VH)
//   STANDARD_PARTY_CHASSIS -> no Vehicle/Body path at all
//
// This is exactly the 0x334 pedal-map requirement, so it is reused rather than
// duplicated: PedalMap is the existing feature that already encodes "is the
// Vehicle/Body bus reachable, and on which channel".
static inline bool vehicleProfileVehicleBusSupported(uint8_t id, uint8_t topology) {
  return id != VEHICLE_MODEL_S_2017 && vehicleProfilePedalMapSupported(id, topology);
}

static inline bool vehicleProfileVehicleBusOnCanA(uint8_t id, uint8_t topology) {
  return vehicleProfileTopologyValid(id, topology) &&
         topology == VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS;
}

static inline bool vehicleProfileVehicleBusOnCanB(uint8_t id, uint8_t topology) {
  return vehicleProfileTopologyValid(id, topology) &&
         id == VEHICLE_MODEL_YL && topology == VEHICLE_TOPOLOGY_YL_PARTY_VH;
}

// Battery preheat needs the Vehicle/Body bus for both its RX source frame and
// its TX path, so it is gated exactly like PedalMap: unavailable on
// Party+Chassis, which has no Vehicle/Body path.
static inline bool vehicleProfilePreheatSupported(uint8_t id, uint8_t topology) {
  return vehicleProfileVehicleBusSupported(id, topology);
}

// Experimental 0x3F8 UI_ulcStalkConfirm override is supported on every valid
// Universal dual-CAN topology. Model YL keeps its fixed validated route; every
// other Model 3/Y profile can select physical CAN A or CAN B in LAB, default B.
static inline bool vehicleProfileUlcNoConfirmSupported(uint8_t id, uint8_t topology) {
  // 0x3F8 UI_ulcStalkConfirm override rides the CAN B chassis transport.
  return ulcNoConfirmSupportedPure(vehicleProfileTopologyValid(id, topology)) &&
         vehicleProfileChassisLikeOnCanB(id, topology);
}


// On Standard Party+Chassis, NAG injection is on CAN A but the AP gate is
// supplied by Chassis CAN B (0x399/921). A CAN B recovery therefore must
// invalidate the latched NAG AP authorization before TX can resume.
// On a single-bus Party topology both the injection and the AP gate live on
// CAN B, so the same invalidation applies there.
static inline bool vehicleProfileNagGateDependsOnCanB(uint8_t id, uint8_t topology) {
  return vehicleProfileNagSupported(id, topology) &&
         (vehicleProfileCanBIsChassis(id, topology) ||
          vehicleProfileCanBIsParty(id, topology));
}

static inline bool vehicleProfileTlsscRestoreSupported(uint8_t id) {
  const VehicleProfileSpec *s = vehicleProfileSpec(id);
  return s && s->tlsscRestoreSupported;
}

// Banned Car is intentionally hidden/blocked on Model Y L in v3.2 hotfix.
// Keep this separate from TLSSC Restore capability so it can be re-enabled
// deliberately later without weakening the current backend guard.
static inline bool vehicleProfileBannedCarSupported(uint8_t id) {
  return !vehicleProfileUsesYlTopology(id) && vehicleProfileTlsscRestoreSupported(id);
}

static inline bool vehicleProfileTurnValid(uint8_t id, uint8_t topology, uint8_t turn) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  if (topology == VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS)
    return turn == TURN_SIGNAL_UNSET;
  if (id == VEHICLE_MODEL_3_HIGHLAND)
    return turn == TURN_SIGNAL_STALK || turn == TURN_SIGNAL_STALKLESS;
  return turn == TURN_SIGNAL_STALK;
}

static inline TurnSignalVariant vehicleProfileResolvedTurn(uint8_t id, uint8_t topology, uint8_t storedTurn) {
  if (!vehicleProfileTopologyValid(id, topology)) return TURN_SIGNAL_UNSET;
  if (topology == VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS) return TURN_SIGNAL_UNSET;
  if (id == VEHICLE_MODEL_3_HIGHLAND)
    return vehicleProfileTurnValid(id, topology, storedTurn) ? (TurnSignalVariant)storedTurn : TURN_SIGNAL_UNSET;
  return TURN_SIGNAL_STALK;
}

static inline const char *vehicleProfileName(uint8_t id) {
  const VehicleProfileSpec *s = vehicleProfileSpec(id);
  return s ? s->name : "UNSET";
}


static inline const char *vehicleProfileTopologyName(uint8_t topology) {
  switch (topology) {
    case VEHICLE_TOPOLOGY_YL_PARTY_VH: return "PARTY + VH";
    case VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS: return "BODY + CHASSIS";
    case VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS: return "PARTY + CHASSIS";
    case VEHICLE_TOPOLOGY_PARTY_ONLY: return "PARTY ONLY";
    default: return "DISABLED";
  }
}

static inline const char *vehicleProfileCanAName(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return "DISABLED";
  switch (vehicleProfileCanARole(id, topology)) {
    case VEHICLE_ROLE_PARTY: return "PARTY";
    case VEHICLE_ROLE_BODY: return "BODY";
    default: return "ABSENT";
  }
}

static inline const char *vehicleProfileCanBName(uint8_t id, uint8_t topology) {
  if (!vehicleProfileTopologyValid(id, topology)) return "DISABLED";
  switch (vehicleProfileCanBRole(id, topology)) {
    case VEHICLE_ROLE_PARTY: return "PARTY";
    case VEHICLE_ROLE_CHASSIS: return "CHASSIS";
    case VEHICLE_ROLE_VH: return "VH";
    default: return "ABSENT";
  }
}

static inline const char *turnSignalVariantName(uint8_t turn) {
  switch (turn) {
    case TURN_SIGNAL_STALK: return "STALK";
    case TURN_SIGNAL_STALKLESS: return "STALKLESS";
    default: return "N/A";
  }
}

#ifdef ARDUINO
#include "nvs_checked.h"
static constexpr const char *VEHICLE_PROFILE_NAMESPACE = "v3profile";
static constexpr const char *VEHICLE_PROFILE_KEY = "profile";
static constexpr const char *VEHICLE_TOPOLOGY_KEY = "topology";
static constexpr const char *VEHICLE_TURN_KEY = "turn";
static constexpr const char *VEHICLE_UNIVERSAL_INIT_KEY = "univInit";
static constexpr const char *VEHICLE_MIGRATION_NOTICE_KEY = "migNotice";

static volatile uint8_t activeVehicleProfile = VEHICLE_PROFILE_NONE;
static volatile uint8_t activeVehicleTopology = VEHICLE_TOPOLOGY_NONE;
static volatile uint8_t activeTurnSignalVariant = TURN_SIGNAL_UNSET;

// ── 单 CAN 模式：CAN A（丝印 CAN_2 / XL2515）物理缺席 ──────────────
//
// 某些车（无 Advanced EAP 的常规 3/Y）只有 Party + Chassis 两路总线，
// X179 的 9/10（Body）在该车上是空脚。此时 CAN A 永远收不到帧，
// 现有监督器会把「CAN B 有活帧 + CAN A 无帧」判成故障并进入
// 冷启动采集重试；而 CAN B 一直有活帧会让重试计数被反复清零，
// 于是每 11~15 秒硬重启一次整个 CAN 子系统（TWAI 拆装），CAN B
// 每次盲 ~163 ms。这与「车机反复重启」的时间尺度一致。
//
// 开启本模式后固件把 CAN A 当作「合法缺席」：
//   · 不初始化 / 不采集 MCP2515（收发器停在 configuration，不会在总线上发东西）
//   · 监督器不再因为 CAN A 未就绪而触发冷启动硬重启
//   · 所有依赖 CAN A 的功能按不可用处理（见下方 active* 包装）
//   · 0x331 免重启补发与 TLSSC 恢复注入仍完整保留（两者都只走 CAN B）
//
// 默认开启：本固件包就是「单 CAN 专用包」。改接线到 Party 之后，
// 在面板上关掉这个开关即可恢复 CAN A。
//
// 在 ESP32-S3-RS485-CAN 上这块板根本没有 MCP2515，canAAbsent 恒为真
// （见下方 activeCanAPresent），面板上的这个开关在该板型上不可用。
static volatile bool canAAbsent = true;
// Boot diagnostics stay unchanged when a new wiring choice is saved.
static bool canAStartupInitFailed = false;
static bool canAConfiguredAbsentAtBoot = false;
static bool canAConfiguredAbsent = false;
static volatile bool vehicleProfileSetupMode = true;
static volatile bool vehicleProfileMigrationNotice = false;
static volatile bool vehicleProfileNvsError = false;

static inline bool activeProfileIsYl() {
  return activeVehicleProfile == VEHICLE_MODEL_YL;
}

static inline bool activeProfileIsModelS2017() {
  return activeVehicleProfile == VEHICLE_MODEL_S_2017;
}
static inline bool activeProfileUsesYlTopology() {
  return vehicleProfileUsesYlTopology(activeVehicleProfile);
}
static inline uint16_t activeAutopilotControlId() {
  return activeProfileIsModelS2017() ? 0x3EEu : 0x3FDu;
}

// 单 CAN 模式：CAN A 缺席时，所有「CAN A 承载了什么」的判定一律为假。
// 纯函数 vehicleProfile* 保持无状态；缺席语义只在这一层生效。
static inline bool activeCanAAbsent() {
  return canAAbsent;
}

// CAN A 是否真的可用：本板必须有 MCP2515，而且它没有处于「未接线」状态。
// ESP32-S3-RS485-CAN 没有 MCP2515，CAN A 永远不可用 —— 这不是故障，而是
// 该板型的正常形态（它只有一个 TWAI）。
static inline bool activeCanAPresent() {
  return MCP2515_PRESENT && !activeCanAAbsent();
}

// 某个逻辑总线当前是否可达：承载它的槽位必须真实存在于本板。
static inline bool activeRoleReachable(VehicleBusRole role) {
  switch (role) {
    case VEHICLE_ROLE_PARTY:
      if (vehicleProfileCanAIsParty(activeVehicleProfile, activeVehicleTopology))
        return activeCanAPresent();
      if (vehicleProfileCanBIsParty(activeVehicleProfile, activeVehicleTopology))
        return true;   // TWAI 存在于所有受支持的板型
      return false;
    case VEHICLE_ROLE_BODY:
      return vehicleProfileCanAIsBody(activeVehicleProfile, activeVehicleTopology) &&
             activeCanAPresent();
    case VEHICLE_ROLE_CHASSIS:
    case VEHICLE_ROLE_VH:
      return vehicleProfileCanBRole(activeVehicleProfile, activeVehicleTopology) == role;
    default:
      return false;
  }
}

static inline bool activeCanAIsParty() {
  return activeCanAPresent() &&
         vehicleProfileCanAIsParty(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeCanAIsBody() {
  return activeCanAPresent() &&
         vehicleProfileCanAIsBody(activeVehicleProfile, activeVehicleTopology);
}

// Party on the TWAI slot: the single-bus Party topology puts the Party wire
// on CAN B because CAN A does not exist on that board.
static inline bool activeCanBIsParty() {
  return vehicleProfileCanBIsParty(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeCanBIsChassis() {
  return vehicleProfileCanBIsChassis(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileTsl9InputSupported() {
  return vehicleProfileTsl9InputSupported(
      activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileTsl9InputOnBodyCanA() {
  return vehicleProfileTsl9InputOnBodyCanA(
      activeVehicleProfile, activeVehicleTopology);
}


static inline bool activeProfileNagSupported() {
  // Torque NAG rides Party (either slot); TSL9 rides the Legacy Body CAN A
  // gesture route on the 3/Y layouts.
  if (activeRoleReachable(VEHICLE_ROLE_PARTY)) return true;
  return activeCanAPresent() &&
         vehicleProfileNagTsl9Supported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileNagTorqueSupported() {
  return activeRoleReachable(VEHICLE_ROLE_PARTY);
}

static inline bool activeProfileIsaSuppressionSupported() {
  return vehicleProfileIsaSuppressionSupported(
      activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileNagTsl9Supported() {
  return activeCanAPresent() &&
         vehicleProfileNagTsl9Supported(
             activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileNagTsl9OnBody39B() {
  return activeCanAPresent() &&
         vehicleProfileNagTsl9OnBody39B(
             activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileAdvancedEapSupported() {
  return activeCanAPresent() &&
         vehicleProfileAdvancedEapSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileBodyControlsSupported() {
  return activeCanAPresent() &&
         vehicleProfileBodyControlsSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfilePedalMapSupported() {
  return activeCanAPresent() &&
         vehicleProfilePedalMapSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfilePreheatSupported() {
  // 标准 3/Y 的 Vehicle/Body 总线在 CAN A：CAN A 缺席时预热不可用。
  // Model Y L 的 Vehicle/Body 在 CAN B（VH），不受 CAN A 缺席影响。
  if (vehicleProfileVehicleBusOnCanA(activeVehicleProfile, activeVehicleTopology))
    return activeCanAPresent();
  if (vehicleProfileVehicleBusOnCanB(activeVehicleProfile, activeVehicleTopology))
    return true;
  return false;
}

static inline bool activeProfileVehicleBusOnCanA() {
  return activeCanAPresent() &&
         vehicleProfileVehicleBusOnCanA(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileVehicleBusOnCanB() {
  return vehicleProfileVehicleBusOnCanB(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileApDriveProfileSupported() {
  // AP Drive Profile 走 0x334：标准 3/Y 在 CAN A，Model Y L 在 CAN B。
  if (vehicleProfileVehicleBusOnCanA(activeVehicleProfile, activeVehicleTopology))
    return activeCanAPresent();
  if (vehicleProfileVehicleBusOnCanB(activeVehicleProfile, activeVehicleTopology))
    return true;
  return false;
}

static inline bool activeProfileUlcNoConfirmSupported() {
  return vehicleProfileUlcNoConfirmSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileNagGateDependsOnCanB() {
  // On the dual-CAN board the NAG AP gate only matters when CAN A exists (the
  // NAG injection rides CAN A). On a Party-only board the injection and the
  // AP gate share CAN B, so a CAN B recovery must invalidate it there too.
  if (MCP2515_PRESENT && activeCanAAbsent()) return false;
  return vehicleProfileNagGateDependsOnCanB(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileR79Hw3Supported() {
  return vehicleProfileR79Hw3Supported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileEuUnlockSupported() {
  return vehicleProfileEuUnlockSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileDmsNagSupported() {
  return vehicleProfileDmsNagSupported(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileTlsscRestoreSupported() {
  // TLSSC restore injects on the chassis bus: CAN B has to carry it. A
  // Party-only board has no chassis bus, so the feature stays off there.
  return vehicleProfileTlsscRestoreSupported(activeVehicleProfile) &&
         vehicleProfileChassisLikeOnCanB(activeVehicleProfile, activeVehicleTopology);
}

static inline bool activeProfileBannedCarSupported() {
  // Banned Car replays the cached 0x331 on the chassis bus.
  return !vehicleProfileUsesYlTopology(activeVehicleProfile) &&
         vehicleProfileBannedCarSupported(activeVehicleProfile) &&
         vehicleProfileChassisLikeOnCanB(activeVehicleProfile, activeVehicleTopology);
}

static inline const char *activeProfileCanAName() {
  return vehicleProfileCanAName(activeVehicleProfile, activeVehicleTopology);
}

static inline const char *activeProfileCanBName() {
  return vehicleProfileCanBName(activeVehicleProfile, activeVehicleTopology);
}

static bool vehicleProfileWriteBootstrapMarker(bool migrationNotice) {
  Preferences p;
  if (!p.begin(VEHICLE_PROFILE_NAMESPACE, false)) return false;
  const bool ok1 = p.putBool(VEHICLE_UNIVERSAL_INIT_KEY, true) > 0;
  const bool ok2 = p.putBool(VEHICLE_MIGRATION_NOTICE_KEY, migrationNotice) > 0;
  p.end();
  return ok1 && ok2;
}

static bool vehicleProfileLoadFromNvs() {
  CheckedPreferences p;
  if (!p.begin(VEHICLE_PROFILE_NAMESPACE, true)) return false;
  const uint8_t id = p.getUChar(VEHICLE_PROFILE_KEY, VEHICLE_PROFILE_NONE);
  const uint8_t topologyStored = p.getUChar(VEHICLE_TOPOLOGY_KEY, VEHICLE_TOPOLOGY_NONE);
  const uint8_t turnStored = p.getUChar(VEHICLE_TURN_KEY, TURN_SIGNAL_UNSET);
  const bool initialized = p.getBool(VEHICLE_UNIVERSAL_INIT_KEY, false);
  const bool notice = p.getBool(VEHICLE_MIGRATION_NOTICE_KEY, false);
  const bool readOk = p.ok();
  p.end();

  if (!readOk) return false;
  vehicleProfileMigrationNotice = notice;
  if (!initialized || !vehicleProfileValid(id)) return false;

  // v3.0 compatibility: previously configured profiles have no topology key.
  // Resolve those to the exact topology v3.0 used before this feature.
  // On a board without the MCP2515 the only runnable topology is the
  // single-bus Party one, so the board decides the fallback.
  const uint8_t topology = topologyStored == VEHICLE_TOPOLOGY_NONE
                         ? (uint8_t)vehicleProfileDefaultTopologyForBoard(id)
                         : topologyStored;
  if (!vehicleProfileTopologyValid(id, topology)) return false;

  const TurnSignalVariant resolved = vehicleProfileResolvedTurn(id, topology, turnStored);
  if (!vehicleProfileTurnValid(id, topology, resolved)) return false;

  activeVehicleProfile = id;
  activeVehicleTopology = topology;
  activeTurnSignalVariant = resolved;
  vehicleProfileSetupMode = false;
  return true;
}

static bool vehicleProfileSave(uint8_t id, uint8_t topology, uint8_t requestedTurn) {
  if (!vehicleProfileTopologyValid(id, topology)) return false;
  const TurnSignalVariant turn = vehicleProfileResolvedTurn(id, topology, requestedTurn);
  if (!vehicleProfileTurnValid(id, topology, turn)) return false;

  Preferences p;
  if (!p.begin(VEHICLE_PROFILE_NAMESPACE, false)) return false;
  const bool ok1 = p.putBool(VEHICLE_UNIVERSAL_INIT_KEY, true) > 0;
  const bool ok2 = p.putUChar(VEHICLE_PROFILE_KEY, id) > 0;
  const bool ok3 = p.putUChar(VEHICLE_TOPOLOGY_KEY, topology) > 0;
  const bool ok4 = p.putUChar(VEHICLE_TURN_KEY, (uint8_t)turn) > 0;
  const bool ok5 = p.putBool(VEHICLE_MIGRATION_NOTICE_KEY, false) > 0;
  p.end();
  return ok1 && ok2 && ok3 && ok4 && ok5;
}

#endif
