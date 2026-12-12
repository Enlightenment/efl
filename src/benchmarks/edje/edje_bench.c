#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>
#include <strings.h>

#include <Eina.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Edje.h>

#include "edje_bench.h"

typedef struct _Edje_Benchmark_Case Edje_Benchmark_Case;
struct _Edje_Benchmark_Case
{
   const char *bench_case;
   void (*build)(Eina_Benchmark *bench);
};

static const Edje_Benchmark_Case etc[] = {
   { "Vector", edje_bench_vector },
   { NULL, NULL }
};

int
main(int argc, char **argv)
{
   Eina_Benchmark *test;
   unsigned int i;

   ecore_evas_init();
   edje_init();

   for (i = 0; etc[i].bench_case; ++i)
     {
        if ((argc == 2) && strcasecmp(etc[i].bench_case, argv[1]))
          continue;

        test = eina_benchmark_new(etc[i].bench_case, "default");
        if (!test)
          continue;

        etc[i].build(test);

        eina_benchmark_run(test);

        eina_benchmark_free(test);
     }

   edje_shutdown();
   ecore_evas_shutdown();

   return 0;
}
