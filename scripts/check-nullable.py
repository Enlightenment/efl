#!/usr/bin/env python3
"""Check that @nullable, the documentation, and the C implementation agree.

Three things have to say the same thing about whether NULL is a legal value,
and nothing keeps them in step:

  1. `@nullable` in the .eo -- what binding generators read. A C# `?`, a C++
     `optional`, a Go pointer-vs-value decision all come from here.
  2. The documentation -- what a person reads.
  3. The C implementation -- what actually happens.

This script fails when they disagree:

  MISSING-DOC   a site is @nullable but its documentation never mentions null.
                eolian papers over this when it generates documentation, by
                appending "May be NULL" itself -- but the .eo is what a person
                reads and what every other generator sees, so say it there.
  MISSING-ANNOT the documentation says null is allowed but the site is not
                annotated, so every generator will get it wrong. Phrases that
                say the opposite ("must not be $null") are not counted.
  MISSING-NULL  a function provably returns NULL on a path that is not
                an allocation failure or a precondition violation, and is not
                annotated.
  OVER-ANNOT    a parameter is @nullable but every implementation rejects null
                with a safety macro. The API promises something the code
                refuses; a generator will let callers write the crash.
  MISSING-FIELD a getter hands back a private-data field that no constructor
                ever assigns. Eo data is calloc'd, so the field is null until
                something sets it and a caller can see that -- there is no
                literal `return NULL` to find, which is why this is checked
                separately.

What `@nullable` means here, and the reason for the ALLOWED_UNANNOTATED list
below: it marks NULL as a legitimate answer *within the contract* -- "there is
no such thing". It does not mark allocation failure, precondition violation or
internal error. Annotating those would make every pointer in the API nullable
and the annotation would stop carrying information.

Usage: scripts/check-nullable.py [build-dir]      (default: build)
"""

import collections
import glob
import os
import re
import sys

BUILD = sys.argv[1] if len(sys.argv) > 1 else 'build'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

sys.path.insert(0, os.path.join(ROOT, 'src', 'scripts', 'pyolian'))
os.environ.setdefault('EOLIAN_LIB', os.path.join(BUILD, 'src/lib/eolian/libeolian.so.1'))

import eolian                                    # noqa: E402
from eolian import Eolian_Function_Type as FT    # noqa: E402

# Returns NULL only on a path that is not part of the contract. Each of these
# was read; the reason is why annotating it would be wrong, not an excuse.
ALLOWED_UNANNOTATED = {
    'efl_canvas_object_clipped_objects_get': 'calloc failure only; an empty clip list still yields an iterator',
    'efl_canvas_textblock_anchors_get':      'calloc failure only',
    'efl_input_device_children_iterate':     'calloc failure only',
    'efl_pack_table_contents_get':           'calloc failure only',
    'efl_loop_idle':                         'promise allocation failure only',
    'efl_loop_timeout':                      'promise allocation failure only',
    'efl_canvas_textblock_async_layout':     'promise allocation failure only',
    'efl_duplicate':                         'fails only if the new object could not be created',
    'efl_ui_widget_focus_manager_create':    'returns what efl_add() produced; null only if that failed',
    'efl_io_model_path_get':                 'finalize fails without a path, so a model that exists has one',
}

# The same notion eolian itself uses in eo_gen_docs_mentions_null(): "null",
# any case, not the tail of a longer word. That function decides whether the
# generated documentation gets an automatic "May be NULL" appended, so using
# a different rule here would let the two disagree about the same doc string.
SAYS_NULL = re.compile(r'null(?![a-zA-Z0-9])', re.I)
# "must not be $null", "never $null", "non-null" -- up to a couple of words
# between the negation and the word itself.
SAYS_NOT_NULL = re.compile(r'\b(not|never|non-?)\b(\s+\w+){0,2}\s*\$?NULL\b', re.I)

SAFETY = re.compile(r'EINA_SAFETY_ON_\w+|_DATA_GET_OR_RETURN|\bERR\s*\(|\bCRI\s*\(')
ALLOC = re.compile(r'\b(calloc|malloc|realloc|eina_promise_new|efl_loop_promise_simple_data_calloc)\s*\(')


def load_state():
    st = eolian.Eolian_State()
    for d in set(os.path.dirname(p) for p in
                 glob.glob(os.path.join(ROOT, 'src/lib/**/*.eo*'), recursive=True)):
        st.directory_add(d)
    if not st.all_eot_files_parse() or not st.all_eo_files_parse():
        sys.exit('eolian failed to parse the tree')
    return st


def doctext(d):
    if d is None:
        return ''
    return ' '.join(str(getattr(d, a)) for a in ('summary', 'description')
                    if getattr(d, a, None))


def is_ref(t):
    return t is not None and (t.c_type or '').rstrip().endswith('*')


FTYPES = {FT.METHOD: [FT.METHOD], FT.PROPERTY: [FT.PROP_GET, FT.PROP_SET],
          FT.PROP_GET: [FT.PROP_GET], FT.PROP_SET: [FT.PROP_SET]}


def collect(state):
    """Every reference-typed site in the tree, with its flag and its doc.

    Beta included. A beta class is where a wrong annotation is cheapest to
    fix and most likely to be frozen by promotion, so checking only stable
    would let each promotion carry a fresh audit with it.

    Also returns, per function, whether the value C hands back is @nullable.
    A property getter with one value and no keys returns that value in C, so
    that is the site the return-side check has to look at -- not a `return:`
    clause, which such a property does not have.
    """
    rows = []
    returns = {}
    strict = {}
    for cls in state.classes:
        for func in list(cls.functions_get(FT.METHOD)) + list(cls.functions_get(FT.PROPERTY)):
            for ftype in FTYPES.get(func.type, []):
                cname = func.full_c_name_get(ftype)
                if not cname:
                    continue
                rt = func.return_type_get(ftype)
                if is_ref(rt):
                    rows.append((cname, '<return>', bool(func.return_is_nullable(ftype)),
                                 doctext(func.return_documentation(ftype))))
                    returns[cname] = bool(func.return_is_nullable(ftype))
                if ftype in (FT.PROP_GET, FT.PROP_SET):
                    keys = list(func.keys_get(ftype))
                    vals = list(func.values_get(ftype))
                    params = keys + vals
                    # A getter with exactly one value returns it in C rather
                    # than filling an out-parameter -- keys or not:
                    #   Eina_Value *efl_config_get(const Eo *, const char *name)
                    # This is the same -1 convention check-eo-c-fidelity.py
                    # accounts for.
                    if (ftype is FT.PROP_GET and rt is None
                            and len(vals) == 1 and is_ref(vals[0].type)):
                        returns[cname] = bool(vals[0].is_nullable)
                else:
                    params = list(func.parameters)
                for p in params:
                    if is_ref(p.type):
                        rows.append((cname, p.name, bool(p.is_nullable), doctext(p.documentation)))
                        if not p.is_nullable:
                            strict.setdefault(cname, set()).add(p.name)
    return rows, returns, strict


def c_bodies():
    """Public eo function name -> implementation bodies, via the generated op tables."""
    impls = collections.defaultdict(list)
    for f in glob.glob(os.path.join(BUILD, 'src/**/*.eo.c'), recursive=True):
        for m in re.finditer(r'EFL_OBJECT_OP_FUNC\(\s*(\w+)\s*,\s*(\w+)\s*\)',
                             open(f, errors='replace').read()):
            if m.group(2) != 'NULL':
                impls[m.group(1)].append(m.group(2))

    src = {f: open(f, errors='replace').read()
           for f in glob.glob(os.path.join(ROOT, 'src/**/*.c'), recursive=True)}

    starts = collections.defaultdict(list)
    for f, text in src.items():
        for m in re.finditer(r'\n(\w+)\s*\(', text):
            starts[m.group(1)].append((f, m.end()))

    def bodies(name):
        """Every definition: a backend picked at build time has one each."""
        found = []
        for f, start in starts[name]:
            text = src[f]
            i = text.find(')', start)
            while i != -1 and text[i + 1:i + 200].lstrip()[:1] != '{':
                i = text.find(')', i + 1)
                if i - start > 2000:
                    i = -1
            if i == -1:
                continue
            b = text.index('{', i)
            depth, j = 0, b
            while j < len(text):
                if text[j] == '{':
                    depth += 1
                elif text[j] == '}':
                    depth -= 1
                    if depth == 0:
                        found.append((f, text[b:j + 1]))
                        break
                j += 1
        return found
    return impls, bodies, (lambda f: src[f])


# Hooks that are guaranteed to run before anyone can read the object:
# Eo's constructor and finalize, and efl_canvas_group_add, which is where
# canvas widgets build their sub-objects (Efl.Ui.Video creates its emotion
# object there). A plain helper named "..._add" does not count -- it may
# never run.
CTOR = re.compile(r'\n\w*_efl_object_(constructor|finalize)\s*\('
                  r'|\n_\w+_constructor\s*\('
                  r'|\n\w*_efl_canvas_group_group_add\s*\(')


def field_guaranteed(text, field):
    """Does a constructor or finalizer in this file assign the field non-null?"""
    for m in CTOR.finditer(text):
        b = text.find('{', m.end())
        if b < 0:
            continue
        depth, j = 0, b
        while j < len(text):
            if text[j] == '{':
                depth += 1
            elif text[j] == '}':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        for a in re.finditer(r'->\s*' + re.escape(field) + r'\s*=(?!=)([^;]*);', text[b:j]):
            if 'NULL' not in a.group(1):
                return True
    return False


def returns_contract_null(text, strict_params=()):
    """A `return NULL` that is part of the contract.

    Three kinds of `return NULL` are not:
      - a safety-macro bailout,
      - an allocation failure,
      - a guard on a parameter the API says must not be null, which is a
        precondition violation and not an answer.
    """
    lines = [ln for ln in text.split('\n') if not SAFETY.search(ln)]
    for i, ln in enumerate(lines):
        if not re.search(r'\breturn\s+NULL\s*;', ln):
            continue
        ctx = '\n'.join(lines[max(0, i - 6):i + 1])
        guard = None
        for back in range(i, max(-1, i - 3), -1):
            g = re.search(r'if\s*\((.*)\)', lines[back])
            if g:
                guard = g.group(1)
                break
        if guard:
            var = re.split(r'[)\s&|]', re.sub(r'^\s*!\s*', '', guard).strip())[0]
            if var and re.search(re.escape(var) + r'\s*=\s*[^;]*' + ALLOC.pattern, ctx):
                continue                      # allocation failure
            if var in strict_params:
                continue                      # precondition on a non-null parameter
        return True
    return False


def main():
    rows, returns, strict = collect(load_state())

    missing_doc, missing_annot = [], []
    for cname, name, nullable, doc in rows:
        says = bool(SAYS_NULL.search(doc)) and not SAYS_NOT_NULL.search(doc)
        if nullable and not SAYS_NULL.search(doc):
            missing_doc.append((cname, name))
        elif says and not nullable:
            missing_annot.append((cname, name))

    impls, bodies, src_text = c_bodies()
    missing_null = []
    # Parameters that claim to accept null while the code turns it away.
    over_annot = []
    for cname, name, nullable, _ in rows:
        if not nullable or name == '<return>':
            continue
        found = [b for i in impls.get(cname, []) for b in bodies(i)]
        if not found:
            continue
        rejects = re.compile(r'EINA_SAFETY_ON_NULL_(RETURN|RETURN_VAL|GOTO)\s*\(\s*!?\s*'
                             + re.escape(name) + r'\b')
        if all(rejects.search(b) for _, b in found):
            over_annot.append((cname, name))

    missing_field = []
    for cname, nullable in sorted(returns.items()):
        if nullable or cname in ALLOWED_UNANNOTATED:
            continue
        for impl, f, b in [(i, f, b) for i in impls.get(cname, [])
                           for f, b in bodies(i)]:
            if returns_contract_null(b, strict.get(cname, ())):
                missing_null.append((cname, impl))
                break
            m = re.search(r'\breturn\s+\w+\s*->\s*([\w.>-]+)\s*;', b)
            if m:
                field = re.split(r'[.>-]+', m.group(1))[-1]
                if not field_guaranteed(src_text(f), field):
                    missing_field.append((cname, '%s->%s' % (impl, field)))
                    break

    fails = 0
    print('checked %d reference-typed sites (stable and beta)' % len(rows))
    for label, items, hint in (
            ('MISSING-DOC', missing_doc, '@nullable but the documentation never says so'),
            ('MISSING-ANNOT', missing_annot, 'documentation says null is allowed but @nullable is absent'),
            ('MISSING-NULL', missing_null, 'returns NULL on a contract path but is not @nullable'),
            ('MISSING-FIELD', missing_field, 'returns a data field no constructor sets, so it can be null'),
            ('OVER-ANNOT', over_annot, '@nullable but every implementation rejects null')):
        if not items:
            print('  ok    %-14s none' % label)
            continue
        fails += len(items)
        print('  FAIL  %-14s %d (%s):' % (label, len(items), hint))
        for a, b in sorted(items):
            print('        %-52s %s' % (a, b))

    if fails:
        print('\n%d disagreement(s) between @nullable, documentation and C.' % fails)
        return 1
    print('@nullable, documentation and C agree')
    return 0


if __name__ == '__main__':
    sys.exit(main())
