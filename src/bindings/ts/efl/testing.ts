// Test-only hooks, kept out of the public entry point.
import { CLASSES, type ClassMeta } from "./generated/meta.ts";
import { native, type Handle } from "./native.ts";
import type { ENode } from "./renderer.ts";

export { trace } from "./renderer.ts";
export { native } from "./native.ts";
export type { Handle } from "./native.ts";

function handleOf(node: ENode): Handle {
  if (!node.handle) throw new Error(`<${node.tag}> was not materialized`);
  return node.handle;
}

function metaOf(tag: string): ClassMeta {
  const meta = CLASSES[tag];
  if (!meta) throw new Error(`unknown element <${tag}>`);
  return meta;
}

/** Element tag of a native class name ("Efl.Ui.Slider" -> "slider"). */
function tagOfClass(eoName: string): string {
  for (const [tag, meta] of Object.entries(CLASSES)) if (meta.eoName === eoName) return tag;
  throw new Error(`no element for class ${eoName}`);
}

/** Raise a native event, as the widget would on user input. */
export function emit(node: ENode, eventKey: string): void {
  const ev = metaOf(node.tag).events[eventKey];
  if (!ev) throw new Error(`<${node.tag}> has no event ${eventKey}`);
  native.emit(handleOf(node), ev.id);
}

function propId(tag: string, key: string): number {
  const p = metaOf(tag).props[key];
  if (!p) throw new Error(`<${tag}> has no property ${key}`);
  return p.id;
}

/** Read a property from the native object. */
export function prop(node: ENode, key: string): unknown {
  return native.get(handleOf(node), propId(node.tag, key));
}

/** Write a property to the native object, outside the renderer (a user
 * action, or a deliberate write to a destroyed object). */
export function poke(node: ENode, key: string, value: unknown): void {
  native.set(handleOf(node), propId(node.tag, key), value);
}

/** Element tags of the native children of node, in order. */
export function childTags(node: ENode): string[] {
  return native.children(handleOf(node)).map((c) => tagOfClass(native.className(c)));
}

/** Text of the native children of node, in order. */
export function childTexts(node: ENode): string[] {
  return native.children(handleOf(node)).map((c) => native.get(c, propId(tagOfClass(native.className(c)), "text")) as string);
}
