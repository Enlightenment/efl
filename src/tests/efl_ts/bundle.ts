// Bundle a test for Node: same sources, same compiler, so the test proves the
// addon and the renderer run unchanged on both runtimes.
// Usage: bun bundle.ts <entry> <outdir> [nodeps]
// With "nodeps" the Solid plugin (an npm package) is not loaded: for tests
// that use the addon directly.
export {};
const [entry, outdir, mode] = process.argv.slice(2);
const deps = mode !== "nodeps";
const out = await Bun.build({
  entrypoints: [entry],
  outdir,
  target: "node",
  conditions: deps ? ["browser"] : [],
  plugins: deps ? [(await import("../solid-plugin.ts")).solidUniversal] : [],
});
if (!out.success) {
  for (const l of out.logs) console.error(l);
  process.exit(1);
}
