// The installer page's progress (tools/make_dev_installer.py STEP_JS) and its helpers in web/fm1ota.js, no browser and no
// hardware. The FM-1's side is what firmware/loader/ldr_core.c asks for: the check in the running firmware, the header and a
// probe, the whole of flash.bin, then the app area again, 4 KB at a time with a pause to write each.
// The number must be real (it stands still when the FM-1 does), never go back, move on all the way and end at 100 only when
// the new version has reported itself. Run from the repo root: node tests/installer_progress_test.mjs
import { readFileSync } from "node:fs";
import vm from "node:vm";
import { Updater, pack7 } from "../web/fm1ota.js";

const src = readFileSync("tools/make_dev_installer.py", "utf8");
const code = src.match(/STEP_JS = """([\s\S]*?)"""/)[1];
let failed = 0;
const ok = (c, what) => { console.log(`${c ? "ok  " : "FAIL"} ${what}`); if (!c) failed++; };

function page() {
  let now = 0, timers = [], id = 0;
  const bar = { value: 0 }, shown = [], said = [], logs = [], cls = new Set();
  const ctx = {
    Date: { now: () => now }, Math,
    setInterval: (f, ms) => { timers.push({ id: ++id, f, ms, next: now + ms }); return id; },
    clearInterval: (i) => { timers = timers.filter((t) => t.id !== i); },
    document: { body: { classList: { toggle: (c, on) => { on ? cls.add(c) : cls.delete(c); }, remove: (c) => cls.delete(c) } } },
    $: () => bar, paint: (p) => { shown.push(p); }, sayK: (k) => said.push(k), log: (t) => logs.push(t), writing: true,
  };
  vm.createContext(ctx);
  vm.runInContext(code + "\nthis.step = step;", ctx);
  const tick = (ms) => { const end = now + ms; while (now < end) { now += 10; for (const t of [...timers]) if (now >= t.next) { t.next += t.ms; t.f(); } } };
  return { step: ctx.step, tick, bar, shown, said, logs, cls, at: () => shown.at(-1) };
}
const FL = 1044, HI = 0x93000, LO = 0x4000;
function first(p, ms = 12) {
  p.step("start", "FM-1_902"); p.tick(2000);
  for (let n = 1; n <= 74; n++) { p.step("verify", n); p.tick(ms); }
  p.step("loader"); p.tick(5000);
  let n = 0;
  for (const a of [0, 512, FL + LO]) { p.step("write", ++n, a); p.tick(ms); }
  for (let a = 0; a < HI; a += 512) { p.step("write", ++n, FL + a); p.tick(ms); }
  return n;
}
function second(p, n, from = LO, to = HI, ms = 12) {
  for (let s = from; s < to; s += 4096) {
    for (let k = 0; k < 4096; k += 512) { p.step("write", ++n, FL + s + k); p.tick(ms); }
    p.tick(150);                                       // (it writes the 4 KB)
  }
  return n;
}
{
  const p = page(), at = [];
  let n = first(p); at.push(p.at());
  n = second(p, n, LO, (LO + HI) / 2 & ~4095); at.push(p.at());
  second(p, n, (LO + HI) / 2 & ~4095); at.push(p.at());
  p.step("reboot"); p.tick(8000); at.push(p.at());
  p.step("done"); at.push(p.at());
  ok(Math.abs(at[0] - 40) < 1 && Math.abs(at[1] - 67) < 2 && Math.abs(at[2] - 95) < 1, `checked 40 %, half written 67 %, written 95 % (${at.map((v) => v.toFixed(1))})`);
  ok(at[3] > 95 && at[3] < 99.5 && at[4] === 100, "  .. 100 % only when the new version has reported itself");
  ok(p.shown.every((v, i) => !i || v >= p.shown[i - 1]), "  .. never back");
  ok(Math.max(...p.shown.map((v, i) => i ? v - p.shown[i - 1] : 0)) <= 5, "  .. no jump over 5 %");
  ok(!p.said.includes("quiet") && ["start", "verify", "loader", "write", "write2", "reboot", "done"].every((k) => p.said.includes(k)), "  .. every step has its words");
  ok(p.logs.length < 80, `  .. a log a person can send (${p.logs.length} lines)`);
}
{
  const p = page();
  const n = second(p, first(p), LO, 0x40000), v = p.at();
  p.tick(19000);
  ok(p.at() === v && !p.cls.has("quiet"), "the FM-1 stands still: so does the number");
  p.tick(2000);
  ok(p.at() === v && p.cls.has("quiet") && p.said.at(-1) === "quiet", "  .. after 20 s the page says so and offers Try again");
  second(p, n, 0x40000);
  ok(!p.cls.has("quiet") && p.said.at(-1) === "write2" && p.at() > 94, "  .. it goes on: the offer goes, the number moves");
}
/* web/fm1ota.js: a port that never opens; Try again */
const port = (extra) => ({ name: "FM-1", state: "connected", open: async () => {}, send() {}, onmidimessage: null, ...extra });
const access = (i, o) => ({ inputs: new Map([["i", i]]), outputs: new Map([["o", o]]) });
{
  const t0 = Date.now(), up = new Updater(access(port({ open: () => new Promise(() => {}) }), port()));
  let code = "";
  try { await up.install(new Uint8Array(1024), "FM-1_900"); } catch (e) { code = e.code; }
  const t = Date.now() - t0;
  ok(code === "busy" && t > 4000 && t < 7000, `a port that does not open: 'busy' after 5 s (${code}, ${t} ms)`);
}
{
  const input = port(), id = [0, 0x59, 0x11, 0, 0, 0, ...new TextEncoder().encode("FM-1_900")];
  while (id.length < 34) id.push(0);
  const output = port({ send(d) { if (d[1] === 0) setTimeout(() => input.onmidimessage({ data: [0xF0, ...pack7(id), 0xF7] }), 1); } });
  const up = new Updater(access(input, output));
  let code = "";
  setTimeout(() => up.stop(), 2500);
  const t0 = Date.now();
  try { await up.install(new Uint8Array(1024), "FM-1_900"); } catch (e) { code = e.code; }
  ok(code === "again" && Date.now() - t0 < 4000, `Try again ends a silent install at once (${code}, ${Date.now() - t0} ms)`);
}
console.log(failed ? `${failed} failed` : "ok: 0 failed");
process.exit(failed ? 1 : 0);
