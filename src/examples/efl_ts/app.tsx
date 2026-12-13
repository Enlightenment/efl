// The demo application: a thermostat panel. Written once, used by the
// interactive demo (examples/thermostat.tsx) and the scenario test.
import { createSignal, For, Show } from "solid-js";
import type { ENode } from "@enlightenment/efl";

export interface Room {
  id: number;
  name: string;
}

/** Element references the test drives. */
export interface Refs {
  win?: ENode;
  label?: ENode;
  slider?: ENode;
  minus?: ENode;
  plus?: ENode;
  toggle?: ENode;
  list?: ENode;
  add?: ENode;
  reverse?: ENode;
  rooms: Map<number, ENode>;
}

export const MAX_ACCEPTED = 25;

export const counters = { bodyRuns: 0 };

export function Thermostat(props: { onQuit: () => void; refs?: Refs }) {
  counters.bodyRuns++;
  const refs: Refs = props.refs ?? { rooms: new Map() };
  const [target, setTarget] = createSignal(21);
  const [showRooms, setShowRooms] = createSignal(false);
  const [rooms, setRooms] = createSignal<Room[]>([
    { id: 1, name: "Kitchen" },
    { id: 2, name: "Living room" },
    { id: 3, name: "Bedroom" },
  ]);
  let nextId = 4;

  // Application policy: the device accepts at most MAX_ACCEPTED, although
  // the slider goes higher. The slider is controlled, so a drag past the
  // limit snaps back.
  const accept = (v: number) => setTarget(Math.min(MAX_ACCEPTED, Math.round(v * 2) / 2));

  return (
    <win ref={(el) => (refs.win = el)} winName="thermostat" text="Reactive EFL" size={[360, 420]} onDeleteRequest={props.onQuit}>
      <box>
        <textbox ref={(el) => (refs.label = el)} editable={false}>
          Target: {target().toFixed(1)} C
        </textbox>
        <slider
          ref={(el) => (refs.slider = el)}
          rangeLimits={[16, 28]}
          rangeStep={0.5}
          rangeValue={target()}
          onRangeValueChange={accept}
          hintWeight={[1, 0]}
        />
        <box orientation="horizontal">
          <button ref={(el) => (refs.minus = el)} onClicked={() => accept(target() - 0.5)}>
            -
          </button>
          <button ref={(el) => (refs.plus = el)} onClicked={() => accept(target() + 0.5)}>
            +
          </button>
          <button ref={(el) => (refs.toggle = el)} onClicked={() => setShowRooms((s) => !s)}>
            {showRooms() ? "Hide rooms" : "Show rooms"}
          </button>
        </box>
        <Show when={showRooms()}>
          <box ref={(el) => (refs.list = el)}>
            <For each={rooms()}>
              {(room) => (
                <button
                  ref={(el) => refs.rooms.set(room.id, el)}
                  onClicked={() => setRooms((rs) => rs.filter((r) => r.id !== room.id))}
                >
                  {room.name}
                </button>
              )}
            </For>
          </box>
          <box orientation="horizontal">
            <button
              ref={(el) => (refs.add = el)}
              onClicked={() => setRooms((rs) => [...rs, { id: nextId, name: `Room ${nextId++}` }])}
            >
              Add room
            </button>
            <button ref={(el) => (refs.reverse = el)} onClicked={() => setRooms((rs) => [...rs].reverse())}>
              Reverse
            </button>
          </box>
        </Show>
      </box>
    </win>
  );
}
