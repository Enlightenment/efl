// Shared declarations of the Node-API addon sources.
#ifndef EFL_TS_INTERNAL_H
#define EFL_TS_INTERNAL_H

#include <Efl_Ui.h>
#include <Elementary.h>
#include <node_api.h>

#include "efl_gen.h"

// ---- module.c ----------------------------------------------------------

// The one napi_env the addon serves; valid between init() and shutdown().
extern napi_env efl_native_env;
// EINA_TRUE between a successful init() and shutdown().
extern Eina_Bool efl_native_started;

// Throws an Error carrying "code"; returns NULL for convenience.
napi_value efl_native_throw(napi_env env, const char *code, const char *msg);

// Throws EFL_NOT_STARTED and returns EINA_FALSE unless init() ran.
Eina_Bool efl_native_need_started(napi_env env);

// Every JS call that can run EFL code is bracketed by these: stop() from a
// handler underneath must not tear EFL down while that call is still on the
// stack, so the teardown waits for the outermost leave (or the end of the
// dispatch, whichever comes last).
void efl_native_enter(void);
void efl_native_leave(void);

// Run by the loop when a dispatch returned: performs a stop() that was
// requested from inside a handler.
void efl_native_dispatch_done(void);

// ---- loop.c ------------------------------------------------------------

Eina_Bool loop_start(napi_env env);
void loop_iterate(void);
void loop_stop(void);
void loop_touched(void);
Eina_Bool loop_in_dispatch(void);
Eina_Bool loop_nested_report(unsigned long since);
unsigned long loop_nested_refused(void);
Eina_Bool loop_nested_try(void);
int loop_nest_max(void);
void loop_stats(unsigned long *dispatch, unsigned long *iterations,
                unsigned long *wakeups);

// ---- objects.c ---------------------------------------------------------

napi_value efl_native_wrap(napi_env env, Eo *eo);
void objects_init(void);
void objects_shutdown(napi_env env);
void objects_stats(unsigned long *created, unsigned long *deleted,
                   unsigned long *live);

napi_value js_create(napi_env env, napi_callback_info info);
napi_value js_set(napi_env env, napi_callback_info info);
napi_value js_get(napi_env env, napi_callback_info info);
napi_value js_listen(napi_env env, napi_callback_info info);
napi_value js_unlisten(napi_env env, napi_callback_info info);
napi_value js_pack(napi_env env, napi_callback_info info);
napi_value js_unpack(napi_env env, napi_callback_info info);
napi_value js_content(napi_env env, napi_callback_info info);
napi_value js_children(napi_env env, napi_callback_info info);
napi_value js_class_name(napi_env env, napi_callback_info info);
napi_value js_del(napi_env env, napi_callback_info info);
napi_value js_alive(napi_env env, napi_callback_info info);
napi_value js_emit(napi_env env, napi_callback_info info);

#endif
