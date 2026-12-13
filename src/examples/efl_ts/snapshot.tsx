// Open the demo on the real display, drive it into a representative state,
// stay up long enough for a screenshot, then quit.
import { mount, stop } from "@enlightenment/efl";
import { emit, poke, prop } from "@enlightenment/efl/testing";
import { Thermostat, type Refs } from "./app.tsx";

const refs: Refs = { rooms: new Map() };
const app = mount(() => <Thermostat refs={refs} onQuit={() => {}} />);
setTimeout(() => {
  emit(refs.toggle!, "onClicked"); // show rooms
  emit(refs.add!, "onClicked"); // add "Room 4"
  emit(refs.reverse!, "onClicked"); // reverse the list
  poke(refs.slider!, "rangeValue", 27.5); // user drags past the limit
  setTimeout(() => console.log("state:", prop(refs.label!, "text"), prop(refs.toggle!, "text")), 200);
}, 300);
setTimeout(() => {
  app.dispose();
  setImmediate(stop);
}, Number(process.env.SNAPSHOT_MS ?? 2500));
