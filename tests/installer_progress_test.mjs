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
/* an FM-1 under any name: a device that restarts twice, as the real one, and other gear that must not hear a thing */
class Fake {
  constructor(names, others = [], outs = names) {
    this.names = names; this.outs = outs; this.at = 0; this.inputs = new Map(); this.outputs = new Map(); this.heard = 0; this.early = 0; this.clicked = false; this.log = [];
    others.forEach((n, i) => { this.inputs.set("x" + i, port({ name: n })); this.outputs.set("x" + i, port({ name: n, send: () => { this.heard++; } })); });
    this.plug();
  }
  plug() {
    const n = this.at, input = port({ name: this.names[n] });
    const say = (b, ms = 1) => setTimeout(() => input.onmidimessage && input.onmidimessage({ data: [0xF0, ...pack7(b), 0xF7] }), ms);
    const ask = (addr, len) => { const b = [0, 0x59, 0x30, 0, 0, 0, 0, addr & 255, addr >>> 8 & 255, addr >>> 16 & 255, addr >>> 24, len & 255, len >> 8, 0]; b.push(~b.slice(6).reduce((x, y) => x + y, 0) & 255); say(b); };
    const id = [0, 0x59, 0x11, 0, 0, 0, ...new TextEncoder().encode(["FM-1_900", "ota-FM-1_1", "FM-1_905"][n])];
    while (id.length < 34) id.push(0);
    let asked = 0;
    const next = () => { this.at++; for (const m of [this.inputs, this.outputs]) { m.get("fm" + n).state = "disconnected"; m.delete("fm" + n); } setTimeout(() => this.plug(), 500); };
    const output = port({ name: this.outs[n], send: (d) => {
      if (!this.clicked) this.early++;
      if (d.length === 10) say(id);
      else if (d[1] === 0x22) ask(0, 512);
      else if (++asked < 4) ask(asked * 512, 512);
      else if (asked === 4) { ask(n ? 0xF0000000 : 0xE0000000, 0); } else next();
    } });
    this.inputs.set("fm" + n, input); this.outputs.set("fm" + n, output);
  }
}
const run = async (dev, choose) => {
  const up = new Updater(dev, (t) => dev.log.push(t)), offered = [];
  try {
    await up.meet(choose && (async (names, wrong) => { offered.push(names()); dev.clicked = true; return choose(names(), wrong); }));
    return { offered, got: await up.install(new Uint8Array(4096), "FM-1_905") };
  } catch (e) { return { offered, code: e.code }; }
};
await Promise.all([
  (async () => {
    const d = new Fake(["FM-1", "FM-1", "FM-1"], ["Piano 88"]), r = await run(d, () => null);
    ok(r.got === "FM-1_905" && !r.offered.length && !d.heard, "an FM-1 with its own name: no question");
  })(),
  (async () => {
    const d = new Fake(["Widget A", "Widget B", "Speaker 7"], ["Piano 88", "Drum pad"]), r = await run(d, () => "Widget A");
    ok(r.got === "FM-1_905" && r.offered.length === 1 && r.offered[0].join() === "Piano 88,Drum pad,Widget A", `another name at each restart: one click, and it goes all the way (${r.got || r.code})`);
    ok(!d.heard && !d.early, `  .. nothing sent to the FM-1 before the click, nothing at all to the others (${d.early}, ${d.heard})`);
  })(),
  (async () => {
    const d = new Fake(["MIDIIN2 (Widget)", "MIDIIN3 (Widget)", "MIDIIN2 (Widget)"], ["Piano 88"], ["MIDIOUT2 (Widget)", "MIDIOUT3 (Widget)", "MIDIOUT2 (Widget)"]), r = await run(d, () => "MIDIIN2 (Widget)");
    ok(r.got === "FM-1_905" && !d.heard && !d.early, `in and out with different names (${r.got || r.code})`);
  })(),
  (async () => {
    const d = new Fake(["Left", "Left", "Left"], ["Piano 88"], ["Right", "Right", "Right"]), r = await run(d, () => "Left");
    ok(r.got === "FM-1_905" && !d.heard && !d.early, `  .. with nothing alike (${r.got || r.code})`);
  })(),
  (async () => {
    const d = new Fake(["MIDIIN2 (FM-1)", "MIDIIN2 (FM-1)", "MIDIIN2 (FM-1)"], [], ["MIDIOUT2 (FM-1)", "MIDIOUT2 (FM-1)", "MIDIOUT2 (FM-1)"]), r = await run(d, () => null);
    ok(r.got === "FM-1_905" && !r.offered.length, `an FM-1's name, in and out different: no question (${r.got || r.code})`);
  })(),
  (async () => {
    const d = new Fake(["Widget", "Widget", "Widget"], ["Piano 88"]), wrongs = [];
    const r = await run(d, (names, wrong) => { wrongs.push(wrong); return wrong ? "Widget" : "Piano 88"; });
    ok(r.got === "FM-1_905" && wrongs.join() === ",Piano 88", `the wrong one clicked: it says so, and asks again (${r.got || r.code})`);
  })(),
  (async () => {
    const d = new Fake(["Widget", "Widget", "Widget"], ["Piano 88"]), r = await run(d, () => null);
    ok(r.code === "notfound" && !d.early && !d.heard && d.log.some((t) => /MIDI in: Piano 88, Widget\. MIDI out: Piano 88, Widget/.test(t)), "none of these: 'notfound', nothing sent, every name in the log");
  })(),
  (async () => {
    const d = { inputs: new Map(), outputs: new Map(), log: [] }, r = await run(d, () => "x");
    ok(r.code === "notfound" && !r.offered.length && d.log.some((t) => /MIDI in: none/.test(t)), "no device at all: no list, 'notfound'");
  })(),
]);
console.log(failed ? `${failed} failed` : "ok: 0 failed");
process.exit(failed ? 1 : 0);
