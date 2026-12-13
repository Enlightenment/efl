#!/bin/bash
# Header hygiene checker for the unified (Efl.*) API.
#
# Installs the headers into a temporary destdir and then, against the
# *installed* headers only:
#
#   1. compiles every generated unified header (efl_*.eo.h / efl_*.eot.h) after
#      its library's public umbrella, with the beta API and every @protected
#      guard the headers themselves mention switched on -- the widest surface a
#      consumer can ask for. A failure means the header depends on something the
#      umbrella does not provide, which every consumer then has to work around by
#      hand.
#   2. greps the same headers for legacy Evas_/Elm_/Ecore_Evas tokens outside
#      comments. A unified header may not require a legacy type.
#   3. reads every installed header, generated or hand-written, and the
#      hand-written headers of src/bin/eolian_mono (which are not installed),
#      for two faults a compiler cannot see: a doxygen block followed by
#      another comment rather than by a declaration, which documents nothing,
#      and an #include repeated on one conditional path.
#
# Usage: scripts/check-headers.sh [build-dir]     (default: build)
#
# The build directory has to be configured and built already: only the
# headers are installed (meson install --no-rebuild --tags devel), nothing is
# rebuilt.
#
# Exit status: 0 when clean, 1 when a check found something, 77 when the
# environment cannot run it (no build directory, no meson, no usable
# compiler), which is what meson reports as "skipped", and 99 on an error of
# the script itself.
#
# Known blind spots:
#   - an #include repeated inside a later #ifdef, or placed once outside and
#     once inside a conditional, is not reported
#   - the legacy token scan relies on GCC's -fpreprocessed, so the script is
#     skipped with another compiler

set -u

BUILD_DIR="${1:-build}"
SOURCE_DIR=$(cd "$(dirname "$0")/.." && pwd)
CC="${CC:-cc}"

if [ ! -f "$BUILD_DIR/build.ninja" ]; then
   echo "no meson build found in '$BUILD_DIR'" >&2
   exit 77
fi
if ! command -v meson > /dev/null 2>&1; then
   echo "meson is not in the PATH" >&2
   exit 77
fi
if ! command -v "$CC" > /dev/null 2>&1; then
   echo "no C compiler '$CC'" >&2
   exit 77
fi
if "$CC" -dM -E -x c /dev/null 2>/dev/null | grep -q '__clang__'; then
   echo "'$CC' is clang, the legacy token scan needs GCC" >&2
   exit 77
fi

DESTDIR=$(mktemp -d)
trap 'rm -rf "$DESTDIR"' EXIT

echo "== installing the headers into $DESTDIR"
if ! meson install -C "$BUILD_DIR" --no-rebuild --tags devel --destdir "$DESTDIR" --quiet \
     > "$DESTDIR/install.log" 2>&1; then
   echo "install failed:" >&2
   tail -20 "$DESTDIR/install.log" >&2
   exit 99
fi

ROOT=$(dirname "$(find "$DESTDIR" -type d -name 'eina-1' | head -1)")
if [ -z "$ROOT" ] || [ ! -d "$ROOT" ]; then
   echo "could not locate the installed include root" >&2
   exit 99
fi

INC=""
for d in $(find "$ROOT" -maxdepth 2 -type d | grep -v -- '-cxx-'); do
   INC="$INC -I$d"
done

# every @protected guard the installed unified headers mention, so that
# protected declarations are exposed too
PROTECTED="$DESTDIR/protected.h"
grep -rhoE '\bEFL_[A-Z0-9_]+_PROTECTED\b' "$ROOT"/*/efl_*.eo.h 2>/dev/null |
   sort -u | sed 's/^/#define /; s/$/ 1/' > "$PROTECTED"
echo "== $(wc -l < "$PROTECTED") protected guards enabled"

# library directory -> public umbrella header to include first
umbrella_for()
{
   case "$1" in
      elementary-1) echo "Efl_Ui.h" ;;
      efl-1)        echo "Efl.h" ;;
      eo-1)         echo "Eo.h" ;;
      ecore-1)      echo "Efl_Core.h" ;;
      evas-1)       echo "Efl_Canvas.h" ;;
      edje-1)       echo "Efl_Layout.h" ;;
      ecore-con-1)  echo "Efl_Net.h" ;;
      eio-1)        echo "Eio.h" ;;
      emotion-1)    echo "Emotion.h" ;;
      *)            echo "" ;;
   esac
}

pass=0; fail=0; failed=""
for lib in efl-1 eo-1 ecore-1 evas-1 edje-1 ecore-con-1 elementary-1 eio-1 emotion-1; do
   [ -d "$ROOT/$lib" ] || continue
   umbrella=$(umbrella_for "$lib")
   [ -n "$umbrella" ] || continue
   for f in $(find "$ROOT/$lib" \( -name 'efl_*.eo.h' -o -name 'efl_*.eot.h' \) | sort); do
      base=$(basename "$f")
      tu="$DESTDIR/tu.c"
      {
         echo '#define EFL_BETA_API_SUPPORT 1'
         cat "$PROTECTED"
         echo "#include <$umbrella>"
         echo "#include <$base>"
         echo 'int main(void) { return 0; }'
      } > "$tu"
      if "$CC" $INC -c "$tu" -o /dev/null 2> "$DESTDIR/err.log"; then
         pass=$((pass + 1))
      else
         fail=$((fail + 1))
         failed="$failed $lib/$base"
         echo "-- FAIL $lib/$base (after $umbrella)"
         grep -m3 'error:' "$DESTDIR/err.log" | sed 's/^/     /'
      fi
   done
done
echo "== self-contained-after-umbrella: $pass ok, $fail failed"

# legacy token leakage
echo "== legacy token scan"
leaks=0
for lib in efl-1 eo-1 ecore-1 evas-1 edje-1 ecore-con-1 elementary-1 eio-1; do
   [ -d "$ROOT/$lib" ] || continue
   for f in $(find "$ROOT/$lib" \( -name 'efl_*.eo.h' -o -name 'efl_*.eot.h' -o -name 'Efl*.h' \) | sort); do
      # -fpreprocessed keeps the directives and drops the comments without
      # expanding any include, so doc comments cannot produce false hits
      hits=$("$CC" -fpreprocessed -dD -E -P "$f" 2>/dev/null |
             grep -oE '\b(Evas_Object|Evas_Coord|Elm_[A-Za-z_]+|Ecore_Evas)\b' | sort -u | tr '\n' ' ')
      if [ -n "$hits" ]; then
         leaks=$((leaks + 1))
         echo "-- LEAK $lib/$(basename "$f"): $hits"
      fi
   done
done
echo "== legacy tokens: $leaks header(s) affected"

# A doxygen block attaches to the declaration below it, so a block followed by
# another comment documents whatever comes after that, or nothing at all. An
# include repeated on one conditional path is dead weight that reads as
# deliberate. Eolian checks the @reference of a .eo; nothing checks the C and
# C++ headers.
echo "== header hygiene scan"

cat > "$DESTDIR/orphandoc.awk" <<'AWK'
# A doc block whose next non-blank line is another comment.
#
# Group and page markers legitimately sit above other comments, and so does a
# block that names its target explicitly rather than by adjacency, so neither
# is a finding. Only "/**" and "/*!" open a doc block: "/***" is a banner.
function documents_something(   txt, bare) {
   txt = block
   bare = txt; gsub(/[\/*! \t]/, "", bare)
   if (bare == "") return 0                         # an empty block
   if (txt ~ /@[{}]/) return 0                      # opens or closes a group
   if (txt ~ /@(addtogroup|defgroup|weakgroup|name|file|dir|page|mainpage|subpage|cond|endcond|internal|copydoc|example)/) return 0
   if (txt ~ /@(struct|union|enum|typedef|var|def|fn|class|namespace)/) return 0
   return 1
}
function isdoc(l) {
   return (l ~ /^[ \t]*\/\*\*[^*]/ || l ~ /^[ \t]*\/\*\*$/ || l ~ /^[ \t]*\/\*!/)
}
function open_block() {
   block = $0; start = FNR
   if ($0 ~ /\*\//) {
      rest = $0; sub(/^.*\*\//, "", rest)
      st = (rest ~ /[^ \t]/) ? "out" : "wait"
   } else st = "in"
}
FNR == 1 { st = "out" }
st == "out" && isdoc($0) { open_block(); next }
st == "in" {
   block = block " " $0
   if ($0 ~ /\*\//) {
      rest = $0; sub(/^.*\*\//, "", rest)
      st = (rest ~ /[^ \t]/) ? "out" : "wait"
   }
   next
}
st == "wait" {
   if ($0 !~ /[^ \t]/) next
   if ($0 ~ /^[ \t]*(\/\*|\/\/)/ && documents_something())
      printf "%s:%d: doc block documents nothing (line %d is another comment)\n", FILENAME, start, FNR
   st = "out"
   if (isdoc($0)) open_block()                      # it may open the next one
   next
}
AWK

cat > "$DESTDIR/dupinc.awk" <<'AWK'
# An #include that appears twice on the same conditional path.
#
# Two includes in opposite arms of one #if/#else are alternatives, not repeats,
# so each conditional is keyed by the line it opens on and each of its arms by
# a counter. Only includes reachable together collide.
FNR == 1 { split("", seen); depth = 0 }
/^[ \t]*#[ \t]*(if|ifdef|ifndef)/ { stack[depth++] = FNR ".0"; next }
/^[ \t]*#[ \t]*(else|elif)/ {
   if (depth > 0) {
      split(stack[depth - 1], p, ".")
      stack[depth - 1] = p[1] "." (p[2] + 1)
   }
   next
}
/^[ \t]*#[ \t]*endif/ { if (depth > 0) depth--; next }
/^[ \t]*#[ \t]*include/ {
   path = ""
   for (i = 0; i < depth; i++) path = path "/" stack[i]
   inc = $0
   sub(/^[ \t]*#[ \t]*include[ \t]*/, "", inc)
   sub(/[ \t]*(\/\*.*)?$/, "", inc)
   key = path "|" inc
   if (key in seen)
      printf "%s:%d: repeated include %s (first at line %d)\n", FILENAME, FNR, inc, seen[key]
   else
      seen[key] = FNR
}
AWK

# Generated headers are scanned too: a fault there belongs to the generator.
# The headers of eolian_mono are not installed, so they are read from the tree.
{
   find "$ROOT" \( -name '*.h' -o -name '*.hh' -o -name '*.hpp' \) -print0
   find "$SOURCE_DIR/src/bin/eolian_mono" \( -name '*.h' -o -name '*.hh' -o -name '*.hpp' \) -print0
} > "$DESTDIR/hdrs"
{
   xargs -0 awk -f "$DESTDIR/orphandoc.awk" < "$DESTDIR/hdrs"
   xargs -0 awk -f "$DESTDIR/dupinc.awk" < "$DESTDIR/hdrs"
} | sed "s#^$ROOT/##; s#^$SOURCE_DIR/##" | sort > "$DESTDIR/hygiene.log"
hygiene=$(grep -c . < "$DESTDIR/hygiene.log")
sed 's/^/-- /' "$DESTDIR/hygiene.log"
echo "== header hygiene: $hygiene finding(s) in $(tr -cd '\0' < "$DESTDIR/hdrs" | wc -c) header(s)"

if [ "$fail" -ne 0 ] || [ "$leaks" -ne 0 ] || [ "$hygiene" -ne 0 ]; then
   echo "FAILED:$failed"
   exit 1
fi
echo "ALL CLEAN"
exit 0
