// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
//
// The FM-1 USB-MIDI update protocol over WebMIDI (after tools/fm1_install.py).
// Step 1: the running firmware (official
// or Felucca) reads parts of the package and stages the update loader. Step 2:
// the loader reads the whole image and writes it. Both steps are "the device
// asks, we answer": cmd 0x30 read requests on the logical image.

const HS_QUERY = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];
const MAXDATA = 512;
// Stjerna FM: a browser slows the timers of a page that is not in front (to one a second, later one a minute), and an
// install waits 10 ms some 2,300 times. A worker's timers are not slowed, so every wait here asks one too; where there is
// none (or it does not answer) the page's own timer does it.
const clock = (() => {
  const wait = new Map();
  let worker = null, n = 0;
  const due = (id) => { const w = wait.get(id); if (w) { wait.delete(id); clearTimeout(w.tm); w.f(); } };
  try {
    worker = new Worker(URL.createObjectURL(new Blob(["onmessage = (e) => setTimeout(() => postMessage(e.data[0]), e.data[1]);"], { type: "text/javascript" })));
    worker.onmessage = (e) => due(e.data);
    worker.onerror = () => { worker = null; };
  } catch (_) { worker = null; }
  return {
    set(f, ms) { const id = ++n; wait.set(id, { f, tm: setTimeout(() => due(id), ms) }); if (worker) worker.postMessage([id, ms]); return id; },
    clear(id) { const w = wait.get(id); if (w) { wait.delete(id); clearTimeout(w.tm); } },
  };
})();
const sleep = (ms) => new Promise((r) => clock.set(r, ms));
const OPEN_MS = 5000;                                  // a port that another program holds may never open
const IS_OTA = (id) => /^ota-/i.test(id.model);
const FM1_NAME = /fm-1|felucca|ota|composite|sinco|usb-midi/i;
// Stjerna FM: some computers call the two directions of one device differently ("MIDIIN2 (FM-1)", "MIDIOUT2 (FM-1)")
const pairName = (s) => (s || "").toLowerCase().replace(/(midi)?(in|out)(put)?(?![a-z])/g, "").replace(/\s+/g, " ").trim();

// errors carry a code the pages translate: notfound, model, stopped, noloader, lost, noreturn,
// mismatch (detail: the identity the device reports), badreq, busy (a port that does not open), again (stop() was called)
function fail(code, msg, detail = "") { const e = new Error(msg); e.code = code; e.detail = detail; return e; }

export function pack7(data) {
  const out = []; let acc = 0, nb = 0;
  for (const b of data) {
    acc |= b << nb; nb += 8;
    while (nb >= 7) { out.push(acc & 0x7F); acc >>>= 7; nb -= 7; }
  }
  if (nb) out.push(acc & 0x7F);
  return out;
}

export function unpack7(s) {
  const out = []; let acc = 0, nb = 0;
  for (const b of s) {
    acc |= (b & 0x7F) << nb; nb += 7;
    while (nb >= 8) { out.push(acc & 0xFF); acc >>>= 8; nb -= 8; }
  }
  return out;
}

function response(addr, data, fl = 0) {
  const len = data.length;
  const body = [0x00, 0x59, 0x30, (len + 8) & 0xFF, ((len + 8) >> 8) & 0xFF, 0, fl,
    addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF,
    len & 0xFF, (len >> 8) & 0xFF, 0, ...data];
  let s = 0;
  for (let i = 6; i < body.length; i++) s += body[i];
  body.push(~s & 0xFF);
  return [0xF0, ...pack7(body), 0xF7];
}

function parseRequest(pkt) {
  if (pkt[0] !== 0xF0 || pkt[pkt.length - 1] !== 0xF7) return null;
  const u = unpack7(pkt.slice(1, -1));
  if (u.length !== 15 || u[0] !== 0 || u[1] !== 0x59 || u[2] !== 0x30) return null;
  let s = 0;
  for (let i = 6; i < 14; i++) s += u[i];
  if ((~s & 0xFF) !== u[14]) return null;
  return { fl: u[6], addr: (u[7] | (u[8] << 8) | (u[9] << 16) | (u[10] << 24)) >>> 0, len: u[11] | (u[12] << 8) | (u[13] << 16) };
}

function parseIdentity(pkt) {
  const d = unpack7(pkt.slice(1, -1));
  if (d.length !== 34 || d[0] !== 0 || d[1] !== 0x59 || d[2] !== 0x11) return null;
  const txt = String.fromCharCode(...d.slice(6, 33)).replace(/\0+$/, "");
  const m = /^([^_]+)_(\d+)$/.exec(txt);
  return m ? { text: txt, model: m[1], version: parseInt(m[2], 10) } : null;
}

// one MIDI in/out pair with a SysEx queue
class Link {
  constructor(input, output) {
    this.input = input; this.output = output; this.q = []; this.waiter = null;
    input.onmidimessage = (ev) => {
      if (ev.data[0] !== 0xF0) return;
      this.q.push(Array.from(ev.data));
      if (this.waiter) { const w = this.waiter; this.waiter = null; w(); }
    };
  }
  get lost() { return this.input.state === "disconnected" || this.output.state === "disconnected"; }
  // false when the port is gone (unplugged): WebMIDI throws on a disconnected output
  send(bytes) {
    try { this.output.send(bytes); return true; } catch (_) { return false; }
  }
  drain() { this.q.length = 0; }
  async read(ms) {
    if (!this.q.length) {
      let tm;
      await Promise.race([new Promise((r) => { this.waiter = r; }), new Promise((r) => { tm = clock.set(r, ms); })]);
      clock.clear(tm);
      this.waiter = null;
    }
    return this.q.shift() || null;
  }
  close() { this.input.onmidimessage = null; }
}

async function handshake(link, tries = 3) {
  link.drain();
  for (let t = 0; t < tries; t++) {
    if (!link.send(HS_QUERY)) return null;
    const end = Date.now() + 1000;
    while (Date.now() < end) {
      const p = await link.read(end - Date.now());
      if (!p) break;
      const id = parseIdentity(p);
      if (id) return id;
    }
  }
  return null;
}

export class Updater {
  constructor(access, log) {
    this.access = access;
    this.log = log || (() => {});
    this.stopped = false; this.stuck = false;
    this.others = null;                                // the names of the other gear, once the FM-1 is known (meet())
    this.clicked = null;                               // the name the person clicked
  }

  // Stjerna FM: what the computer calls the devices it sees now
  names(ports = this.access.inputs) {
    return [...new Set([...ports.values()].filter((p) => p.state !== "disconnected").map((p) => p.name || "(no name)"))];
  }

  // Stjerna FM: who is the FM-1? One with a name we know, else the one the person clicks: pick(() => names, the one that did
  // not answer) gives a name, or null to give up. Nothing is sent to a device with another name before that click. From then on
  // the FM-1 is whatever is not one of the other devices: it restarts twice, and may come back under another name
  async meet(pick) {
    let dev = await this.find(), wrong = null;
    while (!dev && !this.stuck) {
      this.log(`no FM-1 by its name. MIDI in: ${this.names().join(", ") || "none"}. MIDI out: ${this.names(this.access.outputs).join(", ") || "none"}`);
      if (!pick || !this.names().length) return null;
      const name = await pick(() => this.names(), wrong);
      this.check();
      if (!name) return null;
      this.log(`clicked: ${name}`);
      this.clicked = wrong = name;
      dev = await this.find();
      if (!dev) this.clicked = null;
    }
    if (!dev) return null;
    dev.link.close();
    this.others = new Set(this.names().filter((n) => n !== dev.name));
    return dev;
  }
  // may this one be asked whether it is the FM-1?
  mine(name) {
    if (this.clicked !== null && !this.others) return (name || "(no name)") === this.clicked;
    return FM1_NAME.test(name || "") || (this.others !== null && !this.others.has(name || "(no name)"));
  }
  // the outputs that may belong to an input: the same name, or nearly, or (never another device's) any that has no input
  outputs(input) {
    const outs = [...this.access.outputs.values()].filter((o) => o.state !== "disconnected");
    const same = outs.find((o) => o.name === input.name);
    if (same) return [same];
    const near = outs.filter((o) => pairName(o.name) === pairName(input.name));
    if (near.length || (this.clicked === null && !this.others)) return near;
    const ins = this.names().map(pairName);
    return outs.filter((o) => !ins.includes(pairName(o.name)));
  }

  // give up whatever runs: it ends with the code 'again' within a second or so. The device keeps its place: it asks
  // again, or waits in update mode
  stop() { this.stopped = true; }
  check() { if (this.stopped) throw fail("again", "stopped by the person"); }

  // every in/out pair of an FM-1's name (or the one the person clicked) that answers the handshake
  async find(filter) {
    this.stuck = false;
    const all = [...this.access.inputs.values()].filter((i) => i.state !== "disconnected" && this.mine(i.name));   // never probe other gear
    all.sort((a, b) => FM1_NAME.test(b.name || "") - FM1_NAME.test(a.name || ""));
    for (const input of all) for (const output of this.outputs(input)) {
      this.check();
      try {
        const late = {}, open = Promise.all([input.open(), output.open()]);
        open.catch(() => {});
        if (await Promise.race([open, sleep(OPEN_MS).then(() => late)]) === late) {
          this.stuck = true; this.log(`${input.name}: the port does not open`); continue;
        }
      } catch (_) { this.stuck = true; this.log(`${input.name}: the port is taken`); continue; }
      const link = new Link(input, output);
      const id = await handshake(link, 2);
      if (id && (!filter || filter(id))) return { link, id, name: input.name || "(no name)" };
      link.close();
    }
    return null;
  }

  async waitFor(filter, ms) {
    const end = Date.now() + ms;
    while (Date.now() < end) {
      const dev = await this.find(filter);
      if (dev) return dev;
      this.check();
      await sleep(1000);
    }
    return null;
  }

  // serve read requests until the device asks for one of the finish addresses; stops early
  // when the port disappears (lost: true) instead of waiting out idleMs
  async serve(link, image, finishAddr, idleMs, onProgress) {
    let served = 0, last = Date.now();
    for (;;) {
      const pkt = await link.read(1000);
      this.check();
      if (!pkt) {
        if (link.lost) return { served, finished: false, lost: true };
        if (Date.now() - last > idleMs) return { served, finished: false };
        continue;
      }
      const r = parseRequest(pkt);
      if (!r) continue;
      last = Date.now();
      if (r.addr === 0xE0000000 || r.addr === 0xF0000000) {
        link.send(response(r.addr, [...new TextEncoder().encode("success"), 0]));
        if (r.addr === finishAddr) return { served, finished: true };
        continue;
      }
      if (r.len > MAXDATA || r.addr + r.len > image.length) throw fail("badreq", `bad request ${r.addr.toString(16)}+${r.len}`);
      await sleep(10);
      if (!link.send(response(r.addr, Array.from(image.subarray(r.addr, r.addr + r.len)), r.fl))) {
        return { served, finished: false, lost: true };
      }
      served++;
      if (onProgress) onProgress(served, r.addr);
    }
  }

  // full install: running firmware -> loader -> new firmware
  async install(image, product, onStep) {
    const step = onStep || (() => {});
    const dev = await this.find((id) => !IS_OTA(id));
    if (!dev && this.stuck) throw fail("busy", "the FM-1 is there, but its port does not open");
    if (!dev) throw fail("notfound", "FM-1 not found (USB cable, and no other app using it?)");
    const [model] = product.split("_");
    if (dev.id.model !== model) { dev.link.close(); throw fail("model", `the device is ${dev.id.text}, the package is for ${product}`); }
    step("start", dev.id.text);
    dev.link.send(UPGRADE);
    await sleep(2000);
    const s1 = await this.serve(dev.link, image, 0xE0000000, 8000, (n) => step("verify", n));
    dev.link.close();
    if (!s1.finished) throw fail(s1.lost ? "lost" : "stopped", `the device ${s1.lost ? "was disconnected" : "stopped"} after ${s1.served} requests: nothing was written`);
    step("loader");
    await sleep(3000);
    const ota = await this.waitFor((id) => id.model === "ota-" + model, 30000);
    if (!ota) throw fail("noloader", "the update loader did not appear. Replug the USB cable and press Install again: the device stays in update mode until it is finished.");
    const s2 = await this.write(ota, image, step);
    if (!s2.finished) throw fail(s2.lost ? "lost" : "stopped", `the loader ${s2.lost ? "was disconnected" : "stopped"} after ${s2.served} requests. Replug and press Install again to resume.`);
    step("reboot");
    await sleep(3000);
    const back = await this.waitFor((id) => !IS_OTA(id), 40000);
    if (!back) throw fail("noreturn", "the device did not come back: power-cycle it");
    back.link.close();
    if (back.id.text !== product) throw fail("mismatch", `installed, but the device reports ${back.id.text}`, back.id.text);
    step("done", back.id.text);
    return back.id.text;
  }

  // step 2 with the loader found by find()/waitFor()
  async write(ota, image, step) {
    ota.link.send(UPGRADE);
    await sleep(2000);
    const s2 = await this.serve(ota.link, image, 0xF0000000, 180000, (n, addr) => step("write", n, addr));   // (addr: how far into the image)
    ota.link.close();
    return s2;
  }

  // resume: the device is already in update mode (loader) -> true when the write finished
  async resume(image, onStep, product = null) {
    const model = product && product.split("_")[0];
    const ota = await this.find((id) => model ? id.model === "ota-" + model : IS_OTA(id));
    if (!ota) return false;
    const step = onStep || (() => {});
    const result = await this.write(ota, image, step);
    if (!result.finished) return false;
    if (product) {
      step("reboot");
      await sleep(3000);
      const back = await this.waitFor((id) => id.model === model, 40000);
      if (!back) throw fail("noreturn", "The FM-1 did not return after resuming the write.");
      back.link.close();
      if (back.id.text !== product) throw fail("mismatch", "The FM-1 reports a different firmware after resuming.", back.id.text);
      step("done", back.id.text);
    }
    return true;
  }
}
