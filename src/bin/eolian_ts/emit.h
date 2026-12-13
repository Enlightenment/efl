#ifndef EOLIAN_TS_EMIT_H
#define EOLIAN_TS_EMIT_H

#include <Eina.h>
#include "model.h"

// The emitters. Each writes into out_dir and returns EINA_FALSE with a message
// on stderr when it cannot. All output is ASCII and depends on the model only,
// so two runs give identical files.

// efl_gen.h and efl_gen.c
Eina_Bool et_emit_c(const Et_Model *m, const char *out_dir);
// meta.ts and jsx.d.ts
Eina_Bool et_emit_ts(const Et_Model *m, const char *out_dir);
// The exclusion report, one line per entry.
Eina_Bool et_emit_report(const Et_Model *m, const char *path);

// Shared helpers

// The TypeScript type of a value, as a new string.
char *et_ts_type(const Et_Type *t);
// The TypeScript type of a property: the value type, or a tuple of them.
char *et_ts_prop_type(const Et_Prop *p);
// The keys of a hash, sorted; the strings belong to the hash.
Eina_List *et_hash_keys_sorted(const Eina_Hash *h);
// Appends s to b with the C string literal escapes applied.
void et_c_escape(Eina_Strbuf *b, const char *s);
Eina_Bool et_file_write(const char *dir, const char *name, const Eina_Strbuf *b);

#endif
