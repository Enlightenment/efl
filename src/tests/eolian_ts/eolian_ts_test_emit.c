#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <Eina.h>
#include <Eolian.h>

#include "eolian_ts_suite.h"
#include "../../bin/eolian_ts/model.h"
#include "../../bin/eolian_ts/emit.h"

static Eolian_State *_state = NULL;
static Et_Model *_model = NULL;
static Et_Model *_ctl_model = NULL;

static const Et_Model *
_model_get(void)
{
   if (_model) return _model;
   _state = eolian_state_new();
   fail_if(!_state);
   fail_if(!eolian_state_directory_add(_state, EO_SRC_DIR));
   fail_if(!eolian_state_all_eot_files_parse(_state));
   fail_if(!eolian_state_all_eo_files_parse(_state));
   fail_if(!eolian_state_check(_state));
   _model = et_model_build(_state, NULL);
   fail_if(!_model);
   return _model;
}

void
eolian_ts_emit_cleanup(void)
{
   if (_ctl_model) et_model_free(_ctl_model);
   _ctl_model = NULL;
   if (_model) et_model_free(_model);
   _model = NULL;
   if (_state) eolian_state_free(_state);
   _state = NULL;
}

static char *
_tmpdir(void)
{
   char tmpl[] = "/tmp/eolian_ts_emit_XXXXXX";
   char *d = mkdtemp(tmpl);

   fail_if(!d);
   return strdup(d);
}

static char *
_read(const char *dir, const char *name)
{
   Eina_Strbuf *p = eina_strbuf_new();
   FILE *f;
   char *buf;
   long len;

   eina_strbuf_append_printf(p, "%s/%s", dir, name);
   f = fopen(eina_strbuf_string_get(p), "rb");
   fail_if(!f);
   fseek(f, 0, SEEK_END);
   len = ftell(f);
   fseek(f, 0, SEEK_SET);
   buf = calloc(1, len + 1);
   fail_if(fread(buf, 1, len, f) != (size_t)len);
   fclose(f);
   eina_strbuf_free(p);
   return buf;
}

static void
_rm(const char *dir)
{
   const char *names[] = { "efl_gen.h", "efl_gen.c", "meta.ts", "jsx.d.ts" };
   Eina_Strbuf *p = eina_strbuf_new();
   unsigned int i;

   for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
     {
        eina_strbuf_reset(p);
        eina_strbuf_append_printf(p, "%s/%s", dir, names[i]);
        unlink(eina_strbuf_string_get(p));
     }
   rmdir(dir);
   eina_strbuf_free(p);
}

static void
_emit(const Et_Model *m, const char *dir)
{
   fail_if(!et_emit_c(m, dir));
   fail_if(!et_emit_ts(m, dir));
}

// The text between the line starting with `from` and the next line that
// starts with `to` (or the end).
static char *
_section(const char *text, const char *from, const char *to)
{
   const char *a = strstr(text, from), *b;

   fail_if(!a);
   b = strstr(a + 1, to);
   return b ? strndup(a, b - a) : strdup(a);
}

EFL_START_TEST(eolian_ts_emit_c_compiles)
{
#ifdef NODE_API_INCLUDE
   char *dir = _tmpdir();
   Eina_Strbuf *cmd = eina_strbuf_new();

   _emit(_model_get(), dir);
   // No EFL_BETA_API_SUPPORT: the generated code must build on the stable API.
   eina_strbuf_append_printf(cmd,
                             "cc -fsyntax-only -Wall -Wextra -Werror -DHAVE_CONFIG_H=1 "
                             "-D_GNU_SOURCE=1 %s -I" NODE_API_INCLUDE " -I%s %s/efl_gen.c",
                             EFL_TS_CFLAGS, dir, dir);
   ck_assert_int_eq(system(eina_strbuf_string_get(cmd)), 0);
   eina_strbuf_free(cmd);
   _rm(dir);
   free(dir);
#else
   // node_api.h was not found at configure time: nothing to compile against.
#endif
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_meta_matches_model)
{
   const Et_Model *m = _model_get();
   char *dir = _tmpdir(), *meta, *sec;
   const Et_Class *c = et_model_class_by_tag(m, "slider");
   const Et_Prop *p;
   char want[128];

   fail_if(!c);
   p = eina_hash_find(c->props, "rangeValue");
   fail_if(!p);
   _emit(m, dir);
   meta = _read(dir, "meta.ts");
   snprintf(want, sizeof(want), "GEN_HASH = \"%s\"", m->gen_hash);
   fail_if(!strstr(meta, want));
   sec = _section(meta, "  \"slider\": {", "  \"");
   snprintf(want, sizeof(want),
            "rangeValue: { id: %d, set: true, get: true, constructOnly: false }", p->id);
   fail_if(!strstr(sec, want));
   fail_if(!strstr(sec, "rangeLimits: { id: "));
   free(sec);
   free(meta);
   _rm(dir);
   free(dir);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_jsx_types)
{
   char *dir = _tmpdir(), *jsx, *sec;

   _emit(_model_get(), dir);
   jsx = _read(dir, "jsx.d.ts");

   sec = _section(jsx, "interface ElSlider ", "}\n");
   fail_if(!strstr(sec, "rangeLimits?: [number, number];"));
   free(sec);

   sec = _section(jsx, "interface ElBox ", "}\n");
   fail_if(!strstr(sec, "orientation?: "));
   fail_if(!strstr(sec, "\"horizontal\""));
   free(sec);

   sec = _section(jsx, "interface ElButton ", "}\n");
   fail_if(!strstr(sec, "onClicked?: (payload: { repeated: number; button: number }) => void;"));
   free(sec);

   fail_if(!strstr(jsx, "\"spin-button\": ElSpinButton;"));
   fail_if(!strstr(jsx, "part?: string;"));
   fail_if(!strstr(jsx, "children?:"));
   free(jsx);
   _rm(dir);
   free(dir);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_controlled_overlay)
{
   char *dir = _tmpdir(), *meta, *jsx, *sec;
   char ovl[] = "/tmp/eolian_ts_ovl_XXXXXX";
   int fd = mkstemp(ovl);
   const char *line = "# controlled\n"
                      "Efl.Ui.Range_Display.range_value Efl.Ui.Range_Display.changed\n";

   fail_if(fd < 0);
   fail_if(write(fd, line, strlen(line)) != (ssize_t)strlen(line));
   close(fd);
   _model_get();
   _ctl_model = et_model_build(_state, ovl);
   unlink(ovl);
   fail_if(!_ctl_model);
   _emit(_ctl_model, dir);

   meta = _read(dir, "meta.ts");
   sec = _section(meta, "  \"slider\": {", "  \"");
   fail_if(!strstr(sec, "constructOnly: false, controlled: \"onChanged\" }"));
   free(sec);
   free(meta);

   jsx = _read(dir, "jsx.d.ts");
   sec = _section(jsx, "interface ElSlider ", "}\n");
   fail_if(!strstr(sec, "onRangeValueChange?: (value: number) => void;"));
   free(sec);
   free(jsx);
   _rm(dir);
   free(dir);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_range_checks)
{
   char *dir = _tmpdir(), *c, *h;

   _emit(_model_get(), dir);
   c = _read(dir, "efl_gen.c");
   h = _read(dir, "efl_gen.h");
   // the checker exists, and integer storage, enums and 2D values use it
   fail_if(!strstr(c, "_range(napi_env env, const char *key, double d, int mode, "
                      "unsigned int bits)"));
   fail_if(!strstr(c, "? 3 : 2), (unsigned int)(sizeof("));
   fail_if(!strstr(c, "if (!_range(env, key, d, 2, 32)) return EINA_FALSE;"));
   fail_if(!strstr(c, "if (!_range(env, k, out[i], 2, 32)) return EINA_FALSE;"));
   // a setter thunk checks right after reading the number
   fail_if(!strstr(c, "if (!_from_num(env, v, \"scale\", &s0)) goto end;\n"
                      "   if (!_range(env, \"scale\", s0, 0, 0)) goto end;"));
   // the header must not switch the beta API on for its includers
   fail_if(strstr(h, "EFL_BETA_API_SUPPORT") != NULL);
   free(c);
   free(h);
   _rm(dir);
   free(dir);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_deterministic)
{
   const char *names[] = { "efl_gen.h", "efl_gen.c", "meta.ts", "jsx.d.ts" };
   char *d1 = _tmpdir(), *d2 = _tmpdir();
   unsigned int i;

   _emit(_model_get(), d1);
   _emit(_model_get(), d2);
   for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
     {
        char *a = _read(d1, names[i]), *b = _read(d2, names[i]);

        fail_if(strlen(a) < 100);
        ck_assert_str_eq(a, b);
        free(a);
        free(b);
     }
   _rm(d1);
   _rm(d2);
   free(d1);
   free(d2);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_emit_ascii)
{
   const char *names[] = { "efl_gen.h", "efl_gen.c", "meta.ts", "jsx.d.ts" };
   char *dir = _tmpdir();
   unsigned int i;

   _emit(_model_get(), dir);
   for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
     {
        char *a = _read(dir, names[i]), *p;

        for (p = a; *p; p++)
          {
             fail_if(((unsigned char)*p) >= 0x80);
          }
        free(a);
     }
   _rm(dir);
   free(dir);
}
EFL_END_TEST

void
eolian_ts_emit_test(TCase *tc)
{
   tcase_add_test(tc, eolian_ts_emit_c_compiles);
   tcase_add_test(tc, eolian_ts_emit_meta_matches_model);
   tcase_add_test(tc, eolian_ts_emit_jsx_types);
   tcase_add_test(tc, eolian_ts_emit_controlled_overlay);
   tcase_add_test(tc, eolian_ts_emit_range_checks);
   tcase_add_test(tc, eolian_ts_emit_deterministic);
   tcase_add_test(tc, eolian_ts_emit_ascii);
}
