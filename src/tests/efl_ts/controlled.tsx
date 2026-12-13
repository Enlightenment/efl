// Controlled inputs: text, check and radio values. The application owns the
// value; whatever the user does natively, the widget shows what the
// application accepted, and our own writes raise no callback.
// Headless: ELM_ENGINE=buffer.
import assert from "node:assert/strict";
import { createSignal, For } from "solid-js";
import { mount, stop, type ENode } from "@enlightenment/efl";
import { emit, poke, prop } from "@enlightenment/efl/testing";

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
  let box: ENode | undefined;
  let tick: ENode | undefined;
  let radios: ENode | undefined;
  const calls = { text: [] as string[], checked: [] as boolean[], radio: [] as number[] };
  const [text, setText] = createSignal("");
  const [checked, setChecked] = createSignal(true);
  const [choice, setChoice] = createSignal(0);

  const app = mount(() => (
    <win text="Controlled">
      <box>
        <textbox
          ref={(el) => (box = el)}
          text={text()}
          onTextChange={(v: string) => {
            calls.text.push(v);
            setText(v.replace(/[^0-9]/g, ""));
          }}
        />
        <check
          ref={(el) => (tick = el)}
          selected={checked()}
          onSelectedChange={(v: boolean) => {
            calls.checked.push(v);
            if (v) setChecked(true); // the application refuses to uncheck
          }}
        />
        <radio-box
          ref={(el) => (radios = el)}
          selectedValue={choice()}
          onSelectedValueChange={(v: number) => {
            calls.radio.push(v);
            setChoice(Math.min(v, 1)); // the application clamps to at most 1
          }}
        >
          <radio stateValue={0} text="zero" />
          <radio stateValue={1} text="one" />
          <radio stateValue={2} text="two" />
        </radio-box>
      </box>
    </win>
  ));
  await settle();

  check("initial values raise no callback", () => {
    assert.equal(calls.text.length + calls.checked.length + calls.radio.length, 0);
    assert.equal(prop(tick!, "selected"), true);
    assert.equal(prop(radios!, "selectedValue"), 0);
  });

  // text: the app keeps digits only
  poke(box!, "text", "12a");
  emit(box!, "onChangedUser");
  await settle();
  check("text: callback got the user's text", () => assert.deepEqual(calls.text, ["12a"]));
  check("text: native shows what the app kept", () => assert.equal(prop(box!, "text"), "12"));
  check("text: writing it back raised no callback", () => assert.equal(calls.text.length, 1));

  setText("345");
  await settle();
  check("text: an app write shows and raises no callback", () => {
    assert.equal(prop(box!, "text"), "345");
    assert.equal(calls.text.length, 1);
  });

  // check: the app refuses to uncheck
  poke(tick!, "selected", false);
  await settle();
  check("check: callback got false", () => assert.deepEqual(calls.checked, [false]));
  check("check: native is checked again", () => assert.equal(prop(tick!, "selected"), true));
  check("check: restoring raised no callback", () => assert.equal(calls.checked.length, 1));

  // radio-box: the app clamps to at most 1
  poke(radios!, "selectedValue", 2);
  await settle();
  check("radio: callback got 2", () => assert.deepEqual(calls.radio, [2]));
  check("radio: native shows the clamped value", () => assert.equal(prop(radios!, "selectedValue"), 1));
  check("radio: restoring raised no callback", () => assert.equal(calls.radio.length, 1));

  setChoice(0);
  await settle();
  check("radio: an app write shows and raises no callback", () => {
    assert.equal(prop(radios!, "selectedValue"), 0);
    assert.equal(calls.radio.length, 1);
  });

  // radios that arrive later: the group's value was written while it had none
  let late: ENode | undefined;
  const lateCalls: number[] = [];
  const [lateItems, setLateItems] = createSignal<number[]>([]);
  const app2 = mount(() => (
    <win text="Late">
      <radio-box ref={(el) => (late = el)} selectedValue={1} onSelectedValueChange={(v: number) => lateCalls.push(v)}>
        <For each={lateItems()}>{(n) => <radio stateValue={n} text={`r${n}`} />}</For>
      </radio-box>
    </win>
  ));
  await settle();
  setLateItems([0, 1]);
  await settle();
  check("late radios: native shows the app's value", () => assert.equal(prop(late!, "selectedValue"), 1));
  check("late radios: no callback for our own writes", () => assert.deepEqual(lateCalls, []));
  app2.dispose();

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
