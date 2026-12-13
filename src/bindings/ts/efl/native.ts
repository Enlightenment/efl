// Typed view of the addon (native/*.c). Classes, properties and events are
// addressed by the integer ids of generated/meta.ts, so the addon holds no
// name tables: its dispatch code is generated from the same Eolian files.
import { createRequire } from "node:module";
import { GEN_HASH } from "./generated/meta.ts";

/** Opaque handle to a live (or destroyed) Eo object. One per Eo object. */
export type Handle = { readonly __efl: unique symbol };

export interface Stats {
  created: number;
  deleted: number;
  live: number;
  dispatches: number;
  iterations: number;
  wakeups: number;
  /** Highest ecore nesting level seen in the loop hook during a dispatch. */
  nestMax: number;
}

/**
 * Errors thrown by the addon carry a `code`: "EFL_DEAD" for a destroyed
 * object, "EFL_NOT_STARTED" for an object function called before init()
 * or after shutdown(), "EFL_NESTED_LOOP" for a nested ecore loop, and
 * "EFL_SHUTDOWN_PENDING" for init() while a deferred shutdown() is still
 * running. Wrong values and unknown properties are TypeErrors.
 */
export interface Native {
  init(): void;
  iterate(): void;
  shutdown(): void;
  /** Hash of the Eolian input the addon was generated from. */
  genHash(): string;
  /** `ctor` pairs are applied before the object is finalized. */
  create(classId: number, parent: Handle | null, ctor: [propId: number, value: unknown][]): Handle;
  set(h: Handle, propId: number, value: unknown): void;
  get(h: Handle, propId: number): unknown;
  listen(h: Handle, eventId: number, fn: (payload?: unknown) => void): number;
  unlisten(h: Handle, listenerId: number): void;
  pack(container: Handle, child: Handle, anchor: Handle | null): void;
  unpack(container: Handle, child: Handle): void;
  content(container: Handle, child: Handle | null, part: string | null): void;
  children(container: Handle): Handle[];
  /** efl_class_name_get, e.g. "Efl.Ui.Slider". */
  className(h: Handle): string;
  del(h: Handle): void;
  alive(h: Handle): boolean;
  // test helpers
  emit(h: Handle, eventId: number): void;
  ecoreTimer(seconds: number, fn: () => void): void;
  threadCall(fn: () => void): void;
  /** An fd handler on a descriptor >= minFd, woken from a thread; returns the fd. */
  highFdWake(minFd: number, fn: () => void): number;
  /** Tries a nested ecore loop: throws EFL_NESTED_LOOP (refused, never spun). */
  nestedLoop(): void;
  stats(): Stats;
}

const require = createRequire(import.meta.url);
const path =
  process.env.EFL_TS_NATIVE ?? require.resolve("@enlightenment/efl/efl_native.node");

export const native: Native = require(path);

if (native.genHash() !== GEN_HASH) throw new Error("stale addon: rebuild EFL");
