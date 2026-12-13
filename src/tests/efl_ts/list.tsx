// Keyed list moves: the native order must follow the JS order, and a move
// must neither create nor destroy native objects. Headless: ELM_ENGINE=buffer.
import assert from "node:assert/strict";
import { createSignal, For } from "solid-js";
import { mount, stop, type ENode } from "@enlightenment/efl";
import { childTexts, native } from "@enlightenment/efl/testing";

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
  let list: ENode | undefined;
  const [items, setItems] = createSignal<string[]>(["a", "b", "c", "d"]);
  const app = mount(() => (
    <win text="List">
      <box ref={(el) => (list = el)}>
        <For each={items()}>{(name) => <button>{name}</button>}</For>
      </box>
    </win>
  ));
  await settle();

  const order = () => childTexts(list!);
  /** Apply a new order, settle, and compare native order and counters. */
  async function step_(name: string, next: string[], destroyed = 0) {
    const before = native.stats();
    setItems(next);
    await settle();
    const after = native.stats();
    check(`${name}: native order follows`, () => assert.deepEqual(order(), next));
    check(`${name}: ${destroyed ? "destroys exactly " + destroyed : "creates and destroys nothing"}`, () => {
      assert.equal(after.created, before.created);
      assert.equal(after.deleted - before.deleted, destroyed);
    });
  }

  check("initial order", () => assert.deepEqual(order(), ["a", "b", "c", "d"]));
  await step_("reverse of 4", ["d", "c", "b", "a"]);
  setItems(["a", "b", "c", "d", "e"]); // grows to 5 items (creates one)
  await settle();
  await step_("reverse of 5", ["e", "d", "c", "b", "a"]);
  await step_("swap of two neighbours", ["e", "c", "d", "b", "a"]);
  await step_("last item to the front", ["a", "e", "c", "d", "b"]);
  await step_("removal of a middle item", ["a", "e", "d", "b"], 1);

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
