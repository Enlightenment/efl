#!/bin/sh
# Check the installed package works outside the build tree.
#
#   installed.sh <bun> <meson> <build root>
#
# Skipped (77) unless EFL_TS_INSTALLED_CHECK=1: it installs all of EFL into a
# temporary DESTDIR, which is slow and not wanted in every test run. It also
# needs network access: the temporary application runs "bun install", which
# resolves the dependencies of the installed package.json from the registry
# (or Bun's cache). When that fails the test is skipped (77) with a message.
#
# The installed tree is tested as it is installed: EFL_RUN_IN_TREE is
# cleared, and EFL finds its engines and themes from the location of the
# libraries it loaded. The addon carries no RUNPATH, so LD_LIBRARY_PATH
# points at the installed libdir, as it would for an unregistered prefix.
bun=$1
meson=$2
build=$3

if [ "$EFL_TS_INSTALLED_CHECK" != 1 ]; then
   echo "skip: set EFL_TS_INSTALLED_CHECK=1 to install EFL and test the installed package"
   exit 77
fi

tmp=$(mktemp -d) || exit 99
trap 'rm -rf "$tmp"' EXIT

"$meson" install -C "$build" --no-rebuild --quiet --destdir "$tmp/dest" || exit 99

pkgdir=$(echo "$tmp"/dest/*/lib*/*/efl-ts-1 "$tmp"/dest/*/lib*/efl-ts-1)
for d in $pkgdir; do [ -f "$d/package.json" ] && inst=$d; done
if [ -z "$inst" ]; then
   echo "installed.sh: no efl-ts-1 directory under $tmp/dest" >&2
   exit 99
fi
if [ -e "$inst/node_modules" ] || [ -e "$inst/tests" ]; then
   echo "installed.sh: the install contains node_modules or tests" >&2
   exit 1
fi

# A project outside the tree. The installed package is packed and installed
# like a published one, so its own dependency list is what gets resolved; the
# application depends on solid-js and babel-preset-solid itself (peers of the
# package). A tarball is used because "file:<dir>" makes Bun symlink the files,
# and the package would then resolve solid-js from its real path, load a
# second copy and never update.
proj=$tmp/project
mkdir -p "$proj" "$tmp/pack"
(cd "$inst" && "$bun" pm pack --destination "$tmp/pack" >/dev/null) || exit 99
tgz=$(echo "$tmp"/pack/*.tgz)
cat > "$proj/package.json" <<JSON
{
  "name": "efl-ts-installed-check",
  "private": true,
  "type": "module",
  "dependencies": {
    "@enlightenment/efl": "file:$tgz",
    "babel-preset-solid": "^1.9",
    "solid-js": "^1.9"
  }
}
JSON
if ! (cd "$proj" && "$bun" install >"$tmp/install.log" 2>&1); then
   cat "$tmp/install.log"
   echo "skip: bun install failed (no network access to the registry?)"
   exit 77
fi
cp -r "$inst/examples" "$proj/examples"

unset EFL_RUN_IN_TREE
export ELM_ENGINE=buffer
export SNAPSHOT_MS=1000
LD_LIBRARY_PATH=$(dirname "$inst")${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export LD_LIBRARY_PATH

# The thermostat, driven for one second, then closed.
cd "$proj" || exit 99
out=$("$bun" --conditions=browser --preload @enlightenment/efl/preload examples/snapshot.tsx 2>&1)
rc=$?
echo "$out"
if [ $rc -ne 0 ]; then
   echo "installed.sh: the example exited with $rc" >&2
   exit 1
fi
case "$out" in
   *"state: "*) ;;
   *) echo "installed.sh: the example did not report its state" >&2; exit 1 ;;
esac
exit 0
