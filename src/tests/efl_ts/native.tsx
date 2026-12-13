// Test of the generated native layer: the addon is driven by the integer ids
// of generated/meta.ts, with no JS reactive layer. Needs no npm packages. Runs
// on Bun directly and on Node bundled by tests/bundle.ts. Headless.
import assert from "node:assert/strict";
import { native, type Handle } from "../native.ts";
import { CLASSES } from "../generated/meta.ts";

let failures = 0;
let step = 0;

function check(name: string, fn: () => void): void {
  step++;
  try {
    fn();
    console.log(`ok ${step} - ${name}`);
  } catch (e) {
    failures++;
    console.log(`not ok ${step} - ${name}\n  ${(e as Error).message.replace(/\n/g, "\n  ")}`);
  }
}

/** Run fn and return what it threw (the test fails when nothing is thrown). */
function thrown(fn: () => void): any {
  try {
    fn();
  } catch (e) {
    return e;
  }
  assert.fail("expected an exception");
}

const C = CLASSES;
const P = {
  winName: C.win.props.winName.id,
  rangeValue: C.slider.props.rangeValue.id,
  rangeLimits: C.slider.props.rangeLimits.id,
  orientation: C.box.props.orientation.id,
  text: C.textbox.props.text.id,
  style: C.button.props.style.id,
  hintSizeMin: C.slider.props.hintSizeMin.id,
};

// Before init() every object function reports EFL_NOT_STARTED.
check("object functions throw EFL_NOT_STARTED before init", () => {
  assert.equal(thrown(() => native.create(C.win.id, null, [])).code, "EFL_NOT_STARTED");
  assert.equal(thrown(() => native.alive({} as Handle)).code, "EFL_NOT_STARTED");
});

native.init();

const win = native.create(C.win.id, null, [[P.winName, "native-test"]]);
const box = native.create(C.box.id, win, []);
native.content(win, box, null);
const slider = native.create(C.slider.id, box, []);
const textbox = native.create(C.textbox.id, box, []);

check("rangeLimits then rangeValue round-trip", () => {
  native.set(slider, P.rangeLimits, [0, 10]);
  native.set(slider, P.rangeValue, 4);
  assert.equal(native.get(slider, P.rangeValue), 4);
  assert.deepEqual(native.get(slider, P.rangeLimits), [0, 10]);
});

// "<Eo class name>.<key>: " is how a generated TypeError starts.
const esc = (s: string) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
const named = (h: any, key: string) => new RegExp(`^${esc(native.className(h))}\\.${key}: `);

check("a string for a number prop is a TypeError naming the class and key", () => {
  const e = thrown(() => native.set(slider, P.rangeValue, "x"));
  assert.ok(e instanceof TypeError, String(e));
  assert.match(e.message, named(slider, "rangeValue"));
  assert.match(e.message, /expected number/);
  assert.equal(native.get(slider, P.rangeValue), 4);
});

check("an unknown enum name is a TypeError listing the valid names", () => {
  const e = thrown(() => native.set(box, P.orientation, "sideways"));
  assert.ok(e instanceof TypeError, String(e));
  assert.match(e.message, named(box, "orientation"));
  assert.match(e.message, /horizontal/);
});

check("integer props reject 1.5, 2 ** 40 and NaN with a TypeError naming the key", () => {
  for (const bad of [1.5, 2 ** 40, NaN]) {
    const e = thrown(() => native.set(slider, P.hintSizeMin, [bad, 1]));
    assert.ok(e instanceof TypeError, `${bad}: ${e}`);
    assert.match(e.message, named(slider, "hintSizeMin\\[0\\]"), `${bad}`);
  }
  native.set(slider, P.hintSizeMin, [3, 4]);
  assert.deepEqual(native.get(slider, P.hintSizeMin), [3, 4]);
});

check("a 1-element tuple is a TypeError", () => {
  const e = thrown(() => native.set(slider, P.rangeLimits, [1]));
  assert.ok(e instanceof TypeError, String(e));
  assert.match(e.message, named(slider, "rangeLimits"));
});

check("a prop id of another class is a TypeError, not an Eo error", () => {
  const e = thrown(() => native.set(box, P.rangeValue, 1));
  assert.ok(e instanceof TypeError, String(e));
  assert.match(e.message, /has no property rangeValue/);
});

check("non-ASCII text round-trips byte-exact and unset text reads empty", () => {
  assert.equal(native.get(textbox, P.text), "");
  const s = "Temp\u00e9rature 25\u00b0";
  native.set(textbox, P.text, s);
  assert.equal(native.get(textbox, P.text), s);
});

check("children returns the packed handles in order, as the same handles", () => {
  native.pack(box, slider, null);
  native.pack(box, textbox, null);
  assert.deepEqual(native.children(box), [slider, textbox]);
  assert.strictEqual(native.children(box)[0], slider);
  native.pack(box, slider, null); // moved to the end
  assert.deepEqual(native.children(box), [textbox, slider]);
  native.unpack(box, textbox);
  assert.deepEqual(native.children(box), [slider]);
  native.pack(box, textbox, slider); // before the anchor
  assert.deepEqual(native.children(box), [textbox, slider]);
});

check("construct-only style reaches efl_add", () => {
  const b = native.create(C.button.id, box, [[P.style, "anchor"]]);
  assert.equal(native.get(b, P.style), "anchor");
  const e = thrown(() => native.set(b, P.style, "default"));
  assert.equal(e.code, "EFL_CONSTRUCT_ONLY");
  assert.match(e.message, /Efl\.Ui\.Button\.style can only be set at creation/);
  native.del(b);
});

check("className is the Eo class name", () => {
  assert.equal(native.className(slider), "Efl.Ui.Slider");
  assert.equal(native.className(win), "Efl.Ui.Win");
});

check("create needs a parent with a canvas", () => {
  for (const id of [C.slider.id, C.box.id]) {
    const e = thrown(() => native.create(id, null, []));
    assert.match(e.message, /a parent with a canvas is required/);
  }
  assert.equal(native.stats().live, 4);
});

check("a bad constructor value fails the create and leaves no object", () => {
  const live = native.stats().live;
  const e = thrown(() => native.create(C.slider.id, box, [[P.rangeValue, "x"]]));
  assert.ok(e instanceof TypeError, String(e));
  assert.match(e.message, /rangeValue/);
  assert.equal(native.stats().live, live);
});

check("listen and emit deliver the payload, unlisten stops it", () => {
  const button = native.create(C.button.id, box, []);
  const got: unknown[] = [];
  const id = native.listen(button, C.button.events.onClicked.id, (p) => got.push(p));
  native.emit(button, C.button.events.onClicked.id);
  assert.equal(got.length, 1);
  native.unlisten(button, id);
  native.emit(button, C.button.events.onClicked.id);
  assert.equal(got.length, 1);
  native.del(button);
});

check("after del(win) children are dead and set throws EFL_DEAD", () => {
  native.del(win);
  assert.equal(native.alive(win), false);
  assert.equal(native.alive(slider), false);
  assert.equal(thrown(() => native.set(slider, P.rangeValue, 1)).code, "EFL_DEAD");
  assert.equal(thrown(() => native.get(slider, P.rangeValue)).code, "EFL_DEAD");
});

native.shutdown();

check("object functions throw EFL_NOT_STARTED after shutdown", () => {
  assert.equal(thrown(() => native.alive(win)).code, "EFL_NOT_STARTED");
  assert.equal(thrown(() => native.create(C.win.id, null, [])).code, "EFL_NOT_STARTED");
  assert.equal(thrown(() => native.set(slider, P.rangeValue, 1)).code, "EFL_NOT_STARTED");
});

const gc = () => {
  if (typeof (globalThis as any).Bun !== "undefined") (globalThis as any).Bun.gc(true);
  else (globalThis as any).gc?.();
};

check("shutdown with live listened objects, re-init, GC and shutdown again", () => {
  native.init();
  const w1 = native.create(C.win.id, null, [[P.winName, "native-test-1"]]);
  const b1 = native.create(C.button.id, w1, []);
  const clicked = C.button.events.onClicked.id;
  let calls = 0;
  native.listen(b1, clicked, () => calls++);
  native.shutdown();
  assert.equal(thrown(() => native.alive(b1)).code, "EFL_NOT_STARTED");

  native.init();
  // Handles of the previous session are dead, not dangling.
  assert.equal(native.alive(b1), false);
  assert.equal(native.alive(w1), false);
  assert.equal(thrown(() => native.set(b1, P.text, "x")).code, "EFL_DEAD");
  const w2 = native.create(C.win.id, null, [[P.winName, "native-test-2"]]);
  const b2 = native.create(C.button.id, w2, []);
  assert.notStrictEqual(b2, b1);
  native.emit(b2, clicked);
  gc();
  native.del(b2);
  native.del(w2);
  gc();
  assert.equal(calls, 0);
  native.shutdown();
  gc();
  native.shutdown();
  assert.equal(thrown(() => native.alive(w2)).code, "EFL_NOT_STARTED");
});

console.log(failures ? `${failures} FAILED` : "all ok");
process.exitCode = failures ? 1 : 0;
