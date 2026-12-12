#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>

int eina_test_builtin_init_count = 0;
int eina_test_builtin_shutdown_count = 0;
int eina_test_builtin_answer = 42;

static Eina_Bool
_builtin_init(void)
{
   eina_test_builtin_init_count++;
   return EINA_TRUE;
}

static void
_builtin_shutdown(void)
{
   eina_test_builtin_shutdown_count++;
}

EINA_MODULE_INIT(_builtin_init);
EINA_MODULE_SHUTDOWN(_builtin_shutdown);
EINA_MODULE_BUILTIN_SYMBOLS({ "answer", &eina_test_builtin_answer });
