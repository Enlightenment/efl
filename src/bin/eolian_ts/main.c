#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <Eina.h>
#include <Eolian.h>

#include "model.h"
#include "emit.h"

static void
_usage(const char *progn, FILE *outf)
{
   fprintf(outf, "Usage: %s [options]\n", progn);
   fprintf(outf, "Options:\n"
                 "  -I dir        add \"dir\" to the Eolian search path\n"
                 "  -c file       controlled input overlay\n"
                 "  -o c:dir      write efl_gen.h and efl_gen.c into \"dir\"\n"
                 "  -o ts:dir     write meta.ts and jsx.d.ts into \"dir\"\n"
                 "  -r file       write the exclusion report to \"file\"\n"
                 "  -d file       write a Make dependency file listing the parsed Eolian files\n"
                 "  -h            print this message and exit\n");
}

static Eina_Bool
_depfile_write(Eolian_State *state, const char *path, const char *target)
{
   FILE *f = fopen(path, "w");
   Eina_Iterator *it;
   const char *file;
   int i;

   if (!f)
     {
        fprintf(stderr, "eolian_ts: cannot write %s\n", path);
        return EINA_FALSE;
     }
   fprintf(f, "%s:", target);
   for (i = 0; i < 2; i++)
     {
        it = i ? eolian_state_eot_file_paths_get(state)
               : eolian_state_eo_file_paths_get(state);
        EINA_ITERATOR_FOREACH(it, file)
          fprintf(f, " \\\n  %s", file);
        eina_iterator_free(it);
     }
   fprintf(f, "\n");
   if (fclose(f) != 0)
     {
        fprintf(stderr, "eolian_ts: cannot write %s\n", path);
        return EINA_FALSE;
     }
   return EINA_TRUE;
}

int
main(int argc, char **argv)
{
   Eina_List *incs = NULL;
   const char *controlled = NULL, *report = NULL, *depfile = NULL;
   const char *cdir = NULL, *tsdir = NULL;
   Eolian_State *state;
   Et_Model *m;
   char *inc;
   int c, ret = 1;

   if (!eolian_init())
     {
        fprintf(stderr, "eolian_ts: cannot initialize Eolian\n");
        return 1;
     }

   while ((c = getopt(argc, argv, "I:c:o:r:d:h")) != -1)
     {
        switch (c)
          {
           case 'I': incs = eina_list_append(incs, optarg); break;
           case 'c': controlled = optarg; break;
           case 'r': report = optarg; break;
           case 'd': depfile = optarg; break;
           case 'o':
             if (!strncmp(optarg, "c:", 2)) cdir = optarg + 2;
             else if (!strncmp(optarg, "ts:", 3)) tsdir = optarg + 3;
             else
               {
                  fprintf(stderr, "eolian_ts: -o expects c:<dir> or ts:<dir>\n");
                  _usage(argv[0], stderr);
                  eina_list_free(incs);
                  eolian_shutdown();
                  return 1;
               }
             break;
           case 'h':
             _usage(argv[0], stdout);
             eina_list_free(incs);
             eolian_shutdown();
             return 0;
           default:
             _usage(argv[0], stderr);
             eina_list_free(incs);
             eolian_shutdown();
             return 1;
          }
     }

   state = eolian_state_new();
   EINA_LIST_FREE(incs, inc)
     {
        if (!eolian_state_directory_add(state, inc))
          {
             fprintf(stderr, "eolian_ts: cannot use include directory %s\n", inc);
             goto end;
          }
     }
   if (!eolian_state_all_eot_files_parse(state) ||
       !eolian_state_all_eo_files_parse(state) ||
       !eolian_state_check(state))
     {
        fprintf(stderr, "eolian_ts: cannot parse the Eolian files\n");
        goto end;
     }

   m = et_model_build(state, controlled);
   if (!m)
     {
        fprintf(stderr, "eolian_ts: invalid controlled input overlay\n");
        goto end;
     }
   if (depfile)
     {
        Eina_Strbuf *target = eina_strbuf_new();
        Eina_Bool ok;

        eina_strbuf_append_printf(target, "%s%sefl_gen.c", cdir ? cdir : "", cdir ? "/" : "");
        ok = _depfile_write(state, depfile, eina_strbuf_string_get(target));
        eina_strbuf_free(target);
        if (!ok) goto model_end;
     }
   if ((cdir && !et_emit_c(m, cdir)) ||
       (tsdir && !et_emit_ts(m, tsdir)) ||
       (report && !et_emit_report(m, report)))
     goto model_end;
   printf("eolian_ts: %u classes, %u properties, %u events, %u exclusions\n",
          eina_list_count(m->classes), eina_list_count(m->props),
          eina_list_count(m->events), eina_list_count(m->report));
   ret = 0;

model_end:
   et_model_free(m);

end:
   EINA_LIST_FREE(incs, inc)
     (void)inc;
   eolian_state_free(state);
   eolian_shutdown();
   return ret;
}
