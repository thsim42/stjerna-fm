#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make the one-file installer page: web/stjerna_page.html with the installer script of Felucca's page
(web/index_pkg.html) and the package inside it, so it opens straight from the downloaded file (no server, no hosting).

  tools/make_dev_installer.py build/felucca.fwsc LABEL OUT.html

LABEL is shown as the version at the bottom of the page (e.g. "Stjerna FM v0.1 (commit)"). Open OUT.html in Chrome or Edge.
"""
import base64
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "web"))
import make_site  # noqa: E402  (same page, same checks as Felucca's published installer)

# the progress: the check (to 8 %), then the FM-1 reading the image (to 45 %, it is quick). After that it writes its flash
# and restarts without a word (~35 s), so once its requests have been quiet for 0.8 s the bar goes on at a steady pace by
# the clock, easing off towards 97 % (the FM-1 never asks for the image's last bytes, so "the last block" cannot start
# it). When the FM-1 is back and has reported its identity (fm1ota.js install / resume), the bar runs to 100 %. The log
# lines carry the time since Install ("+21.4 s write 880"), to tune CREEP_S. Tested in tests/installer_progress_test.mjs
STEP_JS = """let pct = 0;
    const show = (v) => { pct = Math.max(pct, Math.min(100, v)); $("bar").value = pct; paint(pct); };
    let creep = null, finish = null, quiet = null, wrote = false, tStart = Date.now(), tLast = Date.now();
    const CREEP_S = 35;                                  /* the usual flash write + restart */
    const QUIET_MS = 800;                               /* no request for this long while writing: the flash write */
    const creepOn = () => {                              /* a steady pace after the reading: on to 97 %, easing off */
      if (creep || finish) return;
      const t0 = Date.now(), p0 = pct;              /* from where the bar stands: no jump */
      creep = setInterval(() => {
        if (!writing) { clearInterval(creep); creep = null; return; }
        const x = (Date.now() - t0) / 1000 / CREEP_S;    /* 1 at the usual time; on past it, slower and slower */
        show(p0 + (97 - p0) * (x < 0.8 ? x : 0.8 + 0.2 * (1 - Math.exp(-(x - 0.8) * 2))));
      }, 100);
    };
    const step = (k, a, addr) => {
      if (k === "start") tStart = Date.now();
      tLast = Date.now();
      log(`+${((tLast - tStart) / 1000).toFixed(1)} s ${k} ${a ?? ""}`);
      if (!quiet && k !== "done") quiet = setInterval(() => {   /* the FM-1 has gone quiet: it is writing its flash */
        if (!writing) { clearInterval(quiet); quiet = null; return; }
        if (wrote && Date.now() - tLast >= QUIET_MS) creepOn();
      }, 100);
      if (k === "start") { sayK("start"); show(1); }
      if (k === "verify") { sayK("verify"); show(1 + 7 * Math.min(1, a / 74)); }
      if (k === "loader") { sayK("loader"); show(8); }
      if (k === "write") {
        sayK("write"); wrote = true;
        const f = Math.min(1, addr !== undefined ? (addr + 512) / image.length : (a * 512) / image.length);
        if (!creep) show(8 + 37 * f);
        if (f >= 1) creepOn();
      }
      if (k === "reboot") { sayK("reboot"); creepOn(); }
      if (k === "done") {
        if (creep) { clearInterval(creep); creep = null; }
        if (quiet) { clearInterval(quiet); quiet = null; }
        if (finish) return;
        const t0 = Date.now(), p0 = pct;
        finish = setInterval(() => {                      /* the last bit, ~1.5 s */
          const x = Math.min(1, (Date.now() - t0) / 1500);
          show(p0 + (100 - p0) * x);
          if (x >= 1) { clearInterval(finish); finish = null; sayK("done"); }
        }, 50);
      }
    };"""

# the counter: a big 1-100 % number, and the star: a grey outline whose five rays fill with colour from the middle
# out, one after the other, 20 % each
PAINT_JS = """const paint = (pct) => {
  $("num").textContent = Math.max(1, Math.floor(pct + 0.001));
  for (let i = 0; i < 5; i++) {
    const h = 104 * Math.max(0, Math.min(1, (pct - i * 20) / 20));
    const r = $(`fill${i}`); r.setAttribute("y", -12 - h); r.setAttribute("height", h);
  }
  document.body.classList.toggle("full", pct >= 100);
};
"""

CHANGES = [                                         # (in the script of web/index_pkg.html, each found exactly once)
    ('let lang = (navigator.language || "en").toLowerCase().startsWith("ja") ? "ja" : "en";', 'let lang = "en";'),
    ("let image = null;\n", PAINT_JS + "let image = null;\n"),
    ('done: "Done",', 'done: "Done! Unplug it if you like. Press PLAY, then turn a knob.",'),
    ('start: "Starting", verify: "Verifying", loader: "Switching to update mode", write: "Writing",',
     'start: "Here we go. Don\'t unplug!", verify: "Saying hello to the FM-1. Don\'t unplug!", '
     'loader: "Getting ready. Don\'t unplug!", write: "Installing. Don\'t unplug!",'),
    ('reboot: "Restarting",', 'reboot: "Almost there: the FM-1 is restarting. Don\'t unplug yet!",'),
    ('error: "Error: ",', 'error: "Something went wrong. Unplug the USB cable, plug it in again and press Install again. The details: ",'),
    ('denied: "MIDI (SysEx) access was not allowed. Allow MIDI in the site settings (address bar) and press Install again.",',
     'denied: "The browser was not allowed to talk to the FM-1. Click the icon at the left of the address bar, allow MIDI, then press Install again.",'),
    ('notfound: "FM-1 not found. Check the USB cable (a data cable), close other apps that use MIDI, and press Install again.",',
     'notfound: "No FM-1 found. Is it switched on? Use a USB cable that carries data, plug it straight into the computer, close other music programs, and press Install again.",'),
    ('noreturn: "The FM-1 did not come back. Power-cycle it.",',
     'noreturn: "The FM-1 has not reported back after restarting, so it is not confirmed yet. If its screen shows Stjerna FM, it worked. If the screen stays dark after a minute, switch it off and on, then press Install again.",'),
    ('badpkg: "The file to install is damaged. Reload the page.",',
     'badpkg: "The firmware inside this page is damaged. Download it again.",'),
    ("Older firmware needs a Felucca update for complete backups. To restore an archive later, reinstall Felucca and use the editor.",
     "To restore the backup later, install Felucca and use its editor."),
    ("Official firmware cannot open Felucca music.", "Official firmware cannot open that music."),
    ("This Felucca does not support complete backups. Install the current Felucca first.",
     "The firmware on this FM-1 does not support complete backups. Install Stjerna FM first."),
    ("say(`Felucca ${meta.version}`);", '$("ver").textContent = meta.version;'),
    # Install pressed: the page counts; it stopped before 100 %: the button comes back
    ("""  if (writing) return;
  lockInstaller(true);
  let midi;
""", """  if (writing) return;
  lockInstaller(true);
  document.body.classList.remove("again", "full");
  let midi, finished = false;
"""),
    ("""  try {
    const up = new Updater(midi, log);
    const total""", """  document.body.classList.add("run");
  paint(0);
  try {
    const up = new Updater(midi, log);
    const total"""),
    ("""      sayK((await up.resume(image, step, meta.product)) ? "done" : "stopped");
    } else {
      await up.install(image, meta.product, step);
""", """      finished = await up.resume(image, step, meta.product);
      if (!finished) sayK("stopped");
    } else {
      await up.install(image, meta.product, step);
      finished = true;
"""),
    ("""    else sayK("error", e && e.message);
    log(String(e && e.stack || e));
  }
  lockInstaller(false);
""", """    else sayK("error", e && e.message);
    log(String(e && e.stack || e));
  }
  if (!finished) document.body.classList.add("again");
  lockInstaller(false);
"""),
    ("""const total = 74 + 1167;
    const step = (k, a) => {
      log(`${k} ${a ?? ""}`);
      if (k === "start") sayK("start");
      if (k === "verify") { sayK("verify"); $("bar").value = (a / total) * 100; }
      if (k === "loader") sayK("loader");
      if (k === "write") { sayK("write"); $("bar").value = ((74 + a) / total) * 100; }
      if (k === "reboot") sayK("reboot");
      if (k === "done") { $("bar").value = 100; sayK("done"); }
    };""", STEP_JS),
]


def star():
    """the page's star: each ray twice, a grey outline and in colour behind a window (#fillN) that opens outwards"""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import gen_stj_art
    ray = gen_stj_art.star_ray()
    out = ['<svg id="star" viewBox="-108 -112 216 204" role="img" aria-label="The Stjerna FM star"><defs>'
           f'<g id="ray">{ray}</g>'
           + "".join(f'<clipPath id="win{i}"><rect id="fill{i}" x="-40" y="-116" width="80" height="104"/></clipPath>'
                     for i in range(5)) + "</defs>"]
    for i in range(5):
        out.append(f'<g transform="rotate({i * 72})"><g class="out">{ray}</g>'
                   f'<g clip-path="url(#win{i})"><use href="#ray"/></g></g>')
    return "".join(out) + "</svg>"


def script(html):
    """the installer's script out of Felucca's page (web/index_pkg.html), English only, with the changes above"""
    js = html[html.index('<script type="module">'):html.index("</script>") + len("</script>")]
    a, b = js.index("  ja: {"), js.index("  en: {")
    js = js[:a] + js[b:]
    for old, new in CHANGES:
        if js.count(old) != 1:
            raise SystemExit(f"index_pkg.html: {old!r} not found once; update CHANGES in make_dev_installer.py")
        js = js.replace(old, new)
    return js


def main(pkg, label, out):
    raw = Path(pkg).read_bytes()
    product = make_site.product_of(raw)
    if not product.startswith("FM-1_9"):
        raise SystemExit(f"{pkg}: identity {product!r} is not a Felucca-built package (FM-1_9...)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no Felucca loader in it")
    web = make_site.HERE
    html = (web / "stjerna_page.html").read_text(encoding="utf-8")
    html = html.replace("<!--STAR-->", star()).replace("<!--SCRIPT-->", script((web / "index_pkg.html").read_text(encoding="utf-8")))
    lib = "\n".join(make_site.strip_module((web / f).read_text(encoding="utf-8"))
                    for f in ("fm1pkg.js", "fm1ota.js", "fm1backup.js"))
    data = "data:application/octet-stream;base64," + base64.b64encode(raw).decode()
    meta = json.dumps({"version": label, "product": product, "pkg": data})
    for mark, val in (("/*LIB*/", lib), ("/*META*/", meta)):
        if html.count(mark) != 1:
            raise SystemExit(f"index_pkg.html must contain {mark} once; update make_dev_installer.py")
        html = html.replace(mark, val)
    Path(out).write_text(html, encoding="utf-8")
    print(f"installer: {out} ({len(html)} B), {label}, {product}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
