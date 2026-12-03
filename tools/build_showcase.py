#!/usr/bin/env python3
"""Build the static showcase page (web/demo) from the shipped dashboard source.

Feature titles, descriptions and ordering are extracted from
`dashboard_source.html`, so the published
site cannot drift from the firmware that actually ships. Wiring, Wi-Fi and
download sections are static text maintained here.
"""
from __future__ import annotations

import html as H
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "web" / "demo"

GROUPS = ["driving", "lane", "r79", "body", "lab", "system"]
GROUP_LABEL = {
    "en": {"driving": "Driver assist", "lane": "Lane & steering", "r79": "R79 unlock",
           "body": "Body & comfort", "lab": "Lab tools", "system": "System"},
    "zh": {"driving": "驾驶辅助", "lane": "变道与转向", "r79": "R79 解锁",
           "body": "车身与舒适", "lab": "实验室工具", "system": "系统"},
}

# key (id, panel id or selector fragment) -> icon selector used by the theme css
ICON_KEY = {
    "nagSettingsRow": "nag", "isaSuppressionRow": "isa", "driverMonitoringRow": "dms",
    "panelVisionControl": "vision", "blinkSettingsRow": "blink", "panelTlssc": "tlssc",
    "panelLabAutoLaneChange": "alc", "pedalMapSettingsRow": "pedal",
    "apDriveProfileSettingsRow": "apdrv", "batteryPreheatSettingsRow": "preheat",
    "panelR79": "r79", "fsdLabSection": "fsdvis", "countryOverrideSettingsRow": "country",
    "panelUlc": "ulc", "continuousApSettingsRow": "cap", "panelR79ApControl": "r79ap",
    "panelAbout": "about", "panelWireless": "wifi", "panelDiag": "diag",
    "panelLabCapture": "capture", "panelOta": "ota", "rebootRow": "reboot",
    "resetSettingsBtn": "reset", "resetNvsKeepBleBtn": "resets3",
    "factoryResetBtn": "factory", "serviceModeSettingsRow": "service",
}


def theme_icons() -> dict[str, tuple[str, str]]:
    """Parse tint + inline svg uri per icon selector from the theme css."""
    css = (ROOT / "tools" / "t2_ios_theme.css").read_text(encoding="utf-8")
    out = {}
    for m in re.finditer(
            r'body\.t2-2027 (?:#([A-Za-z0-9_]+)|\[data-panel="([^"]+)"\])\{'
            r'--tile:(#[0-9A-Fa-f]{6});--tile-ic:url\("([^"]+)"\)\}', css):
        key = m.group(1) or m.group(2)
        if key in ICON_KEY:
            out[ICON_KEY[key]] = (m.group(3), m.group(4))
    return out


ROW_RE = re.compile(
    r'<div ([^>]*class="[^"]*\blistrow\b[^"]*"[^>]*)>(.*?)'
    r'(?=<div [^>]*class="[^"]*\blistrow\b|</section>)', re.S)
TITLE_RE = re.compile(r'<div class="listkey[^"]*">([^<]+)</div>')
DESC_RE = re.compile(r'<div class="listdesc"[^>]*>([^<]*)</div>')


def load_rows() -> list[dict]:
    src_path = ROOT / "dashboard_source.html"
    src = src_path.read_text(encoding="utf-8")
    a = src.index('<main class="page" data-page="settings">')
    b = src.index("</main>", a)
    seg = src[a:b]

    rows, seen = [], set()
    # Settings holds the ordinary feature card plus a separate "Experimental"
    # card; both belong to the filterable group, so scan each one separately.
    chunks = []
    for anchor in ('id="t2FeatureGroup"', 'id="experimentalSettingsCard"'):
        i = seg.index(anchor)
        j = seg.index("</section>", i)
        chunks.append(seg[i:j])

    for m in (m for chunk in chunks for m in ROW_RE.finditer(chunk)):
        attrs, inner = m.group(1), m.group(2)
        rid = re.search(r'id="([^"]+)"', attrs)
        panel = re.search(r'data-panel="([^"]+)"', attrs)
        grp = re.search(r'data-t2g="([a-z]+)"', attrs)
        title = TITLE_RE.search(inner)
        if not title:
            continue
        # Some rows carry no id at all (R79 / R79 AP control), so fall back to
        # the panel id, then to the row title, as the identity.
        key = (rid.group(1) if rid else (panel.group(1) if panel else
                title.group(1).strip()))
        if key in seen:
            continue
        seen.add(key)
        desc = DESC_RE.search(inner)
        rows.append({
            "key": key,
            "icon": panel.group(1) if panel else key,
            "title": H.unescape(title.group(1).strip()),
            "desc": H.unescape(desc.group(1).strip()) if desc else "",
            "group": grp.group(1) if grp else "lab",
        })
    return rows


def build_copy(lang: str) -> dict:
    if lang == "zh":
        return {
            "lang": "zh-CN",
            "title": "T-2CAN · 微雪 ESP32-S3-CAN-2CH",
            "tagline": "双路 CAN 车辆解锁模块 · 网页控制台",
            "sub": "接 X179 诊断口，两路 CAN 同时在线；上车前 60 秒免重启补发 0x331，"
                   "OTA 回滚兜底，手机可以连车机热点不断网。",
            "install": "刷入固件",
            "demo": "打开在线演示",
            "features_h": "全部功能",
            "features_sub": "下面的条目直接来自固件里的设置页，顺序、名称与设备上完全一致。",
            "wiring_h": "接线 · Model Y X179",
            "wifi_h": "网络",
            "stability_h": "稳定性设计",
            "honest_h": "说清楚：哪些验证过，哪些没有",
            "board": "微雪 ESP32-S3-CAN-2CH / -2CH-U",
            "cta": "先看演示，再决定要不要刷",
            "note_demo": "演示页是离线 mock（不会连接任何设备），用来先看界面和功能项。",
        }
    return {
        "lang": "en",
        "title": "T-2CAN · Waveshare ESP32-S3-CAN-2CH",
        "tagline": "Dual-CAN vehicle unlock module · web console",
        "sub": "Taps the X179 diagnostic connector, reads body + chassis at once, replays "
               "0x331 for the first 60 s after boot so the MCU never needs a manual reboot, "
               "and keeps OTA rollback as a safety net.",
        "install": "Flash firmware",
        "demo": "Open the live demo",
        "features_h": "Every feature",
        "features_sub": "Pulled straight from the firmware's settings page, so names and "
                        "order match the device.",
        "wiring_h": "Wiring · Model Y X179",
        "wifi_h": "Network",
        "stability_h": "Stability work",
        "honest_h": "What is verified and what is not",
        "board": "Waveshare ESP32-S3-CAN-2CH / -2CH-U",
        "cta": "Try the demo first",
        "note_demo": "The demo is an offline mock — it never talks to a device.",
    }


def render(lang: str, version: str, rows: list[dict], icons, upstream: str) -> str:
    c = build_copy(lang)
    zh = lang == "zh"
    labels = GROUP_LABEL[lang]

    # The update checker is not a settings row, so it is not discovered from
    # dashboard_source.html; list it explicitly so the showcase matches the
    # panel users actually see.
    rows = rows + [{
        "key": "panelFwUpdate",
        "icon": "ota",
        "title": "检查更新" if zh else "Check for updates",
        "desc": ("读取发布信息并校验 SHA-256；安装前先停 CAN，默认不自动检查。"
                 if zh else
                 "Reads release metadata and verifies SHA-256; stops CAN before "
                 "installing, and never auto-checks unless enabled."),
        "group": "system",
    }]

    cards = []
    for g in GROUPS:
        items = [r for r in rows if r["group"] == g]
        if not items:
            continue
        inner = []
        for r in items:
            icon_key = ICON_KEY.get(r.get("icon") or r["key"]) or ICON_KEY.get(r["key"], "")
            tint, svg = icons.get(icon_key, ("#8E8E93", ""))
            inner.append(
                '<div class="row"><span class="tile" style="background:{tint};'
                'background-image:url(&quot;{svg}&quot;)"></span>'
                '<div class="txt"><div class="t">{title}</div>'
                '<div class="d">{desc}</div></div></div>'.format(
                    tint=tint, svg=svg, title=H.escape(r["title"]),
                    desc=H.escape(r["desc"])))
        cards.append('<h3 class="gh">{g}</h3><div class="card list">{rows}</div>'.format(
            g=labels[g], rows="".join(inner)))

    wiring = (
        '<div class="card table"><table>'
        '<tr><th>' + ("信号" if zh else "Signal") + '</th><th>X179</th><th>'
        + ("板上端子" if zh else "Board") + '</th></tr>'
        '<tr><td>' + ("底盘 CAN H" if zh else "Chassis CAN H") + '</td><td>13</td><td><code>CAN_1</code> H</td></tr>'
        '<tr><td>' + ("底盘 CAN L" if zh else "Chassis CAN L") + '</td><td>14</td><td><code>CAN_1</code> L</td></tr>'
        '<tr><td>' + ("车身 CAN H" if zh else "Body CAN H") + '</td><td>9</td><td><code>CAN_2</code> H</td></tr>'
        '<tr><td>' + ("车身 CAN L" if zh else "Body CAN L") + '</td><td>10</td><td><code>CAN_2</code> L</td></tr>'
        '</table><p class="note">' +
        ("面板上的 <b>CAN A = 车身</b>、<b>CAN B = 底盘</b> 是固件角色名，和丝印的 1/2 正好相反，"
         "这是正常的。X179-1 不是 12V；不要把 X179-20 的地接到逻辑地。中途分支接入不要贴 120 Ω。"
         if zh else
         "The console labels <b>CAN A = body</b> and <b>CAN B = chassis</b>; those are firmware "
         "roles and are deliberately reversed versus the silkscreen. X179-1 is not 12 V, and "
         "X179-20 must not be tied to logic ground. Leave the 120 Ω footprints unpopulated for a "
         "mid-bus tap.")
        + '</p></div>')

    stability = (
        '<div class="card grid2">'
        '<div><b>' + ("0x331 免重启" if zh else "0x331 no-reboot") + '</b><p>' +
        ("上电 60 秒窗口内主动补发，前 5 秒 20 Hz；车自己发就立刻让位。" if zh else
         "Replays for 60 s after boot, 20 Hz for the first 5 s, then yields the moment the car sends its own frame.")
        + '</p></div>'
        '<div><b>OTA rollback</b><p>' +
        ("新镜像保持 pending-verify，跑满 30 秒且 CAN/web 就绪才确认。" if zh else
         "New images stay pending-verify until 30 s uptime plus CAN and web readiness.")
        + '</p></div>'
        '<div><b>' + ("双热点共存" if zh else "Hotspot + uplink") + '</b><p>' +
        ("AP 与外部 Wi-Fi 同时存在，密码填错也回得去 192.168.4.1。" if zh else
         "AP and STA coexist, so a wrong password still leaves 192.168.4.1 reachable.")
        + '</p></div>'
        '<div><b>t2can.local</b><p>' +
        ("mDNS 在链路变化时重绑，热点或车机热点都能解析。" if zh else
         "mDNS rebinds on link changes and resolves on either network.")
        + '</p></div></div>')

    honest = (
        '<div class="card warn"><b>' + ("未在实车验证" if zh else "Not verified on a car") + '</b><p>' +
        ("CAN 时序、任务优先级、TWAI/XL2515 参数沿用上游 v3.30.3，未做改动。界面和文档改动不涉及总线行为。"
         if zh else
         "CAN timing, task priorities and TWAI/XL2515 parameters are unchanged from upstream "
         "v3.30.3. The UI work is presentation only and does not touch bus behaviour.")
        + '</p></div>')

    return """<!DOCTYPE html>
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#f2f2f7">
<title>{title}</title>
<style>
:root{{--bg:#f2f2f7;--card:#fff;--ink:#0b0b0f;--muted:#72727a;--line:rgba(60,60,67,.12);
--blue:#0a84ff;--green:#34c759;--ok:#1faa4b;--radius:20px;
color-scheme:light dark}}
@media(prefers-color-scheme:dark){{:root{{--bg:#000;--card:#1c1c1e;--ink:#f2f2f7;
--muted:#9a9aa2;--line:rgba(255,255,255,.12)}}}}
*{{box-sizing:border-box}}
body{{margin:0;background:var(--bg);color:var(--ink);
font:15px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI","PingFang SC","Microsoft YaHei",sans-serif}}
.wrap{{max-width:720px;margin:0 auto;padding:28px 16px 72px}}
h1{{font-size:clamp(28px,7vw,38px);line-height:1.08;font-weight:700;letter-spacing:-.035em;margin:0 0 6px}}
.tag{{font-size:13px;color:var(--muted);margin:0 0 14px}}
.sub{{font-size:15px;color:var(--muted);margin:0 0 20px;max-width:56ch}}
.cta{{display:flex;flex-wrap:wrap;gap:10px;margin:0 0 8px}}
.btn{{display:inline-block;padding:12px 18px;border-radius:14px;text-decoration:none;
font-weight:650;font-size:14px;border:1px solid var(--line);color:var(--ink);background:var(--card)}}
.btn.p{{background:var(--blue);border-color:var(--blue);color:#fff}}
.card{{background:var(--card);border-radius:var(--radius);padding:16px 18px;margin:0 0 14px;
box-shadow:0 1px 2px rgba(0,0,0,.04),0 8px 24px -12px rgba(0,0,0,.10)}}
.card.warn{{border-left:3px solid #ff9f0a}}
h2{{font-size:13px;font-weight:600;color:var(--muted);margin:26px 2px 10px;letter-spacing:.01em}}
.gh{{font-size:12px;font-weight:600;color:var(--muted);margin:18px 2px 8px}}
.list{{padding:4px 0}}
.row{{display:grid;grid-template-columns:38px minmax(0,1fr);gap:12px;align-items:center;
padding:11px 18px}}
.row+.row{{box-shadow:inset 0 1px 0 var(--line);margin-left:0}}
.tile{{width:38px;height:38px;border-radius:10px;background-size:19px 19px;background-position:center;
background-repeat:no-repeat}}
.t{{font-weight:500;font-size:15px}}
.d{{font-size:12.5px;color:var(--muted);margin-top:2px}}
table{{width:100%;border-collapse:collapse;font-size:14px}}
th,td{{text-align:left;padding:8px 6px;border-bottom:1px solid var(--line)}}
th{{color:var(--muted);font-weight:600;font-size:12px}}
code{{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:13px}}
.note{{font-size:13px;color:var(--muted);margin:12px 0 0}}
.grid2{{display:grid;grid-template-columns:1fr 1fr;gap:16px}}
.grid2 b{{font-size:14px}}
.grid2 p{{font-size:12.5px;color:var(--muted);margin:4px 0 0}}
footer{{font-size:12px;color:var(--muted);margin-top:28px;line-height:1.7}}
footer a{{color:inherit}}
@media(max-width:520px){{.grid2{{grid-template-columns:1fr}}}}
</style>
</head>
<body>
<main class="wrap">
  <h1>{title}</h1>
  <p class="tag">{tagline} · v{version}</p>
  <p class="sub">{sub}</p>
  <div class="cta">
    <a class="btn p" href="../">{install}</a>
    <a class="btn" href="dashboard.html">{demo}</a>
  </div>

  <h2>{features_h}</h2>
  <p class="sub">{features_sub}</p>
  {cards}

  <h2>{wiring_h}</h2>
  {wiring}

  <h2>{wifi_h}</h2>
  {wifi}

  <h2>{stability_h}</h2>
  {stability}

  <h2>{honest_h}</h2>
  {honest}

  <footer>
    <p>{board} · ESP32-S3R8 · 16 MB flash · 8 MB PSRAM</p>
    <p><a href="https://github.com/zeenwee/waveshare-2plus1can-EAP">zeenwee/waveshare-2plus1can-EAP</a> · <a href="../">中文刷写页</a> · GPL-3.0</p>
    <p class="muted">Upstream: {upstream} · no-reboot idea <a href="https://github.com/baicyber/t2can-no-reboot">baicyber/t2can-no-reboot</a></p>
    <p>{note_demo}</p>
  </footer>
</main>
</body>
</html>
""".format(
        lang=c["lang"], title=c["title"], tagline=c["tagline"], sub=c["sub"],
        install=c["install"], demo=c["demo"], features_h=c["features_h"],
        features_sub=c["features_sub"], wiring_h=c["wiring_h"], wifi_h=c["wifi_h"],
        stability_h=c["stability_h"], honest_h=c["honest_h"], board=c["board"],
        note_demo=c["note_demo"], version=version, cards="\n".join(cards),
        wiring=wiring, stability=stability, honest=honest,
        wifi=WIFI_ZH if zh else WIFI_EN,
        upstream=("<a href=\"https://github.com/06066060606060/" + upstream
                  + "\">06066060606060/" + upstream + "</a>"))

WIFI_ZH = ('<div class="card"><p>模块照旧开自己的热点，同时可以加入一个 2.4 GHz 网络'
           '（家里路由、车机热点、手机热点都行）。连上以后手机留在同一网络里，'
           '边上网边开 <code>http://t2can.local/</code>，不会再出现“连上模块就没网”。</p>'
           '<p class="note">这跟 P4 版的 NAPT 中继不是一回事：这里是模块加入同一网络，'
           '不替手机转发流量，所以 DNS 在有了上行之后立即停止劫持。</p></div>')
WIFI_EN = ('<div class="card"><p>The module still broadcasts its own hotspot and can also join a '
           '2.4 GHz network (home router, car hotspot or phone hotspot). Phone and module then '
           'share one network, so you keep internet while opening '
           '<code>http://t2can.local/</code>.</p>'
           '<p class="note">This is not the P4 build\'s NAPT repeater: the module joins the '
           'network instead of forwarding traffic, so the DNS lure stops as soon as an uplink '
           'exists.</p></div>')


def upstream_slug() -> str:
    """Repository name shown in the "About" panel, reused for the footer."""
    text = (ROOT / "dashboard_source.html").read_text(encoding="utf-8")
    m = re.search(r'github\.com/06066060606060/([A-Za-z0-9_.-]+)', text)
    if not m:
        raise SystemExit("upstream repository name not found in dashboard source")
    return m.group(1)


def main() -> None:
    version = re.search(r'#define FW_VERSION "v([^"]+)"',
                        (ROOT / "T2CAN-Universal-v3.30.3-LP_YL.ino").read_text(
                            encoding="utf-8")).group(1)
    upstream = upstream_slug()
    icons = theme_icons()
    OUT.mkdir(parents=True, exist_ok=True)
    rows = load_rows()
    page = render("zh", version, rows, icons, upstream)
    (OUT / "index.html").write_text(page, encoding="utf-8")
    print(f"index.html: {len(rows)} rows, {len(page)} bytes")


if __name__ == "__main__":
    main()
