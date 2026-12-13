#!/bin/sh
# Run one runtime test of the TypeScript binding, headless.
#
#   run.sh <bun|node> <test file name> <staged package dir> <deps|nodeps>
#          <bun binary> <node binary>
#
# The binaries are the ones meson found at configure time (either may be
# empty when absent); nothing is searched on PATH or in $HOME here.
#
# "deps" marks a test that needs the npm packages: it exits 77 (skip) while
# the package has no node_modules (ninja efl-ts-deps installs them). Such a
# test runs through the Solid plugin; the others run as plain JavaScript.
#
# VALGRIND=1 runs node (only) under valgrind with --jitless and without
# --expose-gc: V8's conservative stack scan makes valgrind report errors
# inside node itself with it. Leaks are not checked, errors fail (exit 9).
runtime=$1
test=$2
pkg=$3
deps=$4
bun=$5
node=$6

export ELM_ENGINE=buffer
export EFL_RUN_IN_TREE=1
export EFL_TS_NATIVE=$pkg/efl_native.node

# Backstop: the addon carries an absolute RUNPATH to the build tree's
# libraries (src/bindings/ts/meson.build); this keeps a stale system EFL out
# even if that is lost, and tells the test which libraries it must map.
lib=$(cd "$pkg/../../../lib" 2>/dev/null && pwd)
if [ -z "$lib" ]; then
   echo "run.sh: cannot find the build tree libraries from $pkg" >&2
   exit 99
fi
for d in "$lib"/*/; do LD_LIBRARY_PATH=${d%/}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}; done
export LD_LIBRARY_PATH
export EFL_TS_EXPECT_LIBDIR=$lib

cd "$pkg" || exit 99

if [ "$deps" = deps ] && [ ! -d node_modules ]; then
   echo "skip: $pkg/node_modules is missing, run: ninja efl-ts-deps"
   exit 77
fi

case "$runtime" in
   bun)
      if [ "$deps" = deps ]; then
         exec "$bun" --conditions=browser --preload ./preload.ts "tests/$test"
      fi
      exec "$bun" "tests/$test"
      ;;
   node)
      case "$test" in
         *.cjs) exec "$node" "tests/$test" ;;
      esac
      tmp=$(mktemp -d) || exit 99
      trap 'rm -rf "$tmp"' EXIT
      if [ "$deps" = deps ]; then
         "$bun" tests/bundle.ts "$pkg/tests/$test" "$tmp" || exit 99
         opts=--conditions=browser
      else
         "$bun" tests/bundle.ts "$pkg/tests/$test" "$tmp" nodeps || exit 99
         opts=
      fi
      if [ -n "$VALGRIND" ]; then
         valgrind --error-exitcode=9 --errors-for-leak-kinds=none \
            --suppressions="$pkg/tests/valgrind.supp" \
            "$node" --jitless $opts "$tmp/${test%.*}.js"
      else
         "$node" --expose-gc $opts "$tmp/${test%.*}.js"
      fi
      exit $?
      ;;
   *)
      echo "usage: $0 bun|node <test> <package dir> deps|nodeps <bun> <node>" >&2
      exit 99
      ;;
esac
