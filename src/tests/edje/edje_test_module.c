#include <Eina.h>

static Eina_Bool
_edje_test_module_init(void)
{
   return EINA_TRUE;
}

static void
_edje_test_module_shutdown(void)
{
}

EINA_MODULE_INIT(_edje_test_module_init);
EINA_MODULE_SHUTDOWN(_edje_test_module_shutdown);
