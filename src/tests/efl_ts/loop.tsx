// Loop hardening and the ordering contract: microtasks run after a dispatch,
// nested ecore loops are refused, a throwing handler does not stall the loop,
// handles die with their window. Headless: ELM_ENGINE=buffer.
import assert from "node:assert/strict";
import { mount, stop, type ENode } from "@enlightenment/efl";
import { emit, native, poke } from "@enlightenment/efl/testing";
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

function thrown(fn: () => void): any {
  try {
    fn();
  } catch (e) {
    return e;
  }
  assert.fail("expected an exception");
}

/** The error fn throws, or undefined when it returns normally. */
function caught(fn: () => void): any {
  try {
    fn();
  } catch (e) {
    return e;
  }
  return undefined;
}

const fires = (sec: number, limit: number) =>
  new Promise<boolean>((resolve) => {
    native.ecoreTimer(sec, () => resolve(true));
    setTimeout(() => resolve(false), limit);
  });

const settle = (ms = 30) => new Promise<void>((r) => setTimeout(r, ms));

async function main() {
  let button: ENode | undefined;
  let box: ENode | undefined;
  const clicks: number[] = [];
  const uncaught: unknown[] = [];
  let throwNext = true;

  const app = mount(() => (
    <win winName="loop">
      <box ref={(el) => (box = el)}>
        <button
          ref={(el) => (button = el)}
          text="b"
          onClicked={() => {
            clicks.push(clicks.length);
            if (throwNext) {
              throwNext = false;
              throw new Error("handler boom");
            }
          }}
        />
      </box>
    </win>
  ));
  await settle();

  // Ordering contract: both timers fire inside one dispatch, so the
  // microtask queued by the first has not run when the second runs.
  const order = await new Promise<{ microtaskRanFirst: boolean | undefined }>((resolve) => {
    let microtaskRan = false;
    let seen: boolean | undefined;
    native.ecoreTimer(0.05, () => {
      queueMicrotask(() => (microtaskRan = true));
    });
    native.ecoreTimer(0.05, () => {
      seen = microtaskRan;
    });
    setTimeout(() => resolve({ microtaskRanFirst: seen }), 300);
  });
  check("microtasks do not run between handlers of one dispatch", () => {
    assert.equal(order.microtaskRanFirst, false);
  });

  // Nested loop from top-level JS (no dispatch running): refused.
  check("nestedLoop() throws EFL_NESTED_LOOP quickly", () => {
    const t0 = Date.now();
    const e = thrown(() => native.nestedLoop());
    assert.equal(e.code, "EFL_NESTED_LOOP");
    assert.ok(Date.now() - t0 < 1000);
  });
  const later = await fires(0.05, 1000);
  check("the loop keeps working after a refused nested loop", () => assert.equal(later, true));
  check("ecore nesting seen by the hook during a normal dispatch is 2", () => {
    assert.equal(native.stats().nestMax, 2);
  });

  // Nested loop from inside a dispatch: takes the nesting-level branch.
  const inner = await new Promise<any>((resolve) => {
    native.ecoreTimer(0.05, () => {
      try {
        native.nestedLoop();
        resolve("no error");
      } catch (e) {
        resolve(e);
      }
    });
    setTimeout(() => resolve("timeout"), 1000);
  });
  check("nestedLoop() inside a dispatch throws EFL_NESTED_LOOP to the handler", () => {
    assert.equal(inner?.code, "EFL_NESTED_LOOP");
  });
  const after = await fires(0.05, 1000);
  check("the loop keeps working after the in-dispatch refusal", () => assert.equal(after, true));

  // A native call with no JS-side flush wakes an idle loop.
  await settle(200);
  const fired = await new Promise<number>((resolve) => {
    let n = 0;
    for (let i = 0; i < 5; i++) native.ecoreTimer(0.05, () => n++);
    setTimeout(() => resolve(n), 400);
  });
  check("several timers added on an idle loop all fire", () => assert.equal(fired, 5));
  await settle(200);
  const d0 = native.stats().dispatches;
  let n2 = 0;
  for (let i = 0; i < 5; i++) native.ecoreTimer(0.05, () => n2++);
  await settle(300);
  check("their wakeups are coalesced into a few dispatches", () => {
    assert.equal(n2, 5);
    const grown = native.stats().dispatches - d0;
    assert.ok(grown >= 1 && grown <= 4, `dispatches grew by ${grown}`);
  });

  // Review focus 4: a handler that throws inside a dispatch is an uncaught
  // exception; the rest of that dispatch and later events still run.
  process.on("uncaughtException", (e) => uncaught.push(e));
  let secondRan = false;
  native.ecoreTimer(0.05, () => emit(button!, "onClicked"));
  native.ecoreTimer(0.05, () => (secondRan = true));
  await settle(300);
  check("a throwing handler in a dispatch surfaces once as uncaughtException", () => {
    assert.equal(uncaught.length, 1);
    assert.match(String((uncaught[0] as Error).message), /handler boom/);
  });
  check("the second handler of that dispatch still ran", () => assert.equal(secondRan, true));
  emit(button!, "onClicked");
  await settle();
  check("a later click still reaches its handler", () => {
    assert.equal(clicks.length, 2);
    assert.equal(uncaught.length, 1);
  });
  const stalled = !(await fires(0.05, 1000));
  check("the loop did not stall after the throw", () => assert.equal(stalled, false));

  // The helper must not go blind after a wake it started: chained timers,
  // each added inside the previous callback, run at their own pace instead
  // of one helper timeout (50 ms) apart.
  const CHAIN = 20;
  const chainMs = await new Promise<number>((resolve) => {
    const t0 = Date.now();
    let n = 0;
    const next = () => {
      if (++n === CHAIN) return resolve(Date.now() - t0);
      native.ecoreTimer(0.005, next);
    };
    native.ecoreTimer(0.005, next);
    setTimeout(() => resolve(-1), 5000);
  });
  console.log(`# chained timers: ${CHAIN} x 5 ms took ${chainMs} ms`);
  check("chained in-callback timers are not throttled to 50 ms each", () => {
    assert.ok(chainMs > 0 && chainMs < CHAIN * 25, `took ${chainMs} ms`);
  });

  // Review focus 5: handles after teardown.
  const buttonHandle = button!.handle!;
  app.dispose();
  await settle();
  check("set on a handle of a disposed window throws EFL_DEAD", () => {
    assert.equal(thrown(() => poke(button!, "text", "x")).code, "EFL_DEAD");
    assert.equal(thrown(() => native.set(buttonHandle, CLASSES.button.props.text.id, "x")).code, "EFL_DEAD");
  });
  void box;

  // stop() called from a handler that runs inside a dispatch (a Quit
  // button, onDeleteRequest) defers the teardown until the dispatch ends.
  let quit: ENode | undefined;
  let nest: ENode | undefined;
  const nestSeen: string[] = [];
  mount(() => (
    <win winName="loop-quit">
      <box>
        <button
          ref={(el) => (nest = el)}
          text="nest"
          onClicked={() => {
            try {
              native.nestedLoop();
            } catch (e) {
              nestSeen.push((e as any).code);
            }
          }}
        />
        <button ref={(el) => (quit = el)} text="quit" onClicked={() => stop()} />
      </box>
    </win>
  ));
  await settle();

  // A refusal is reported once, by the call that caused it: the handler
  // sees it from nestedLoop(), the emit around the handler stays quiet.
  const outer = await new Promise<string>((resolve) => {
    native.ecoreTimer(0.02, () => {
      try {
        emit(nest!, "onClicked");
        resolve("no error");
      } catch (e) {
        resolve((e as any).code);
      }
    });
    setTimeout(() => resolve("timeout"), 2000);
  });
  check("a nested-loop refusal is thrown once, not again by the outer emit", () => {
    assert.deepEqual(nestSeen, ["EFL_NESTED_LOOP"]);
    assert.equal(outer, "no error");
  });
  const quitSeen = await new Promise<string>((resolve) => {
    native.ecoreTimer(0.02, () => {
      emit(quit!, "onClicked");
      let after = "no error";
      try {
        native.create(CLASSES.win.id, null, []);
      } catch (e) {
        after = (e as any).code;
      }
      resolve(after);
    });
    setTimeout(() => resolve("timeout"), 2000);
  });
  check("stop() inside a dispatch is safe and later calls see EFL_NOT_STARTED", () => {
    assert.equal(quitSeen, "EFL_NOT_STARTED");
  });
  await settle();
  check("create after stop() throws EFL_NOT_STARTED", () => {
    assert.equal(thrown(() => native.create(CLASSES.win.id, null, [])).code, "EFL_NOT_STARTED");
    assert.equal(thrown(() => native.nestedLoop()).code, "EFL_NOT_STARTED");
  });

  // stop() from a handler reached synchronously from a top-level native
  // call (no ecore dispatch running): EFL is still on the stack, so the
  // teardown must wait until that call returns.
  native.init();
  const clicked = CLASSES.button.events.onClicked.id;
  const syncWin = native.create(CLASSES.win.id, null, [[CLASSES.win.props.winName.id, "sync"]]);
  const syncBtn = native.create(CLASSES.button.id, syncWin, []);
  let syncAfter = "no error";
  native.listen(syncBtn, clicked, () => {
    native.shutdown();
    syncAfter = caught(() => native.create(CLASSES.win.id, null, []))?.code ?? "no error";
  });
  const syncEmit = caught(() => native.emit(syncBtn, clicked));
  check("stop() from a handler of a top-level emit is deferred, not a crash", () => {
    assert.equal(syncEmit, undefined);
    assert.equal(syncAfter, "EFL_NOT_STARTED");
  });

  // init() while a deferred stop() is still pending is refused clearly
  // instead of building a second session on top of the dying one.
  native.init();
  const pendingInit = await new Promise<string>((resolve) => {
    native.ecoreTimer(0.02, () => {
      native.shutdown();
      resolve(caught(() => native.init())?.code ?? "no error");
    });
    setTimeout(() => resolve("timeout"), 2000);
  });
  await settle();
  check("init() during a pending stop() throws EFL_SHUTDOWN_PENDING", () => {
    assert.equal(pendingInit, "EFL_SHUTDOWN_PENDING");
  });
  native.init();
  const restarted = await fires(0.02, 2000);
  check("init() works again once the deferred stop() has finished", () => {
    assert.ok(restarted);
  });
  native.shutdown();

  // The addon's fd sets must be as wide as ecore's: a handler on an fd
  // above 1024 used to overrun the helper's sets or never be seen.
  native.init();
  let highFd = 0;
  const highFired = await new Promise<boolean>((resolve) => {
    highFd = native.highFdWake(1500, () => resolve(true));
    setTimeout(() => resolve(false), 2000);
  });
  check("an fd handler on a descriptor >= 1024 wakes the loop", () => {
    assert.ok(highFd >= 1500);
    assert.equal(highFired, true);
  });
  native.shutdown();

  console.log(`# ${failures ? "FAILED" : "passed"}: ${step - failures}/${step}`);
  process.exitCode = failures ? 1 : 0;
}

main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
  stop();
});
