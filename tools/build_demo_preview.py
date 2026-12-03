#!/usr/bin/env python3
"""Build an offline dashboard preview from the current production source."""

import argparse
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]





def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--lang", choices=("zh",), default="zh", help=argparse.SUPPRESS)
    parser.add_argument(
        "--step",
        choices=("vehicle", "topology", "turn"),
        default="vehicle",
        help="which setup-wizard step the preview should land on",
    )
    args = parser.parse_args()

    html = (ROOT / "dashboard_source.html").read_text(encoding="utf-8")

    # Prefer the offline shim that ships with the published demo; it implements
    # the full current API surface. Fall back to the older simulator.
    shim_path = ROOT / "tools" / "demo_api_snippet.js"
    mock = (shim_path if shim_path.is_file()
            else ROOT / "tools" / "v38_preview_mock.js").read_text(encoding="utf-8")
    # The preview sidebar is gone. It injected an "AP state" control that
    # the firmware never had, which made the demo look different from the
    # product. The page now starts at the real first-boot setup instead.
    html = html.replace(
        "</head>",
        '<script id="v38-production-preview-api">\n' + mock + "</script>\n</head>",
        1,
    )
    # A headless screenshot cannot click, so the preview drives the setup
    # wizard itself. This is preview-only tooling: the injected script is not
    # part of the shipped firmware.
    driver = """<script id="t2can-preview-driver">
(()=>{
  const q=new URLSearchParams(location.search);
  const step=q.get('previewStep')||'__PREVIEW_STEP__';
  if(step&&step!=='vehicle'){
    const pick=(sel,ms)=>setTimeout(()=>{const el=document.querySelector(sel);if(el)el.click();},ms);
    if(step==='topology')pick('.vehicleChoice[data-vehicle="MODEL_3_HIGHLAND"]',700);
    if(step==='turn'){
      pick('.vehicleChoice[data-vehicle="MODEL_3_HIGHLAND"]',700);
      pick('.topologyChoice[data-topology="PARTY_ONLY"]',1400);
    }
  }
  const page=q.get('previewPage');
  if(page)setTimeout(()=>{const nav=document.querySelector('.navbtn[data-page="'+page+'"]');if(nav)nav.click();},900);
})();
</script>
"""
    html = html.replace("</head>", driver.replace("__PREVIEW_STEP__", args.step) + "</head>", 1)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(html, encoding="utf-8")
    print(f"preview={args.output} bytes={args.output.stat().st_size} step={args.step}")


if __name__ == "__main__":
    main()
