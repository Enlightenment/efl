// Every generated element can be created bare, under a box in a window (the
// window class itself at the root), materializes as its Eo class, and leaves
// nothing alive once disposed. Headless: ELM_ENGINE=buffer.
import assert from "node:assert/strict";
import { createElement, mount, setProp, stop, type ENode } from "@enlightenment/efl";
import { CLASSES } from "../generated/meta.ts";
import { native } from "@enlightenment/efl/testing";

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

/** Tags that cannot be created bare, with the verified reason. */
const KNOWN_NOT_PLAIN: Record<string, string> = {};

/** Window classes are mounted at the root. */
const WINDOWS = new Set(["win"]);

/** Dynamic tag: JSX tags are static, so build the node by hand. */
function Dyn(props: { tag: string; ref: (n: ENode) => void }) {
  const el = createElement(props.tag) as ENode;
  props.ref(el);
  return el;
}

async function create(tag: string): Promise<{ node?: ENode; error?: string }> {
  let node: ENode | undefined;
  let error: string | undefined;
  const before = native.stats().live;
  let app: { dispose(): void } | undefined;
  try {
    if (WINDOWS.has(tag)) {
      app = mount(() => {
        const el = createElement(tag) as ENode;
        setProp(el, "winName", "t");
        node = el;
        return el;
      });
    } else {
      app = mount(() => (
        <win winName="t">
          <box>
            <Dyn tag={tag} ref={(n) => (node = n)} />
          </box>
        </win>
      ));
    }
    await settle();
    if (!node?.handle) error = "did not materialize";
    else {
      const got = native.className(node.handle);
      if (got !== CLASSES[tag].eoName) error = `class is ${got}, expected ${CLASSES[tag].eoName}`;
    }
  } catch (e) {
    error = (e as Error).message;
  }
  try {
    app?.dispose();
  } catch (e) {
    error ??= "dispose: " + (e as Error).message;
  }
  await settle();
  const live = native.stats().live;
  if (!error && live !== before) error = `${live - before} object(s) leaked after dispose`;
  return { node, error };
}

async function main() {
  const tags = Object.keys(CLASSES);
  for (const t of Object.keys(KNOWN_NOT_PLAIN)) {
    check(`known-not-plain tag <${t}> exists`, () => assert.ok(CLASSES[t], "no such element"));
  }
  let created = 0;
  for (const tag of tags) {
    const { error } = await create(tag);
    const reason = KNOWN_NOT_PLAIN[tag];
    if (reason !== undefined) {
      check(`<${tag}> cannot be created bare (${reason})`, () =>
        assert.ok(error, `<${tag}> now works: remove it from KNOWN_NOT_PLAIN`));
    } else {
      check(`<${tag}> is created as ${CLASSES[tag].eoName} and cleaned up`, () => {
        assert.equal(error, undefined);
      });
      if (!error) created++;
    }
  }
  console.log(`# created ${created}/${tags.length}, ${Object.keys(KNOWN_NOT_PLAIN).length} known not plain`);
  for (const [t, r] of Object.entries(KNOWN_NOT_PLAIN)) console.log(`#   ${t}: ${r}`);
  check("nothing left alive", () => assert.equal(native.stats().live, 0));
  stop();
  console.log(`# ${failures ? "FAILED" : "passed"}: ${step - failures}/${step}`);
  process.exitCode = failures ? 1 : 0;
}

main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
  stop();
});
