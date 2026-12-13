// Compile .tsx with babel-preset-solid in "universal" mode, pointing the
// generated code at our EFL renderer. Used as a runtime preload (preload.ts)
// and by the Node bundle (tests/bundle.ts).
import type { BunPlugin } from "bun";
import { transformAsync } from "@babel/core";
// @ts-ignore no types shipped
import solid from "babel-preset-solid";
// @ts-ignore no types shipped
import ts from "@babel/preset-typescript";

const renderer = "@enlightenment/efl";

export const solidUniversal: BunPlugin = {
  name: "solid-universal-efl",
  setup(build) {
    build.onLoad({ filter: /\.tsx$/ }, async (args) => {
      const code = await Bun.file(args.path).text();
      const out = await transformAsync(code, {
        filename: args.path,
        presets: [
          [solid, { generate: "universal", moduleName: renderer }],
          [ts, {}],
        ],
      });
      if (process.env.SHOW_COMPILED) console.error(`---- ${args.path}\n${out!.code}\n----`);
      return { contents: out!.code!, loader: "js" };
    });
  },
};
