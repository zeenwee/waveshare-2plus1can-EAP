#!/usr/bin/env python3
"""Inject the iOS-grouped presentation layer into the Chinese dashboard source.

Only three things are added: one <style> block at the end of <head>, one filter
strip above the "Features" card, and one small script that tags rows with a
category. No element ids, routes, data attributes used by the firmware, or
event handlers are modified. Re-running is idempotent.
"""
from __future__ import annotations
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[1]
THEME = (ROOT / "tools" / "t2_ios_theme.css").read_text(encoding="utf-8")

STYLE_BEGIN = "<!-- T2CAN-IOS-THEME:BEGIN -->"
STYLE_END = "<!-- T2CAN-IOS-THEME:END -->"

T = {
    "en": {"label": "Functions", "empty": "Nothing in this group.", "features": "Features",
           "chips": [("all", "All"), ("driving", "Assist"), ("lane", "Lane & steering"),
                     ("r79", "R79"), ("body", "Body & climate"), ("lab", "Lab"),
                     ("system", "System")]},
    "zh": {"label": "功能", "empty": "这一组暂时没有可显示的项。", "features": "功能",
           "chips": [("all", "全部"), ("driving", "驾驶辅助"), ("lane", "变道与转向"),
                     ("r79", "R79 解锁"), ("body", "车身与舒适"), ("lab", "实验室"),
                     ("system", "系统")]},
}

GROUPS = {
    "nagSettingsRow": "driving", "isaSuppressionRow": "driving",
    "driverMonitoringRow": "driving", "batteryPreheatSettingsRow": "body",
    "blinkSettingsRow": "lane", "pedalMapSettingsRow": "lane",
    "apDriveProfileSettingsRow": "lane", "continuousApSettingsRow": "lane",
    "countryOverrideSettingsRow": "r79", "fsdLabSection": "lab",
    "rebootRow": "system", "resetSettingsBtn": "system",
    "resetNvsKeepBleBtn": "system", "factoryResetBtn": "system",
    "serviceModeSettingsRow": "system",
}
PANELS = {
    "panelVisionControl": "driving", "panelTlssc": "driving",
    "panelLabAutoLaneChange": "lane", "panelUlc": "lane",
    "panelR79": "r79", "panelR79ApControl": "r79", "panelCountry": "r79",
    "panelFsdVisualisation": "lab", "panelLabCapture": "lab",
    "panelAbout": "system", "panelWireless": "system", "panelDiag": "system",
    "panelOta": "system",
}

SCRIPT = r"""<script id="t2FilterScript">(function(){
  const rows=document.querySelectorAll('#t2FeatureGroup .listrow,#experimentalSettingsCard .listrow');
  const byId=%s,byPanel=%s;
  rows.forEach(r=>{
    let g=byId[r.id];
    if(!g&&r.querySelector('#s3xyFeatureToggle'))g='body';
    if(!g){const p=r.querySelector('[data-panel]')||r.closest('[data-panel]');
      if(p)g=byPanel[p.getAttribute('data-panel')];}
    if(g)r.setAttribute('data-t2g',g);
  });
  const strip=document.getElementById('t2FeatureFilters');
  const empty=document.getElementById('t2FilterEmpty');
  function apply(kind){
    let shown=0;
    rows.forEach(r=>{const on=kind==='all'||r.getAttribute('data-t2g')===kind;
      r.classList.toggle('t2Filtered',!on);if(on)shown++;});
    if(empty)empty.style.display=shown?'none':'';
    strip.querySelectorAll('button').forEach(b=>
      b.setAttribute('aria-pressed',String(b.getAttribute('data-t2-filter')===kind)));
  }
  strip.addEventListener('click',e=>{const b=e.target.closest('button[data-t2-filter]');
    if(b)apply(b.getAttribute('data-t2-filter'));});
})();</script>"""

# marker used to tag rows in the static HTML (so filtering works before JS runs)
def statically_tag(seg: str) -> str:
    """Tag rows with their filter group.

    Every `<div class="listrow ...">` start tag gets exactly one `data-t2g`,
    and a pre-existing value is replaced instead of appended. `strip_previous`
    removes only the attribute, so this stays idempotent even for rows that
    have no element id (several Experimental rows are like that).
    """
    row_re = re.compile(r'<div ([^>]*class="[^"]*\blistrow\b[^"]*"[^>]*)>')
    attr_re = re.compile(r'\s+data-t2g="[a-z0-9]+"')

    def replace(match: re.Match) -> str:
        attrs = attr_re.sub("", match.group(1))
        rid = re.search(r'id="([^"]+)"', attrs)
        panel = re.search(r'data-panel="([^"]+)"', attrs)
        grp = (GROUPS.get(rid.group(1)) if rid else None) or \
              (PANELS.get(panel.group(1)) if panel else None)
        if grp is None and 'id="s3xyFeatureToggle"' in attrs.replace(" ", ""):
            grp = "body"
        return '<div %s%s>' % (attrs, ' data-t2g="%s"' % grp if grp else "")

    # The S3XY row carries the toggle in a child, not in its own attributes.
    seg = seg.replace('<div class="listrow"><div><div class="listkey">S3XY',
                      '<div class="listrow" data-t2g="body"><div><div class="listkey">S3XY')
    return row_re.sub(replace, seg)


def strip_previous(html: str) -> str:
    html = re.sub(re.escape(STYLE_BEGIN) + r".*?" + re.escape(STYLE_END) + r"\n?", "", html, flags=re.S)
    html = re.sub(r'<div class="sectionhead" id="t2FilterHead">.*?id="t2FilterEmpty"[^>]*>[^<]*</div>\n?',
                  "", html, flags=re.S)
    html = re.sub(r'<script id="t2FilterScript">[\s\S]*?</script>\n?', "", html)
    html = re.sub(r' data-t2g="[a-z0-9]+"', "", html)
    # our structural markers only; "System" cards keep the firmware's own markup
    html = html.replace('<section class="card" id="t2FeatureGroup">', '<section class="card">')
    html = html.replace(' data-t2-in-group="1"', "")
    html = html.replace('<div class="sectionhead" data-t2-old-head="1">', '<div class="sectionhead">')
    return html


def inject(path: pathlib.Path, lang: str) -> None:
    t = T[lang]
    html = strip_previous(path.read_text(encoding="utf-8"))

    html = html.replace("</head>",
                        STYLE_BEGIN + '\n<style id="T2CAN_IOS_THEME">\n' + THEME
                        + "</style>\n" + STYLE_END + "\n</head>", 1)

    # 1) anchor on the exact "Features" header of the settings page
    pstart = html.index('<main class="page" data-page="settings">')
    pend = html.index("</main>", pstart)
    seg = html[pstart:pend]

    head = ('<div class="sectionhead"><div class="sectiontitle">' + t["features"] + '</div>'
            '<div class="sectionnote">')
    hidx = seg.index(head)
    hend = seg.index('</div></div>', hidx) + len('</div></div>')
    card = seg.index('<section class="card">', hend)
    # The strip already labels this block, so drop the old header row too.
    # Keep the old header in the markup (so re-runs stay idempotent) but mark it
    # so the stylesheet can hide it behind the new filter strip.
    seg = (seg[:hidx]
           + seg[hidx:hend].replace('<div class="sectionhead">', '<div class="sectionhead" data-t2-old-head="1">', 1)
           + seg[hend:card]
           + '<section class="card" id="t2FeatureGroup">'
           + seg[card + len('<section class="card">'):])
    seg = seg.replace('<section class="card" id="experimentalSettingsCard">',
                      '<section class="card" id="experimentalSettingsCard" data-t2-in-group="1">', 1)
    seg = statically_tag(seg)

    # 2) filter strip above that card
    chips = "".join('<button type="button" data-t2-filter="%s" aria-pressed="%s">%s</button>'
                    % (k, "true" if k == "all" else "false", label) for k, label in t["chips"])
    strip = ('<div class="sectionhead" id="t2FilterHead"><div class="sectiontitle">%s</div></div>'
             '<div class="t2Filters" id="t2FeatureFilters" role="group">%s</div>'
             '<div class="t2FilterEmpty" id="t2FilterEmpty">%s</div>'
             % (t["label"], chips, t["empty"]))
    seg = seg.replace('<section class="card" id="t2FeatureGroup">',
                      strip + '\n<section class="card" id="t2FeatureGroup">', 1)

    # 3) filter script right after the Experimental card
    by_id = "{" + ",".join('"%s":"%s"' % kv for kv in GROUPS.items()) + "}"
    by_panel = "{" + ",".join('"%s":"%s"' % kv for kv in PANELS.items()) + "}"
    marker = '</section>\n<div class="sectionhead"><div class="sectiontitle">'
    si = seg.index(marker, seg.index('id="experimentalSettingsCard"'))
    cut = seg.index("</section>", si) + len("</section>")
    seg = seg[:cut] + "\n" + (SCRIPT % (by_id, by_panel)) + seg[cut:]

    html = html[:pstart] + seg + html[pend:]
    path.write_text(html, encoding="utf-8")
    print("injected", path.name, len(html))


def main() -> None:
    inject(ROOT / "dashboard_source.html", "zh")


if __name__ == "__main__":
    main()
