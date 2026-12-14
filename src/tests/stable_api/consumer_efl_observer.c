/* Stable-API consumer gate: Efl.Observable and Efl.Observer.
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined: an observer is written the way
 * an application would write one, and its update payload is an Eina_Value.
 *
 * Unlike most of these consumers this one runs: an observable and an observer
 * need no display, so it checks that an update reaches every observer of a key
 * and no other, rather than only linking.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Core.h>

#include <stdio.h>
#include <string.h>

static int updates = 0;
static char last_key[64] = { 0 };
static char last_payload[64] = { 0 };

/* A tiny observer, written the way an application would write one: inherit the
 * interface and implement its one method.
 */
static void
_test_observer_update(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED,
                      Efl_Observable *obs EINA_UNUSED, const char *key,
                      const Eina_Value data)
{
   const char *payload = NULL;

   updates++;
   snprintf(last_key, sizeof(last_key), "%s", key ? key : "");

   last_payload[0] = 0;
   if (eina_value_type_get(&data) == EINA_VALUE_TYPE_STRING)
     {
        eina_value_get(&data, &payload);
        snprintf(last_payload, sizeof(last_payload), "%s", payload ? payload : "");
     }
}

static Eina_Bool
_test_observer_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_observer_update, _test_observer_update));
   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _test_observer_desc = {
   EO_VERSION, "Test.Observer", EFL_CLASS_TYPE_REGULAR, 0,
   _test_observer_class_initializer, NULL, NULL
};

int
main(void)
{
   const Efl_Class *klass;
   Eo *observable, *one, *two;
   Eina_Value payload;
   int ret = 1;

   ecore_init();

   klass = efl_class_new(&_test_observer_desc, EFL_OBJECT_CLASS,
                         EFL_OBSERVER_INTERFACE, NULL);
   if (!klass)
     goto end;

   observable = efl_add_ref(EFL_OBSERVABLE_CLASS, NULL);
   one = efl_add_ref(klass, NULL);
   two = efl_add_ref(klass, NULL);

   /* two observers on one key, one on another */
   efl_observable_observer_add(observable, "theme", one);
   efl_observable_observer_add(observable, "theme", two);
   efl_observable_observer_add(observable, "locale", one);

   eina_value_setup(&payload, EINA_VALUE_TYPE_STRING);
   eina_value_set(&payload, "changed");

   updates = 0;
   efl_observable_observers_update(observable, "theme", payload);
   if (updates != 2)
     goto fail;
   if (strcmp(last_key, "theme"))
     goto fail;
   if (strcmp(last_payload, "changed"))
     goto fail;

   /* the other key reaches only the observer registered for it */
   updates = 0;
   efl_observable_observers_update(observable, "locale", payload);
   if (updates != 1)
     goto fail;

   /* a key nobody registered for reaches nobody */
   updates = 0;
   efl_observable_observers_update(observable, "nothing", payload);
   if (updates != 0)
     goto fail;

   /* removing takes an observer out of one group and leaves the other */
   efl_observable_observer_del(observable, "theme", one);
   updates = 0;
   efl_observable_observers_update(observable, "theme", payload);
   if (updates != 1)
     goto fail;

   ret = 0;

fail:
   eina_value_flush(&payload);
   efl_unref(one);
   efl_unref(two);
   efl_unref(observable);
end:
   ecore_shutdown();

   return ret;
}
