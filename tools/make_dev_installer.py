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

# the progress is the FM-1's own: it asks for everything it needs, block by block. First the check in the running firmware
# (74 blocks, to 5 %), then the update loader (firmware/loader/ldr_core.c) reads the whole of flash.bin once to check it (to
# 40 %) and its app area a second time, writing each 4 KB as it comes (to 95 %); then it restarts and reports its identity
# (100 %). So the number stands still exactly when the FM-1 does. Nothing heard for 20 s: the page says so and offers to try
# again (the loader asks again by itself every 5 s, three times, and then waits in update mode: both ends can start over).
# The log carries the time since Install. Tested in tests/installer_progress_test.mjs
STEP_JS = """const APP_LO = 0x4000, APP_HI = 0x93000, QUIET_MS = 20000;
    let pct = 0, top = -1, second = false, phase = "", quiet = false, tStart = Date.now(), tLast = Date.now(), n = 0;
    const show = (v) => { pct = Math.max(pct, Math.min(100, v)); $("bar").value = pct; paint(pct); };
    const stamp = () => `+${((Date.now() - tStart) / 1000).toFixed(1)} s`;
    const watch = setInterval(() => {
      if (!writing || phase === "done") { clearInterval(watch); return; }
      const q = Date.now() - tLast;
      if (phase === "reboot") show(95 + 4 * (1 - Math.exp(-q / 6000)));   /* (nothing to count here) */
      if (q >= QUIET_MS && !quiet) { quiet = true; log(`${stamp()} nothing heard for 20 s (${phase})`); sayK("quiet"); }
      document.body.classList.toggle("quiet", quiet);
    }, 250);
    const step = (k, a, addr) => {
      if (k === "start") tStart = Date.now();
      if (quiet) log(`${stamp()} it goes on`);
      if (k !== phase || quiet) sayK(k === "write" && second ? "write2" : k);
      if (k !== phase || (k !== "write" && k !== "verify") || !(++n % 64)) log(`${stamp()} ${k} ${a ?? ""}`);
      tLast = Date.now(); phase = k; quiet = false;
      document.body.classList.remove("quiet");
      if (k === "start") show(1);
      if (k === "verify") show(1 + 4 * Math.min(1, a / 74));
      if (k === "loader") show(5);
      if (k === "write") {
        if (!second && top >= APP_HI - 4096 && addr <= APP_LO + 4096) {   /* (flash.bin starts ~1 KB into the image) */
          second = true; sayK("write2"); log(`${stamp()} checked, writing`);
        }
        top = Math.max(top, addr);
        if (second) show(40 + 55 * Math.min(1, Math.max(0, addr + 512 - APP_LO) / (APP_HI - APP_LO)));
        else show(8 + 32 * Math.min(1, (top + 512) / APP_HI));
      }
      if (k === "reboot") show(95);
      if (k === "done") show(100);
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
  document.title = document.body.classList.contains("run") ? `${Math.max(1, Math.floor(pct + 0.001))} % Stjerna FM` : "Stjerna FM";
};
/* the screen stays on while the page installs */
let awake = null, current = null, retry = false;
const keepAwake = async (on) => {
  try {
    if (!on) { const w = awake; awake = null; if (w) await w.release(); }
    else if (navigator.wakeLock && document.visibilityState === "visible") awake = await navigator.wakeLock.request("screen");
  } catch (_) {}
};
document.addEventListener("visibilitychange", () => {
  if (!writing) return;
  log(document.hidden ? "the page is no longer in front" : "the page is in front again");
  if (!document.hidden) keepAwake(true);
});
$("retry").addEventListener("click", () => {
  if (!writing || !current) return;
  retry = true; current.stop(); document.body.classList.remove("quiet"); sayK("again");
});
/* no FM-1 by its name: the person clicks the one it is. The list follows what is plugged in */
const pick = (names, wrong) => new Promise((give) => {
  let seen = "";
  const end = (name) => { clearInterval(tick); document.body.classList.remove("pick"); sayK(name ? "ask" : "notfound"); give(name); };
  const draw = () => {
    const list = names(), now = list.join("\\n");
    if (now === seen) return;
    seen = now;
    $("devices").replaceChildren(...list.map((name) => {
      const b = document.createElement("button"); b.textContent = name; b.addEventListener("click", () => end(name)); return b;
    }));
  };
  const tick = setInterval(draw, 700);
  $("none").onclick = () => end(null);
  sayK(wrong ? "wrong" : "pick"); draw(); document.body.classList.add("pick");
});
$("copy").addEventListener("click", async () => {
  const text = `${meta.version}\\n${navigator.userAgent}\\n${new Date().toISOString()}\\n${$("log").textContent}`;
  try { await navigator.clipboard.writeText(text); $("copy").textContent = "Copied"; }
  catch (_) {
    const s = getSelection(); s.removeAllRanges(); const g = document.createRange(); g.selectNodeContents($("log")); s.addRange(g);
    $("copy").textContent = "Selected: press Ctrl + C";
  }
  setTimeout(() => { $("copy").textContent = "Copy log"; }, 3000);
});
"""

CHANGES = [                                         # (in the script of web/index_pkg.html, each found exactly once)
    ('let lang = (navigator.language || "en").toLowerCase().startsWith("ja") ? "ja" : "en";', 'let lang = "en";'),
    ("let image = null;\n", PAINT_JS + "let image = null;\n"),
    ('done: "Done",', 'done: "Done! Unplug it if you like. Press PLAY, then turn a knob.",'),
    ('start: "Starting", verify: "Verifying", loader: "Switching to update mode", write: "Writing",',
     'start: "Here we go. Don\'t unplug!", verify: "Saying hello to the FM-1. Don\'t unplug!", '
     'loader: "Getting ready. Don\'t unplug!", write: "Checking the new version. Don\'t unplug!", '
     'write2: "Installing. Don\'t unplug!", '
     'pick: "Which one is your FM-1? The computer sees these. Click it.", '
     'wrong: "That one doesn\'t answer like an FM-1. Click another one, or unplug the FM-1 and plug it in again.", '
     'again: "Trying again...", ask: "If the browser asks about MIDI, say yes.", '
     'quiet: "Nothing from the FM-1 for 20 seconds. Wait a little, or press Try again. If that does not help: unplug it, plug it in, and press Try again.", '
     'busy: "The FM-1 is there, but something else is using it. Close other music programs and other tabs with this page, unplug the FM-1, plug it in again, and press Install again.",'),
    ('reboot: "Restarting",', 'reboot: "Almost there: the FM-1 is restarting. Don\'t unplug yet!",'),
    ('error: "Error: ",', 'error: "Something went wrong. Unplug the USB cable, plug it in again and press Install again. The details: ",'),
    ('denied: "MIDI (SysEx) access was not allowed. Allow MIDI in the site settings (address bar) and press Install again.",',
     'denied: "The browser was not allowed to talk to the FM-1. Click the icon at the left of the address bar, allow MIDI, then press Install again.",'),
    ('notfound: "FM-1 not found. Check the USB cable (a data cable), close other apps that use MIDI, and press Install again.",',
     'notfound: "No FM-1 found. Is it switched on? Use a USB cable that carries data, plug it straight into the computer, close other music programs, and press Install again. Still nothing? Try another USB socket. Then restart the computer and try again.",'),
    ('noreturn: "The FM-1 did not come back. Power-cycle it.",',
     'noreturn: "The FM-1 has not reported back after restarting, so it is not confirmed yet. If its screen shows Stjerna FM, it worked. If the screen stays dark after a minute, switch it off and on, then press Install again.",'),
    ('badpkg: "The file to install is damaged. Reload the page.",',
     'badpkg: "The firmware inside this page is damaged. Download it again.",'),
    ("Older firmware needs a Felucca update for complete backups. To restore an archive later, reinstall Felucca and use the editor.",
     "To restore the backup later, install Felucca and use its editor."),
    ("Official firmware cannot open Felucca music.", "Official firmware cannot open that music."),
    ("This Felucca does not support complete backups. Install the current Felucca first.",
     "The firmware on this FM-1 does not support complete backups. Install Stjerna FM first."),
    ("say(`Felucca ${meta.version}`);", '$("ver").textContent = meta.version; $("vbig").textContent = (/v([0-9][0-9.]*)/.exec(meta.version) || ["", ""])[1]; document.body.classList.add("ready");'),
    # an FM-1 under another name: ask which one it is, once, before anything is sent
    ("    const ota = await up.find((id) => /^ota-/i.test(id.model));\n", "    await up.meet(pick);\n    const ota = await up.find((id) => /^ota-/i.test(id.model));\n"),
    # Install pressed: the page counts; it stopped before 100 %: the button comes back
    ("""  if (writing) return;
  lockInstaller(true);
  let midi;
""", """  if (writing) return;
  lockInstaller(true);
  document.body.classList.remove("again", "full", "quiet");
  let midi, finished = false;
  retry = false; sayK("ask");
"""),
    ("""  try {
    const up = new Updater(midi, log);
    const total""", """  document.body.classList.add("run");
  paint(0);
  keepAwake(true);
  try {
    const up = current = new Updater(midi, log);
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
  current = null; keepAwake(false);
  document.body.classList.remove("quiet");
  if (!finished && !retry) document.body.classList.add("again");
  lockInstaller(false);
  if (!finished && retry) { retry = false; $("go").click(); }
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
