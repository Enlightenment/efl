// Main-loop glue on the JS side.
//
// The addon runs ecore iterations on the JS thread whenever ecore has
// something to do (fd ready, timer due). Changes made from JS (a signal
// update writing native properties) do not touch any fd, so ecore would not
// render them until something else woke it. Every native write therefore
// asks for one flush: a single ecore dispatch scheduled with setImmediate,
// coalesced, so a burst of writes from one reactive update renders once.
import { native } from "./native.ts";

let started = false;
let flushQueued = false;

export function start(): void {
  if (started) return;
  native.init();
  started = true;
}

export function requestFlush(): void {
  if (!started || flushQueued) return;
  flushQueued = true;
  setImmediate(() => {
    flushQueued = false;
    if (started) native.iterate();
  });
}

export function stop(): void {
  if (!started) return;
  started = false;
  native.shutdown();
}

export function isStarted(): boolean {
  return started;
}
