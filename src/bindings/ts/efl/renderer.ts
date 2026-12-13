// Solid universal renderer over EFL.
//
// Solid gives us fine-grained reactivity: a component body runs once, and
// each reactive expression updates exactly the native property it feeds.
// This file is the host adapter: it maps Solid's tree operations onto Eo
// objects. Three EFL facts shape it:
//
// 1. A canvas object needs a parent that already has a canvas at
//    construction (efl_add fails otherwise). Solid builds subtrees bottom-up
//    and sets static properties after inserting children, so we keep a JS
//    mirror of the tree and create native objects lazily, parents first,
//    when a subtree is attached to a live parent. By then every initial
//    property is known and goes into efl_add() itself, which is also where
//    @construct_only properties have to be set.
// 2. EFL destroys children with their parent, and Solid has no destroy
//    operation. Removing a node destroys its native object (only the top of
//    the removed subtree); a node re-inserted before the microtask runs is a
//    move, not a destruction.
// 3. Native properties are write-only targets: we never observe them. The
//    exception is user input (slider value), handled as a controlled field:
//    report the user's value through onChange, then write the application's
//    value back if it did not accept it. Our own writes are not reported.
import { createRenderer } from "solid-js/universal";
import { native, type Handle } from "./native.ts";
import { CLASSES, type ClassMeta, type PropMeta } from "./generated/meta.ts";
import { requestFlush, start } from "./loop.ts";

export class ENode {
  tag: string;
  props: Record<string, any> = {};
  children: ENode[] = [];
  parent: ENode | undefined;
  /** Text nodes only. */
  text: string | undefined;
  /** Native object, once materialized. */
  handle: Handle | undefined;
  /** The root stands for the main loop: always live, no handle. */
  isRoot = false;
  /** Native listener id per event key. */
  listeners = new Map<string, number>();
  pendingDestroy = false;

  constructor(tag: string) {
    this.tag = tag;
  }
  get isText(): boolean {
    return this.tag === "#text";
  }
  get live(): boolean {
    return this.isRoot || this.handle !== undefined;
  }
}

/** Props consumed by the adapter itself, never sent to the native side. */
const LOCAL = new Set(["part", "ref", "children"]);

function metaOf(node: ENode): ClassMeta {
  const meta = CLASSES[node.tag];
  if (!meta) throw new Error(`unknown element <${node.tag}>`);
  return meta;
}

/** Callback name of a controlled prop: rangeValue -> onRangeValueChange. */
function callbackName(propKey: string): string {
  return "on" + propKey[0].toUpperCase() + propKey.slice(1) + "Change";
}

/** Per class: controlled callback name -> prop key. */
const callbackCache = new Map<ClassMeta, Map<string, string>>();
function callbacksOf(meta: ClassMeta): Map<string, string> {
  let m = callbackCache.get(meta);
  if (!m) {
    m = new Map();
    for (const [k, p] of Object.entries(meta.props)) {
      if (p.controlled !== undefined) m.set(callbackName(k), k);
    }
    callbackCache.set(meta, m);
  }
  return m;
}

function isLocal(meta: ClassMeta, name: string): boolean {
  return LOCAL.has(name) || callbacksOf(meta).has(name);
}

function propOf(node: ENode, meta: ClassMeta, name: string): PropMeta {
  const p = meta.props[name];
  if (!p) throw new Error(`<${node.tag}> has no property ${name}`);
  return p;
}

/** Nonzero while we are writing to native: events it raises are echoes. */
let writing = 0;

/** Observability hook for tests and the inspector: every native property
 * write after creation goes through here. */
export const trace: { onWrite?: (node: ENode, name: string, value: unknown) => void } = {};

function write(node: ENode, name: string, value: unknown): void {
  const id = propOf(node, metaOf(node), name).id;
  trace.onWrite?.(node, name, value);
  writing++;
  try {
    native.set(node.handle!, id, value);
  } finally {
    writing--;
  }
  requestFlush();
}

function textOf(node: ENode, meta: ClassMeta): string | undefined {
  const texts = node.children.filter((c) => c.isText);
  if (!texts.length) return undefined;
  const text = texts.map((t) => t.text ?? "").join("");
  if (meta.text) return text;
  if (text.trim()) throw new Error(`text ${JSON.stringify(text)} cannot be a child of <${node.tag}>`);
  return undefined; // only Solid's markers
}

/** Initial native props of node: construct-only ones for efl_add() itself,
 * the others set right after creation (finalize may reset what was set
 * before it, a window's size for one). Controlled values are returned apart:
 * they land after the other props (a value depends on its range) and after
 * the children (a radio group's value names a child). */
function initialProps(node: ENode, meta: ClassMeta) {
  const ctor: [number, unknown][] = [];
  const plain: [number, unknown][] = [];
  const controlled: [number, unknown][] = [];
  for (const k of Object.keys(node.props)) {
    const v = node.props[k];
    if (v === undefined || isLocal(meta, k) || k in meta.events) continue;
    const p = propOf(node, meta, k);
    if (p.constructOnly) ctor.push([p.id, v]);
    else if (p.controlled !== undefined) controlled.push([p.id, v]);
    else plain.push([p.id, v]);
  }
  const text = textOf(node, meta);
  if (text !== undefined && meta.props.text && !("text" in node.props)) plain.push([meta.props.text.id, text]);
  return { ctor, after: plain, controlled };
}

function listen(node: ENode, eventKey: string): void {
  if (node.listeners.has(eventKey)) return;
  const ev = metaOf(node).events[eventKey];
  if (!ev) throw new Error(`<${node.tag}> has no event ${eventKey}`);
  const id = native.listen(node.handle!, ev.id, (payload?: unknown) => onNativeEvent(node, eventKey, payload));
  node.listeners.set(eventKey, id);
}

function onNativeEvent(node: ENode, eventKey: string, payload?: unknown): void {
  if (writing) return; // echo of our own write
  node.props[eventKey]?.(payload);
  const meta = metaOf(node);
  let touched = false;
  for (const [cb, key] of callbacksOf(meta)) {
    const p = meta.props[key];
    if (p.controlled !== eventKey || !(key in node.props || cb in node.props)) continue;
    node.props[cb]?.(native.get(node.handle!, p.id));
    touched = true;
  }
  // Controlled: once the application had its say, native must show the
  // application's value, whatever the user dragged to.
  if (touched) queueMicrotask(() => restoreControlled(node, eventKey));
}

/** Parents with a restore already queued: a burst of inserts restores once. */
const restoreQueued = new WeakSet<ENode>();

/** A child that arrives after its parent was created may change what the
 * parent's controlled values mean (a radio group's value names a child that
 * did not exist when it was written). Put the application's values back. */
function restoreAfterInsert(parent: ENode): void {
  if (parent.isRoot || restoreQueued.has(parent)) return;
  if (!Object.values(metaOf(parent).props).some((p) => p.controlled !== undefined)) return;
  restoreQueued.add(parent);
  queueMicrotask(() => {
    restoreQueued.delete(parent);
    for (const ev of new Set(Object.values(metaOf(parent).props).map((p) => p.controlled))) {
      if (ev !== undefined) restoreControlled(parent, ev);
    }
  });
}

function restoreControlled(node: ENode, eventKey: string): void {
  if (!node.handle || !native.alive(node.handle)) return;
  const meta = metaOf(node);
  for (const [key, p] of Object.entries(meta.props)) {
    if (p.controlled !== eventKey || node.props[key] === undefined) continue;
    if (native.get(node.handle, p.id) !== node.props[key]) write(node, key, node.props[key]);
  }
}

/** Listen to every event the current props need. Idempotent. */
function wireEvents(node: ENode): void {
  const meta = metaOf(node);
  for (const k of Object.keys(node.props)) {
    if (k in meta.events && node.props[k]) listen(node, k);
  }
  for (const [cb, key] of callbacksOf(meta)) {
    if (key in node.props || cb in node.props) listen(node, meta.props[key].controlled!);
  }
}

/** Create the native object for node (whose parent is live), then its
 * children, top-down. Does not attach node to its parent. */
function materialize(node: ENode, parent: ENode): void {
  if (node.isText || node.handle) return;
  const meta = metaOf(node);
  const { ctor, after, controlled } = initialProps(node, meta);
  node.handle = native.create(meta.id, parent.isRoot ? null : parent.handle!, ctor);
  writing++; // initial values are not user input either
  try {
    for (const [id, v] of after) native.set(node.handle, id, v);
  } finally {
    writing--;
  }
  wireEvents(node);
  for (const child of node.children) {
    if (child.isText) continue;
    materialize(child, node);
    attach(node, child);
  }
  // Rule: a controlled value is applied after the children present at
  // creation; children inserted later get restoreAfterInsert().
  writing++;
  try {
    for (const [id, v] of controlled) native.set(node.handle, id, v);
  } finally {
    writing--;
  }
  requestFlush();
}

function nextLiveSibling(parent: ENode, node: ENode): ENode | undefined {
  const i = parent.children.indexOf(node);
  for (let j = i + 1; j < parent.children.length; j++) {
    const s = parent.children[j];
    if (!s.isText && s.handle) return s;
  }
  return undefined;
}

/** Place node's native object into parent's native object. */
function attach(parent: ENode, node: ENode): void {
  // Attaching can make the parent raise events (a group registering a
  // child): those are not user input.
  writing++;
  try {
    attachNow(parent, node);
  } finally {
    writing--;
  }
}

function attachNow(parent: ENode, node: ENode): void {
  if (parent.isRoot) return; // windows are top-level
  const part: string | undefined = node.props.part;
  switch (metaOf(parent).container) {
    case "pack":
      if (!part) {
        native.pack(parent.handle!, node.handle!, nextLiveSibling(parent, node)?.handle ?? null);
        break;
      }
      native.content(parent.handle!, node.handle!, part);
      break;
    case "content":
      native.content(parent.handle!, node.handle!, part ?? null);
      break;
    default:
      if (!part) throw new Error(`<${parent.tag}> cannot have children`);
      native.content(parent.handle!, node.handle!, part);
  }
  requestFlush();
}

function detach(parent: ENode, node: ENode): void {
  if (parent.isRoot || !parent.handle || !native.alive(parent.handle)) return;
  if (!node.handle || !native.alive(node.handle)) return;
  const part: string | undefined = node.props.part;
  if (metaOf(parent).container === "pack" && !part) native.unpack(parent.handle, node.handle);
  else native.content(parent.handle, null, part ?? null);
  requestFlush();
}

function syncText(node: ENode): void {
  if (!node.handle || "text" in node.props) return;
  const text = textOf(node, metaOf(node));
  if (text !== undefined) write(node, "text", text);
}

function unlink(node: ENode): void {
  const p = node.parent;
  if (!p) return;
  p.children.splice(p.children.indexOf(node), 1);
  node.parent = undefined;
}

export function destroy(node: ENode): void {
  if (node.handle) native.del(node.handle);
  requestFlush();
}

export const {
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
} = createRenderer<ENode>({
  createElement(tag) {
    return new ENode(tag);
  },
  createTextNode(value) {
    const n = new ENode("#text");
    n.text = String(value);
    return n;
  },
  replaceText(node, value) {
    node.text = String(value);
    if (node.parent) syncText(node.parent);
  },
  isTextNode(node) {
    return node.isText;
  },
  setProperty(node, name, value, prev) {
    node.props[name] = value;
    if (!node.handle) return;
    const meta = metaOf(node);
    if (isLocal(meta, name)) {
      if (callbacksOf(meta).has(name)) wireEvents(node);
      return;
    }
    if (name in meta.events) {
      // One native listener per event; it calls whatever handler is current.
      if (value) listen(node, name);
      return;
    }
    const p = propOf(node, meta, name);
    if (p.controlled !== undefined) {
      wireEvents(node);
      if (native.get(node.handle, p.id) === value) return;
    }
    write(node, name, value);
  },
  insertNode(parent, node, anchor) {
    if (anchor === node && node.parent === parent) return; // DOM semantics: a no-op
    const moving = node.parent !== undefined;
    if (moving) unlink(node);
    const i = anchor ? parent.children.indexOf(anchor) : -1;
    if (i < 0) parent.children.push(node);
    else parent.children.splice(i, 0, node);
    node.parent = parent;
    node.pendingDestroy = false;

    if (node.isText) {
      syncText(parent);
      return;
    }
    if (!parent.live) return; // materialized later, with its ancestor
    if (!node.handle) materialize(node, parent);
    attach(parent, node);
    restoreAfterInsert(parent);
  },
  removeNode(parent, node) {
    unlink(node);
    if (node.isText) {
      syncText(parent);
      return;
    }
    if (!node.handle) return;
    detach(parent, node);
    // A keyed list may move a node by removing and re-inserting it: only
    // destroy what is still detached once the current update is over.
    node.pendingDestroy = true;
    queueMicrotask(() => {
      if (node.pendingDestroy && !node.parent) destroy(node);
    });
  },
  getParentNode(node) {
    return node.parent;
  },
  getFirstChild(node) {
    return node.children[0];
  },
  getNextSibling(node) {
    const p = node.parent;
    if (!p) return undefined;
    return p.children[p.children.indexOf(node) + 1];
  },
});

export interface App {
  root: ENode;
  dispose(): void;
}

/** Start the EFL loop (once) and mount a component tree. */
export function mount(code: () => any): App {
  start();
  const root = new ENode("#root");
  root.isRoot = true;
  const teardown = () => {
    // Solid makes no host calls on dispose: tear the windows down here.
    for (const child of [...root.children]) {
      unlink(child);
      destroy(child);
    }
  };
  let disposeSolid: () => void;
  try {
    disposeSolid = render(code, root);
  } catch (e) {
    // A failed construction (an element that cannot be created) must not
    // leave the objects created before it alive: nobody holds the app.
    teardown();
    throw e;
  }
  return {
    root,
    dispose() {
      disposeSolid();
      teardown();
    },
  };
}
