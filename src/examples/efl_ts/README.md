# Thermostat example

A thermostat panel written as a Solid component: a controlled slider, buttons,
and a list of rooms that can be shown, added to, reversed and removed. The
TypeScript binding is beta in EFL 1.30.

- `app.tsx`: the `Thermostat` component.
- `thermostat.tsx`: the interactive program.
- `snapshot.tsx`: drives the component into a representative state, then quits
  (`SNAPSHOT_MS` sets how long it stays up).

## Run it from an installed EFL

```sh
pkg=$(pkg-config --variable=package_dir efl-ts)
mkdir thermostat && cd thermostat
(cd $pkg && bun pm pack --destination "$OLDPWD")
bun add file:$PWD/enlightenment-efl-*.tgz solid-js babel-preset-solid
cp $pkg/examples/*.tsx .
bun --conditions=browser --preload @enlightenment/efl/preload thermostat.tsx
```

If EFL is installed outside the loader's search path, set `LD_LIBRARY_PATH` to
its libdir first. Add `ELM_ENGINE=buffer` to run without a display.

`solid-js` and `babel-preset-solid` are peer dependencies: the application
installs them itself. Install the package from the tarball, not with
`bun add file:$pkg`, which symlinks the files and makes the package load a
second copy of `solid-js`, so signals never update.

## Run it from the build tree

```sh
ninja -C build efl-ts-deps
cd build/src/bindings/ts/package
ELM_ENGINE=buffer EFL_RUN_IN_TREE=1 bun --conditions=browser --preload ./preload.ts examples/thermostat.tsx
```

`LD_LIBRARY_PATH` must list the build tree library directories, as
`src/tests/efl_ts/run.sh` sets it.
