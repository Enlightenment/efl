// Scenario test for the vertical slice. Runs unchanged on Bun (directly) and
// on Node (bundled by tests/bundle.ts). Headless: ELM_ENGINE=buffer.
//
// It drives the demo application through native events and checks native
// state, not the JS mirror: what EFL objects exist, what they show, in which
// order, and how many native writes a reactive update costs.
import assert from "node:assert/strict";
import { mount, stop, type ENode } from "@enlightenment/efl";
import { childTexts, emit, native, poke, prop, trace } from "@enlightenment/efl/testing";
import { counters, MAX_ACCEPTED, Thermostat, type Refs } from "../examples/app.tsx";

const runtime = typeof (globalThis as any).Bun !== "undefined" ? "bun" : "node";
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

/** Let microtasks and the coalesced ecore flush run. */
const settle = () => new Promise<void>((r) => setTimeout(r, 30));

const text = (n: ENode | undefined) => prop(n!, "text") as string;
const value = (n: ENode | undefined) => prop(n!, "rangeValue") as number;
const click = (n: ENode | undefined) => emit(n!, "onClicked");
/** A user drag: set the native value outside the renderer, so the changed
 * event is not an echo of our own write. */
const drag = (n: ENode | undefined, v: number) => poke(n!, "rangeValue", v);

/** Run fn, let everything it triggered settle (microtask write-backs, the
 * ecore flush), and return every native write in between. */
async function capture(fn: () => void): Promise<string[]> {
  const writes: string[] = [];
  trace.onWrite = (node, name, v) => writes.push(`${node.tag}.${name}=${JSON.stringify(v)}`);
  try {
    fn();
    await settle();
    return writes;
  } finally {
    trace.onWrite = undefined;
  }
}

async function main() {
  console.log(`# runtime: ${runtime}`);
  const refs: Refs = { rooms: new Map() };
  let quitRequested = false;
  const app = mount(() => <Thermostat refs={refs} onQuit={() => (quitRequested = true)} />);
  await settle();

  const base = native.stats();
  check("component body ran once", () => assert.equal(counters.bodyRuns, 1));
  check("initial native tree", () => {
    // win, box, label, slider, button row box, 3 buttons
    assert.equal(base.live, 8);
    assert.equal(text(refs.label), "Target: 21.0 C");
    assert.equal(value(refs.slider), 21);
    assert.equal(text(refs.toggle), "Show rooms");
  });

  // --- a reactive update writes exactly what changed ---------------------
  let w = await capture(() => click(refs.plus));
  check("click '+' updates label and slider with one write each", () => {
    assert.equal(text(refs.label), "Target: 21.5 C");
    assert.equal(value(refs.slider), 21.5);
    assert.deepEqual(w.sort(), ["slider.rangeValue=21.5", "textbox.text=\"Target: 21.5 C\""]);
  });

  w = await capture(() => {
    click(refs.plus);
    click(refs.minus);
  });
  check("+ then - leaves state as it was; no write for an unchanged slider value at the end", () => {
    assert.equal(text(refs.label), "Target: 21.5 C");
    assert.equal(value(refs.slider), 21.5);
    assert.equal(w.length, 4); // 2 label + 2 slider writes
  });

  // --- controlled slider ------------------------------------------------
  w = await capture(() => drag(refs.slider, 23));
  check("user drag reports through onChange; native keeps the value", () => {
    assert.equal(text(refs.label), "Target: 23.0 C");
    assert.equal(value(refs.slider), 23);
    assert.deepEqual(w, ["textbox.text=\"Target: 23.0 C\""]);
  });

  w = await capture(() => drag(refs.slider, 27.5));
  check(`drag past ${MAX_ACCEPTED} is rejected: slider snaps back to the accepted value`, () => {
    assert.equal(text(refs.label), `Target: ${MAX_ACCEPTED.toFixed(1)} C`);
    assert.equal(value(refs.slider), MAX_ACCEPTED);
  });

  w = await capture(() => drag(refs.slider, 27));
  check("a second rejected drag (state unchanged) still snaps back", () => {
    assert.equal(value(refs.slider), MAX_ACCEPTED);
    assert.deepEqual(w, [`slider.rangeValue=${MAX_ACCEPTED}`]);
  });

  // --- conditional subtree and keyed list -----------------------------------
  click(refs.toggle);
  await settle();
  const shown = native.stats();
  check("<Show> creates the rooms subtree natively, in order", () => {
    assert.equal(text(refs.toggle), "Hide rooms");
    // list box + 3 rooms + row box + add + reverse
    assert.equal(shown.live - base.live, 7);
    const order = childTexts(refs.list!);
    assert.deepEqual(order, ["Kitchen", "Living room", "Bedroom"]);
  });

  click(refs.reverse);
  await settle();
  const reversed = native.stats();
  check("reordering a <For> moves native children, creates and destroys nothing", () => {
    const order = childTexts(refs.list!);
    assert.deepEqual(order, ["Bedroom", "Living room", "Kitchen"]);
    assert.equal(reversed.created, shown.created);
    assert.equal(reversed.deleted, shown.deleted);
  });

  click(refs.add);
  await settle();
  check("adding a room creates one native button at the end", () => {
    const order = childTexts(refs.list!);
    assert.deepEqual(order, ["Bedroom", "Living room", "Kitchen", "Room 4"]);
    assert.equal(native.stats().created, reversed.created + 1);
  });

  const living = refs.rooms.get(2);
  click(living);
  await settle();
  check("removing a room destroys exactly its native button; its handle is dead", () => {
    const order = childTexts(refs.list!);
    assert.deepEqual(order, ["Bedroom", "Kitchen", "Room 4"]);
    assert.equal(native.alive(living!.handle!), false);
    assert.throws(() => poke(living!, "text", "x"), /already destroyed/);
  });

  click(refs.toggle);
  await settle();
  check("hiding the subtree returns to the baseline object count", () => {
    assert.equal(native.stats().live, base.live);
    assert.equal(text(refs.toggle), "Show rooms");
  });

  for (let i = 0; i < 20; i++) {
    click(refs.toggle);
    await settle();
    click(refs.toggle);
    await settle();
  }
  check("20 show/hide cycles leak no native objects", () => assert.equal(native.stats().live, base.live));
  check("component body still ran only once", () => assert.equal(counters.bodyRuns, 1));

  // --- loop behaviour ---------------------------------------------------
  const timerFired = await new Promise<boolean>((resolve) => {
    native.ecoreTimer(0.05, () => resolve(true));
    setTimeout(() => resolve(false), 2000);
  });
  check("an ecore timer wakes the runtime (select-hook timeout path)", () => assert.ok(timerFired));

  const before = native.stats();
  const cpu0 = process.cpuUsage();
  await new Promise((r) => setTimeout(r, 1000));
  const cpu = process.cpuUsage(cpu0);
  const after = native.stats();
  const cpuMs = (cpu.user + cpu.system) / 1000;
  console.log(`# idle 1s: cpu ${cpuMs.toFixed(1)} ms, helper wakeups ${after.wakeups - before.wakeups}, dispatches ${after.dispatches - before.dispatches}`);
  check("idle window does not spin (< 10 helper wakeups per second)", () =>
    assert.ok(after.wakeups - before.wakeups < 10, `wakeups ${after.wakeups - before.wakeups}`),
  );

  // --- shutdown ----------------------------------------------------------
  emit(refs.win!, "onDeleteRequest");
  await settle();
  check("window close request reaches the application", () => assert.ok(quitRequested));
  app.dispose();
  await settle();
  check("dispose destroys every native object", () => assert.equal(native.stats().live, 0));
  stop();

  console.log(`# ${failures ? "FAILED" : "passed"}: ${step - failures}/${step}`);
  process.exitCode = failures ? 1 : 0;
}

main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
  stop();
});
