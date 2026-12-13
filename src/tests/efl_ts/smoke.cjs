// Loop-hosting smoke test: no reactive layer, plain addon calls.
const fs = require("node:fs");
const path = require("node:path");
const efl = require(process.env.EFL_TS_NATIVE || "../efl_native.node");

// Ids come from the generated metadata. Node cannot load TypeScript, so the
// few ids needed are read from the text of generated/meta.ts.
const meta = fs.readFileSync(path.join(__dirname, "..", "generated", "meta.ts"), "utf8");
const gen = /GEN_HASH = "([0-9a-f]+)"/.exec(meta)[1];
if (efl.genHash() !== gen) throw new Error("stale addon: rebuild EFL");
function classBlock(tag) {
  const start = meta.indexOf(`\n  "${tag}": {`);
  if (start < 0) throw new Error(`no class ${tag}`);
  const end = meta.indexOf("\n  },", start);
  return meta.slice(start, end);
}
const classId = (tag) => Number(/\n    id: (\d+),/.exec(classBlock(tag))[1]);
const memberId = (tag, key) => {
  const m = new RegExp(`\\n      ${key}: \\{ id: (\\d+)`).exec(classBlock(tag));
  if (!m) throw new Error(`no member ${tag}.${key}`);
  return Number(m[1]);
};
const t0 = Date.now();
const log = (m) => console.log(`${String(Date.now() - t0).padStart(4)}ms ${m}`);

efl.init();

// Regression guard: the libraries mapped into the process must be the ones of
// the build tree, never a (stale) system-installed EFL.
if (process.env.EFL_TS_EXPECT_LIBDIR) {
  const maps = fs.readFileSync("/proc/self/maps", "utf8");
  const libs = new Set(maps.split("\n").map((l) => l.split(/\s+/)[5]).filter((p) => p && /\/libelementary\.so/.test(p)));
  if (!libs.size) throw new Error("libelementary is not mapped");
  for (const l of libs) {
    if (!l.startsWith(process.env.EFL_TS_EXPECT_LIBDIR + "/")) {
      throw new Error(`libelementary comes from ${l}, expected ${process.env.EFL_TS_EXPECT_LIBDIR}`);
    }
  }
}
const win = efl.create(classId("win"), null, [[memberId("win", "winName"), "smoke"], [memberId("win", "text"), "Smoke"]]);
const box = efl.create(classId("box"), win, []);
efl.content(win, box, null);
const btn = efl.create(classId("button"), box, [[memberId("button", "text"), "Hi"]]);
efl.pack(box, btn, null);
efl.set(win, memberId("win", "size"), [200, 100]);
let clicks = 0;
const clicked = memberId("button", "onClicked");
efl.listen(btn, clicked, () => { clicks++; log("clicked"); });
efl.emit(btn, clicked);

const fired = { timer: false, thread: false, js: false };
const failures = [];
const fail = (why) => { failures.push(why); process.exitCode = 1; console.log(`FAIL: ${why}`); };

const finish = () => {
  clearTimeout(watchdog);
  if (clicks !== 1) fail(`clicks=${clicks}, expected 1`);
  for (const k of Object.keys(fired)) if (!fired[k]) fail(`async path "${k}" did not fire`);
  log(failures.length ? "smoke FAILED" : "smoke ok");
};

let pending = 3;
const done = (which) => {
  fired[which] = true;
  if (--pending) return;
  const cpu0 = process.cpuUsage();
  setTimeout(() => {
    const cpu = process.cpuUsage(cpu0);
    log(`idle 500ms cpu=${((cpu.user + cpu.system) / 1000).toFixed(1)}ms stats=${JSON.stringify(efl.stats())}`);
    efl.del(win);
    log(`after del alive(btn)=${efl.alive(btn)} stats=${JSON.stringify(efl.stats())}`);
    let code = null;
    try { efl.set(btn, memberId("button", "text"), "x"); } catch (e) { code = e.code; log(`dead handle -> ${e.code} ${e.message}`); }
    if (code !== "EFL_DEAD") fail(`set on a dead handle gave code ${code}, expected EFL_DEAD`);
    efl.shutdown();
    log(`shutdown, clicks=${clicks}`);
    finish();
  }, 500);
};
efl.ecoreTimer(0.2, () => { log("ecore timer fired (select-hook timeout path)"); done("timer"); });
efl.threadCall(() => { log("thread call ran (ecore pipe fd path)"); done("thread"); });
setTimeout(() => { log("JS setTimeout fired (runtime loop alive)"); done("js"); }, 100);

// If a path never fires, the loop would hang: fail instead.
const watchdog = setTimeout(() => {
  fail(`timed out, fired=${JSON.stringify(fired)}`);
  try { efl.shutdown(); } catch (e) {}
}, 5000);
