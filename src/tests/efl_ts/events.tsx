// Event payloads: a listener receives the converted event info. Headless:
// ELM_ENGINE=buffer.
import assert from "node:assert/strict";
import { mount, setProp, stop, type ENode } from "@enlightenment/efl";
import { emit } from "@enlightenment/efl/testing";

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

const settle = () => new Promise<void>((r) => setTimeout(r, 30));

async function main() {
  let button: ENode | undefined;
  let win: ENode | undefined;
  const clicks: unknown[] = [];
  const sizes: unknown[] = [];

  const app = mount(() => (
    <win
      ref={(el) => (win = el)}
      winName="events"
      size={[100, 100]}
    >
      {/* The window object itself raises no size,changed (the canvas
          resize reaches its content), so the handler sits on the box that
          fills the window. */}
      <box onSizeChanged={(s: [number, number]) => sizes.push(s)}>
        <button ref={(el) => (button = el)} text="b" onClicked={(p: unknown) => clicks.push(p)} />
      </box>
    </win>
  ));
  await settle();

  check("onClicked delivers { repeated, button } as numbers", () => {
    emit(button!, "onClicked");
    assert.equal(clicks.length, 1);
    const p = clicks[0] as { repeated: number; button: number };
    assert.equal(typeof p, "object");
    assert.equal(typeof p.repeated, "number");
    assert.equal(typeof p.button, "number");
  });

  check("setting the window size [300, 200] delivers onSizeChanged to its content with [300, 200]", () => {
    sizes.length = 0;
    setProp(win!, "size", [300, 200]);
  });
  // The resize reaches the content on a later canvas pass: wait for it.
  for (let i = 0; i < 40 && !sizes.length; i++) await settle();
  check("the size event arrived with the new size", () => {
    assert.ok(sizes.length >= 1, "no onSizeChanged");
    assert.deepEqual(sizes[sizes.length - 1], [300, 200]);
  });

  app.dispose();
  await settle();
  stop();
  console.log(`# ${failures ? "FAILED" : "passed"}: ${step - failures}/${step}`);
  process.exitCode = failures ? 1 : 0;
}

main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
  stop();
});
