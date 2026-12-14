/* Stable-API consumer gate: Efl_Core.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Core.h>

/* Not called: this is here so the calls are compiled. It covers Efl.Core.Env,
 * its process-wide subclass and Efl.Exe, as an application that never opted
 * into the beta API would use them.
 */
static void
never_called(Eo *exe, Eo *env)
{
   Eina_Iterator *names;

   efl_core_env_set(env, "NAME", "value");
   (void) efl_core_env_get(env, "NAME");
   efl_core_env_unset(env, "NAME");
   names = efl_core_env_content_get(env);
   eina_iterator_free(names);
   efl_core_env_clear(env);
   (void) efl_duplicate(env);
   (void) efl_env_self();

   efl_exe_env_set(exe, env);
   efl_exe_flags_set(exe, EFL_EXE_FLAGS_TERM_WITH_PARENT);
   (void) efl_exe_pid_get(exe);
   (void) efl_exe_exit_signal_get(exe);
   efl_exe_signal(exe, EFL_EXE_SIGNAL_TERM);
}

/* Not called either: Efl.Divisor_Interpolator. */
static double
ease(Eo *loop)
{
   Eo *it = efl_add(EFL_DIVISOR_INTERPOLATOR_CLASS, loop,
                    efl_divisor_interpolator_divisor_set(efl_added, 2.0),
                    efl_divisor_interpolator_power_set(efl_added, 3));

   return efl_interpolator_interpolate(it, 0.5);
}

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_loop_class_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_loop_class_get;
   const void * volatile more[] = {
      (const void *) efl_core_env_class_get,
      (const void *) efl_core_proc_env_class_get,
      (const void *) efl_exe_class_get,
      (const void *) efl_divisor_interpolator_class_get,
   };

   (void) sym;
   (void) more;
   (void) never_called;
   (void) ease;

   return 0;
}
