#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <limits.h>
#include <Eina.h>

#include "edje_cc.h"

/* Maps a code to (sev + 1), so that a missing key (NULL) is told apart
 * from EDJE_DIAG_INFO (0). */
static Eina_Hash *_diag_overrides = NULL;

void
edje_diag_severity_override(const char *code, Edje_Diag_Severity sev)
{
   if (!code) return;
   if (!_diag_overrides)
     _diag_overrides = eina_hash_string_superfast_new(NULL);
   eina_hash_set(_diag_overrides, code, (void *)(uintptr_t)(sev + 1));
}

static Edje_Diag_Severity
_diag_severity_resolve(const char *code, Edje_Diag_Severity default_sev)
{
   uintptr_t encoded;

   if (!_diag_overrides) return default_sev;
   encoded = (uintptr_t)eina_hash_find(_diag_overrides, code);
   if (!encoded) return default_sev;
   return (Edje_Diag_Severity)(encoded - 1);
}

/* The codes -W accepts: the ones edje_diag_emit() is called with. */
static const char *_diag_codes[] =
{
   "VEC001", "VEC003", "VEC004", "VEC007", "VEC009", "VEC011", "VEC012",
   "VEC014", NULL
};

Eina_Bool
edje_diag_code_known(const char *code)
{
   unsigned int i;

   for (i = 0; _diag_codes[i]; i++)
     {
        if (!strcmp(code, _diag_codes[i])) return EINA_TRUE;
     }
   return EINA_FALSE;
}

/* Through the log domain of edje_cc, as its other messages: info is only
 * shown when that domain is asked to, and an error is reported once, by
 * error_and_abort(). */
void
edje_diag_emit(const char *code, Edje_Diag_Severity default_sev,
               const char *file, int line,
               const char *part, const char *state,
               const char *fmt, ...)
{
   Edje_Diag_Severity sev = _diag_severity_resolve(code, default_sev);
   char body[2048], where[PATH_MAX + 32], context[512];
   va_list ap;

   va_start(ap, fmt);
   vsnprintf(body, sizeof(body), fmt, ap);
   va_end(ap);

   /* As the other messages of edje_cc: line is one past the statement. */
   where[0] = '\0';
   if (file && (line > 1))
     snprintf(where, sizeof(where), "%s:%d: ", file, line - 1);

   context[0] = '\0';
   if (part && state)
     snprintf(context, sizeof(context), "in part '%s' state '%s': ", part, state);
   else if (part)
     snprintf(context, sizeof(context), "in part '%s': ", part);

   /* The log prefix gives the severity. */
   if (sev == EDJE_DIAG_ERR)
     error_and_abort(NULL, "%s%s: %s%s", where, code, context, body);
   else if (sev == EDJE_DIAG_WARN)
     WRN("%s%s: %s%s", where, code, context, body);
   else
     INF("%s%s: %s%s", where, code, context, body);
}
