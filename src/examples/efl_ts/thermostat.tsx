// Interactive demo: bun --conditions=browser --preload ./preload.ts examples/thermostat.tsx
import { mount, stop } from "@enlightenment/efl";
import { Thermostat } from "./app.tsx";

const app = mount(() => (
  <Thermostat
    onQuit={() => {
      app.dispose();
      // Let the deletions run through one ecore pass, then release the loop.
      setImmediate(stop);
    }}
  />
));
