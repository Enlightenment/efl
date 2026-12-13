// Public API of @enlightenment/efl.
//
// mount() and stop() are what an application calls. The remaining exports
// are the renderer primitives that code compiled by babel-preset-solid
// (universal mode, moduleName "@enlightenment/efl") imports; applications
// do not use them directly.
export { mount, type App, type ENode } from "./renderer.ts";
export type { Handle } from "./native.ts";
export { stop } from "./loop.ts";
export {
  render,
  effect,
  memo,
  createComponent,
  createElement,
  createTextNode,
  insertNode,
  insert,
  spread,
  setProp,
  mergeProps,
  use,
} from "./renderer.ts";
