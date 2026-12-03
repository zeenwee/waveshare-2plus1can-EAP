"""PARTY_ONLY topology contract (route A, three-CAN two-board plan).

The board capability set decides which topologies are selectable: a topology is
valid only when every CAN controller it needs exists on the board that is
actually flashed. This test parses the *real* C++ role table out of
vehicle_profile.h (no re-implementation of the table), evaluates the feature
gates on top of it, and pins the expected truth table.

Why static instead of a C++ host test: this machine has no C++ compiler
(g++/clang++/gcc are all absent), so every C++ host case fails here for
environmental reasons and cannot prove anything. The tables below are read from
the shipped source, so a change to the C++ role table breaks this test.

Board under test:
  BOARD_WAVESHARE_S3_CAN_2CH    MCP2515 (CAN A) + TWAI (CAN B)
  BOARD_WAVESHARE_S3_RS485_CAN  TWAI only (CAN B); CAN A does not exist
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

vp = (ROOT / "vehicle_profile.h").read_text(encoding="utf-8")
pins = (ROOT / "pin_config.h").read_text(encoding="utf-8")
core = (ROOT / "can_core.h").read_text(encoding="utf-8")
runtime = (ROOT / "can_runtime.h").read_text(encoding="utf-8")
fwd = (ROOT / "t2can_forward.h").read_text(encoding="utf-8")
logic = (ROOT / "vehicle_logic.h").read_text(encoding="utf-8")
api = (ROOT / "web_api.h").read_text(encoding="utf-8")
fsm = (ROOT / "continuous_ap_fsm_pure.h").read_text(encoding="utf-8")
dash = (ROOT / "dashboard_source.html").read_text(encoding="utf-8")

# ── helpers ────────────────────────────────────────────────────────────────


def func_body(text, name):
    """Return the body of a C++ function by brace matching."""
    m = re.search(r"\b" + re.escape(name) + r"\s*\([^)]*\)\s*\{", text)
    assert m, "function not found: " + name
    i = m.end() - 1
    depth = 0
    while i < len(text):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[m.end():i]
        i += 1
    raise AssertionError("unbalanced braces for " + name)


def case_map(body):
    """Map every `case X:` label to the return expression that follows it.

    Fall-through groups (several labels sharing one return) all get that
    expression, which is what the C++ switch actually does.
    """
    out = {}
    pending = []
    pattern = r"case\s+(?P<case>\w+)\s*:|default\s*:|return\s+(?P<ret>[^;]+);"
    for m in re.finditer(pattern, body):
        if m.group("case"):
            pending.append(m.group("case"))
        elif m.group("ret") is None:
            pending.append("default")
        else:
            for label in pending:
                out[label] = m.group("ret").strip()
            pending = []
    return out


def ctrl_expr_to_mask(expr):
    mask = 0
    for token in re.findall(r"CAN_CTRL_\w+", expr):
        mask |= {"CAN_CTRL_MCP": 1, "CAN_CTRL_TWAI": 2}[token]
    return mask


# ── 1. Parse the shipped role table ────────────────────────────────────────

role_a = case_map(func_body(vp, "vehicleProfileCanARole"))
role_b = case_map(func_body(vp, "vehicleProfileCanBRole"))
ctrl = case_map(func_body(vp, "vehicleProfileTopologyControllers"))
role_a.pop("default", None)
role_b.pop("default", None)

assert role_a == {
    "VEHICLE_TOPOLOGY_YL_PARTY_VH": "VEHICLE_ROLE_PARTY",
    "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS": "VEHICLE_ROLE_BODY",
    "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS": "VEHICLE_ROLE_PARTY",
    "VEHICLE_TOPOLOGY_PARTY_ONLY": "VEHICLE_ROLE_NONE",
}, role_a

assert role_b == {
    "VEHICLE_TOPOLOGY_YL_PARTY_VH": "VEHICLE_ROLE_VH",
    "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS": "VEHICLE_ROLE_CHASSIS",
    "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS": "VEHICLE_ROLE_CHASSIS",
    "VEHICLE_TOPOLOGY_PARTY_ONLY": "VEHICLE_ROLE_PARTY",
}, role_b

assert {k: ctrl_expr_to_mask(v) for k, v in ctrl.items()} == {
    "VEHICLE_TOPOLOGY_YL_PARTY_VH": 3,
    "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS": 3,
    "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS": 3,
    "VEHICLE_TOPOLOGY_PARTY_ONLY": 2,
    "default": 0,
}, ctrl

# ── 2. Parse the topology families ─────────────────────────────────────────

sem_body = func_body(vp, "vehicleProfileTopologySemanticValid")
returns = re.findall(r"return topology == ([^;]+);", sem_body)
assert len(returns) == 2, returns
yl_topologies = set(re.findall(r"VEHICLE_TOPOLOGY_\w+", returns[0]))
std_topologies = set(re.findall(r"VEHICLE_TOPOLOGY_\w+", returns[1]))
assert yl_topologies == {"VEHICLE_TOPOLOGY_YL_PARTY_VH"}, yl_topologies
assert std_topologies == {
    "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS",
    "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS",
    "VEHICLE_TOPOLOGY_PARTY_ONLY",
}, std_topologies

yl_body = func_body(vp, "vehicleProfileUsesYlTopology")
yl_models = set(re.findall(r"VEHICLE_MODEL_\w+", yl_body))
assert yl_models == {"VEHICLE_MODEL_YL", "VEHICLE_MODEL_S_2017"}, yl_models

specs = re.findall(
    r"\{(VEHICLE_MODEL_\w+),\s*\"[^\"]*\",\s*(VEHICLE_TOPOLOGY_\w+),", vp)
spec_defaults = dict(specs)
assert spec_defaults["VEHICLE_MODEL_YL"] == "VEHICLE_TOPOLOGY_YL_PARTY_VH"
assert spec_defaults["VEHICLE_MODEL_S_2017"] == "VEHICLE_TOPOLOGY_YL_PARTY_VH"
assert spec_defaults["VEHICLE_MODEL_Y_JUNIPER"] == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"
assert spec_defaults["VEHICLE_MODEL_Y_LEGACY"] == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"
assert spec_defaults["VEHICLE_MODEL_3_HIGHLAND"] == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"
assert spec_defaults["VEHICLE_MODEL_3_LEGACY"] == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"

STANDARD_MODELS = [
    "VEHICLE_MODEL_Y_JUNIPER",
    "VEHICLE_MODEL_Y_LEGACY",
    "VEHICLE_MODEL_3_HIGHLAND",
    "VEHICLE_MODEL_3_LEGACY",
]
LEGACY_MODELS = ["VEHICLE_MODEL_Y_LEGACY", "VEHICLE_MODEL_3_LEGACY"]

# ── 3. Parse the board capability sets ─────────────────────────────────────

board_ctrl_exprs = re.findall(r"#define\s+BOARD_CAN_CONTROLLERS\s*\(([^)]*)\)", pins)
assert len(board_ctrl_exprs) == 2, board_ctrl_exprs
mcp_present_vals = [int(v) for v in re.findall(r"#define\s+MCP2515_PRESENT\s+(\d)", pins)]
assert len(mcp_present_vals) == 2, mcp_present_vals

# pin_config.h lists the RS485-CAN branch first, the 2CH branch second.
RS485_CTRL = ctrl_expr_to_mask(board_ctrl_exprs[0])
WS2CH_CTRL = ctrl_expr_to_mask(board_ctrl_exprs[1])
assert RS485_CTRL == 2, board_ctrl_exprs           # TWAI only
assert WS2CH_CTRL == 3, board_ctrl_exprs           # MCP | TWAI
assert mcp_present_vals == [0, 1], mcp_present_vals

RS485_PRESENT = mcp_present_vals[0] == 1
WS2CH_PRESENT = mcp_present_vals[1] == 1
assert RS485_PRESENT is False and WS2CH_PRESENT is True


# ── 4. Evaluate the gates on top of the parsed tables ──────────────────────

def semantic_valid(model, topology):
    allowed = yl_topologies if model in yl_models else std_topologies
    return topology in allowed


def topology_valid(model, topology, board_ctrl):
    if not semantic_valid(model, topology):
        return False
    needed = {k: ctrl_expr_to_mask(v) for k, v in ctrl.items()}[topology]
    return (needed & ~board_ctrl) == 0


def can_a_role(model, topology):
    return role_a[topology] if semantic_valid(model, topology) else "VEHICLE_ROLE_NONE"


def can_b_role(model, topology):
    return role_b[topology] if semantic_valid(model, topology) else "VEHICLE_ROLE_NONE"


def has_party(model, topology):
    return can_a_role(model, topology) == "VEHICLE_ROLE_PARTY" or \
        can_b_role(model, topology) == "VEHICLE_ROLE_PARTY"


def chassis_like_on_can_b(model, topology):
    return can_b_role(model, topology) in ("VEHICLE_ROLE_CHASSIS", "VEHICLE_ROLE_VH")


def nag_torque(model, topology, board_ctrl):
    return topology_valid(model, topology, board_ctrl) and has_party(model, topology)


def nag_tsl9(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return False
    if model in yl_models:
        return True
    return can_a_role(model, topology) == "VEHICLE_ROLE_BODY"


def isa_suppression(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return False
    if model in yl_models:
        return can_a_role(model, topology) == "VEHICLE_ROLE_PARTY"
    return can_b_role(model, topology) == "VEHICLE_ROLE_CHASSIS"


def advanced_eap(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return False
    return model in yl_models or topology == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"


def eu_unlock(model, topology, board_ctrl):
    return topology_valid(model, topology, board_ctrl) and chassis_like_on_can_b(model, topology)


def ulc_no_confirm(model, topology, board_ctrl):
    return eu_unlock(model, topology, board_ctrl)


def r79_hw3(model, topology, board_ctrl):
    return (topology_valid(model, topology, board_ctrl)
            and model in LEGACY_MODELS
            and chassis_like_on_can_b(model, topology))


def body_controls(model, topology, board_ctrl):
    return (topology_valid(model, topology, board_ctrl)
            and topology == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS")


def pedal_map(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return False
    if model in yl_models:
        return topology == "VEHICLE_TOPOLOGY_YL_PARTY_VH"
    return topology == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"


def vehicle_bus_on_can_a(model, topology, board_ctrl):
    return (topology_valid(model, topology, board_ctrl)
            and topology == "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS")


def vehicle_bus_on_can_b(model, topology, board_ctrl):
    return (topology_valid(model, topology, board_ctrl)
            and model == "VEHICLE_MODEL_YL"
            and topology == "VEHICLE_TOPOLOGY_YL_PARTY_VH")


def preheat(model, topology, board_ctrl):
    if model == "VEHICLE_MODEL_S_2017":
        return False
    return pedal_map(model, topology, board_ctrl)


def ap_drive_profile(model, topology, board_ctrl):
    return pedal_map(model, topology, board_ctrl)


def tsl9_input(model, topology, board_ctrl):
    return (topology_valid(model, topology, board_ctrl)
            and (model in yl_models
                 or can_b_role(model, topology) == "VEHICLE_ROLE_CHASSIS"))


def nag_gate_depends_on_can_b(model, topology, board_ctrl):
    if not (nag_torque(model, topology, board_ctrl) or nag_tsl9(model, topology, board_ctrl)):
        return False
    return (can_b_role(model, topology) == "VEHICLE_ROLE_CHASSIS"
            or can_b_role(model, topology) == "VEHICLE_ROLE_PARTY")


def can_a_name(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return "DISABLED"
    return {"VEHICLE_ROLE_PARTY": "PARTY",
            "VEHICLE_ROLE_BODY": "BODY"}.get(can_a_role(model, topology), "ABSENT")


def can_b_name(model, topology, board_ctrl):
    if not topology_valid(model, topology, board_ctrl):
        return "DISABLED"
    return {"VEHICLE_ROLE_PARTY": "PARTY",
            "VEHICLE_ROLE_CHASSIS": "CHASSIS",
            "VEHICLE_ROLE_VH": "VH"}.get(can_b_role(model, topology), "ABSENT")


# ── 5. Board gating: which topology each board may select ─────────────────

# The RS485-CAN board owns TWAI only, so exactly one topology is selectable.
assert topology_valid("VEHICLE_MODEL_Y_JUNIPER", "VEHICLE_TOPOLOGY_PARTY_ONLY", RS485_CTRL)
for topo in ("VEHICLE_TOPOLOGY_YL_PARTY_VH",
             "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS",
             "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS"):
    for model in STANDARD_MODELS + ["VEHICLE_MODEL_YL", "VEHICLE_MODEL_S_2017"]:
        assert not topology_valid(model, topo, RS485_CTRL), (model, topo)

# Model Y L / Model S need both controllers for the VH layout, so they cannot
# run on the single-controller board at all.
for model in ("VEHICLE_MODEL_YL", "VEHICLE_MODEL_S_2017"):
    assert not topology_valid(model, "VEHICLE_TOPOLOGY_PARTY_ONLY", RS485_CTRL)

# The 2CH board owns both controllers: all four topologies stay selectable for
# the vehicles that support them. This is the "2CH board behaviour unchanged"
# guard for the topology layer.
for model in STANDARD_MODELS:
    for topo in ("VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS",
                 "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS",
                 "VEHICLE_TOPOLOGY_PARTY_ONLY"):
        assert topology_valid(model, topo, WS2CH_CTRL), (model, topo)
for model in ("VEHICLE_MODEL_YL", "VEHICLE_MODEL_S_2017"):
    assert topology_valid(model, "VEHICLE_TOPOLOGY_YL_PARTY_VH", WS2CH_CTRL)

# ── 6. PARTY_ONLY truth table (the new board's runtime state) ─────────────

PO = "VEHICLE_TOPOLOGY_PARTY_ONLY"
for model in STANDARD_MODELS:
    assert can_a_role(model, PO) == "VEHICLE_ROLE_NONE"
    assert can_b_role(model, PO) == "VEHICLE_ROLE_PARTY"
    assert can_a_name(model, PO, RS485_CTRL) == "ABSENT"
    assert can_b_name(model, PO, RS485_CTRL) == "PARTY"

    # Party torque NAG is the one feature the party-only board keeps.
    assert nag_torque(model, PO, RS485_CTRL) is True
    assert has_party(model, PO) is True
    # Everything that needs Body CAN or a Chassis-like CAN B must be off.
    assert isa_suppression(model, PO, RS485_CTRL) is False
    assert advanced_eap(model, PO, RS485_CTRL) is False
    assert eu_unlock(model, PO, RS485_CTRL) is False
    assert ulc_no_confirm(model, PO, RS485_CTRL) is False
    assert r79_hw3(model, PO, RS485_CTRL) is False
    assert body_controls(model, PO, RS485_CTRL) is False
    assert pedal_map(model, PO, RS485_CTRL) is False
    assert preheat(model, PO, RS485_CTRL) is False
    assert ap_drive_profile(model, PO, RS485_CTRL) is False
    assert vehicle_bus_on_can_a(model, PO, RS485_CTRL) is False
    assert vehicle_bus_on_can_b(model, PO, RS485_CTRL) is False
    assert tsl9_input(model, PO, RS485_CTRL) is False
    assert nag_tsl9(model, PO, RS485_CTRL) is False
    # NAG injection and the NAG AP gate share CAN B, so a CAN B recovery has
    # to invalidate the latched AP authorisation.
    assert nag_gate_depends_on_can_b(model, PO, RS485_CTRL) is True

# ── 7. Legacy topologies keep their old gates on the 2CH board ───────────

YL = "VEHICLE_TOPOLOGY_YL_PARTY_VH"
BC = "VEHICLE_TOPOLOGY_STANDARD_BODY_CHASSIS"
PC = "VEHICLE_TOPOLOGY_STANDARD_PARTY_CHASSIS"

# Model Y L on PARTY + VH
assert can_a_role("VEHICLE_MODEL_YL", YL) == "VEHICLE_ROLE_PARTY"
assert can_b_role("VEHICLE_MODEL_YL", YL) == "VEHICLE_ROLE_VH"
assert can_b_name("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) == "VH"
assert nag_torque("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert isa_suppression("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert advanced_eap("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert eu_unlock("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert ulc_no_confirm("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert body_controls("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is False
assert pedal_map("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert preheat("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert vehicle_bus_on_can_b("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert tsl9_input("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is True
assert nag_gate_depends_on_can_b("VEHICLE_MODEL_YL", YL, WS2CH_CTRL) is False

# Standard Body + Chassis
assert can_a_role("VEHICLE_MODEL_3_HIGHLAND", BC) == "VEHICLE_ROLE_BODY"
assert can_b_role("VEHICLE_MODEL_3_HIGHLAND", BC) == "VEHICLE_ROLE_CHASSIS"
assert can_a_name("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) == "BODY"
assert can_b_name("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) == "CHASSIS"
assert nag_torque("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is False
assert nag_tsl9("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert isa_suppression("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert advanced_eap("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert eu_unlock("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert body_controls("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert pedal_map("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert preheat("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert vehicle_bus_on_can_a("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True
assert r79_hw3("VEHICLE_MODEL_3_LEGACY", BC, WS2CH_CTRL) is True
assert r79_hw3("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is False
assert nag_gate_depends_on_can_b("VEHICLE_MODEL_3_HIGHLAND", BC, WS2CH_CTRL) is True

# Standard Party + Chassis
assert can_a_role("VEHICLE_MODEL_Y_LEGACY", PC) == "VEHICLE_ROLE_PARTY"
assert can_b_role("VEHICLE_MODEL_Y_LEGACY", PC) == "VEHICLE_ROLE_CHASSIS"
assert nag_torque("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is True
assert nag_tsl9("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert isa_suppression("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is True
assert advanced_eap("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert eu_unlock("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is True
assert body_controls("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert pedal_map("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert preheat("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert vehicle_bus_on_can_a("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is False
assert r79_hw3("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is True
assert nag_gate_depends_on_can_b("VEHICLE_MODEL_Y_LEGACY", PC, WS2CH_CTRL) is True

# ── 8. Board capability plumbing ──────────────────────────────────────────

# The RS485-CAN board is selected by -D at build time; the 2CH board is the
# default so a plain Arduino IDE build still gets the right pin map.
assert "#if defined(BOARD_WAVESHARE_S3_RS485_CAN)" in pins
assert "#elif defined(BOARD_WAVESHARE_S3_CAN_2CH)" in pins
assert "#define BOARD_WAVESHARE_S3_CAN_2CH" in pins
rs485_block = pins[pins.index("#if defined(BOARD_WAVESHARE_S3_RS485_CAN)"):
                    pins.index("#elif defined(BOARD_WAVESHARE_S3_CAN_2CH)")]
assert "#define CAN_TX 15" in rs485_block and "#define CAN_RX 16" in rs485_block
assert "#define MCP2515_CS 42" in rs485_block
assert "#define SPI_SCLK -1" in rs485_block
assert "#define SPI_MOSI -1" in rs485_block
assert "#define SPI_MISO -1" in rs485_block
assert "#define MCP2515_RST -1" in rs485_block
# The RS485 UART1 pins (17/18/21) must never be claimed by this firmware.
for pin in ("17", "18", "21"):
    assert not re.search(r"#define\s+(CAN_TX|CAN_RX|SPI_\w+|MCP2515_\w+)\s+%s\b" % pin,
                         rs485_block), pin

ws2ch_block = pins[pins.index("#elif defined(BOARD_WAVESHARE_S3_CAN_2CH)"):
                   pins.index("#else  // BOARD_LILYGO_T2CAN")]
assert "#define CAN_TX 15" in ws2ch_block and "#define CAN_RX 16" in ws2ch_block
assert "#define MCP2515_CS 17" in ws2ch_block
assert "#define MCP2515_RST -1" in ws2ch_block

# ── 9. NAG engine is slot-parameterised, not role-parameterised ───────────

assert "enum NagPartySlot : uint8_t { NAG_PARTY_SLOT_A = 0, NAG_PARTY_SLOT_B = 1 };" in core
assert "static void nagProcessPartyFrame(const struct can_frame& rxf, NagPartySlot slot)" in core
assert "nagProcessPartyFrame(rxf, NAG_PARTY_SLOT_A);" in core
assert "nagProcessPartyFrame(cf, NAG_PARTY_SLOT_B);" in core
assert "static void nagProcessTwaiFrame(const twai_message_t& f);" in fwd
assert "nagProcessTwaiFrame(f);" in runtime
# Slot B transmits with the CAN B freshness bit, slot A keeps the MCP path.
assert "CAN_TX_FRESH_VH" in core
# Slot B never runs the Legacy TSL9 body route: TSL9 belongs to board 1.
assert "if (slot == NAG_PARTY_SLOT_A) (void)nagProcessTsl9Mcp(rxf);" in core

# ── 10. The CAN A compensation stays slot-scoped and fails closed ─────────

assert "activeCanAAbsent() && MCP2515_PRESENT" in runtime
assert "if (activeCanBIsParty()) nagProcessTwaiFrame(f);" in runtime
# A board without the MCP2515 must not touch the SPI bus at all.
assert "#if MCP2515_PRESENT" in runtime
assert "#if !MCP2515_PRESENT" in logic
assert "if (!absent) return false;" in logic
assert "canAAbsent = MCP2515_PRESENT ? persistedCanAAbsent : true;" in logic
assert "#if !MCP2515_PRESENT" in api
assert "This board has no CAN A controller" in api

# ── 11. Dashboard exposes the fourth topology only where it makes sense ───

assert '<html lang="zh-CN">' in dash
assert 'id="topologyChoicePartyOnly"' in dash
assert 'data-topology="PARTY_ONLY"' in dash
assert "PARTY_ONLY:4" in dash
assert "applyBoardCapabilities" in dash
assert "partyOnlyBoard" in dash
assert "body.partyOnlyBoard .topologyChoices{grid-template-columns:1fr}" in dash

assert 'jw.boolean("partyOnlyBoard", (BOARD_CAN_CONTROLLERS & CAN_CTRL_MCP) == 0u);' in api
assert 'jw.boolean("singleCanToggleAvailable", MCP2515_PRESENT);' in api

# ── 12. The live AP gesture route stays off on a party-only board ─────────
#
# continuous_ap_fsm_pure.h is the implementation the firmware includes; the
# older continuous_ap_policy_pure.h is only exercised by a C++ case and must
# not be confused with it.
assert '#include "continuous_ap_fsm_pure.h"' in (ROOT / "T2CAN-Universal-v3.30.3-LP_YL.ino").read_text(encoding="utf-8")
fsm_route = func_body(fsm, "continuousApGestureRoutePure")
assert "vehicleProfileCanAIsBody(p,t)" in fsm_route
# CAN A carries no role under PARTY_ONLY, so the gesture route is None there
# and Advanced EAP cannot latch onto the Party wire on CAN B.
assert can_a_role("VEHICLE_MODEL_3_HIGHLAND", PO) != "VEHICLE_ROLE_BODY"

print("PASS PARTY_ONLY topology contract (role table, board gating, feature gates)")
