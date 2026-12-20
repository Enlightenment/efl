/* Every theme style a class declares in its .eo file is in the default theme,
 * and every style the default theme has for a class is declared.
 *
 * A class lists its styles -- the values Efl.Ui.Widget.style accepts -- in a
 * styles {} block, and bindings and documentation offer exactly those. A style
 * the theme lacks still "works": the widget falls back to its default style and
 * says so only through a return code. So each declared style is applied here,
 * on a widget of the class that declares it, and anything but a clean apply
 * fails the check. Going through the widget rather than guessing group names
 * keeps the check honest about how a class names its theme groups.
 *
 * The other way round, a theme group efl/<name>:<style> is declared when a
 * class whose widgets load their theme as <name> declares the style, or sets
 * it on itself (as Efl.Ui.List_Placeholder_Item does), or when it is one of
 * the few styles EFL sets on widgets of its own, listed below.
 *
 * Last, every efl/ group carries the "version" data item that a widget which
 * is not a legacy one needs from its theme: without it the widget fails to
 * apply the group (EFL_UI_THEME_APPLY_ERROR_VERSION) and is left without the
 * signals that depend on the version.
 *
 * Arguments are the -I directories eolian_gen is given.
 */
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include <Eolian.h>
#include <Elementary.h>
#include <Efl_Ui.h>
#include "elm_widget.h"

typedef const Efl_Class *(*Class_Get)(void);

/* Styles the widgets set on parts of themselves, which no application is
   meant to ask for. Not declared, so not offered. */
static const struct
{
   const char *group;
   const char *user;
} _internal[] = {
   { "efl/button:video", "Efl.Ui.Video, for its play button" },
   { "efl/scroller:popup/no_inset_shadow",
     "nothing, kept as the old name of efl/scroller:flush" },
   { NULL, NULL }
};

/* Groups no efl widget loads as its own theme, which need no version: the text
   a tooltip swallows, and the one of the code widget. That widget is legacy:
   it is created from ELM_CODE_WIDGET_CLASS, and its theme_apply calls the
   Efl.Ui.Widget one through efl_cast(), which skips the version check. */
static const char *_unversioned[] = {
   "efl/label/tooltip",
   "efl/label/base/tooltip",
   "efl/label/base/tooltip/transparent",
   "efl/code/layout",
   NULL
};

static int
_class_check(const Eolian_Class *cl, Eo *win, int *checked)
{
   Eina_Iterator *styles = eolian_class_styles_get(cl);
   const Eolian_Style *st;
   Eina_Stringshare *getter;
   Class_Get get;
   int missing = 0;

   if (!styles) return 0;

   getter = eolian_class_c_get_function_name_get(cl);
   get = (Class_Get) dlsym(RTLD_DEFAULT, getter);
   if (!get || (eolian_class_type_get(cl) != EOLIAN_CLASS_REGULAR))
     {
        fprintf(stderr, "%s declares styles, but no widget of it can be made "
                "(%s() %s)\n", eolian_class_name_get(cl), getter,
                get ? "is not a regular class's" : "is not exported");
        eina_stringshare_del(getter);
        eina_iterator_free(styles);
        return 1;
     }
   eina_stringshare_del(getter);

   EINA_ITERATOR_FOREACH(styles, st)
     {
        const char *name = eolian_style_name_get(st);
        Eina_Error err = -1;
        Eo *obj;

        (*checked)++;
        obj = efl_add(get(), win, err = efl_ui_widget_style_set(efl_added, name));
        if (!obj || (err != EFL_UI_THEME_APPLY_ERROR_NONE))
          {
             fprintf(stderr, "%s declares the style '%s', which the default "
                     "theme does not have\n", eolian_class_name_get(cl), name);
             missing++;
          }
        efl_del(obj);
     }
   eina_iterator_free(styles);
   return missing;
}

/* Notes, under the name cl's widgets load their theme as, the styles cl
   declares, its parents' and the one it sets on itself. */
static void
_class_collect(const Eolian_Class *cl, Eo *win, Eina_Hash *declared)
{
   Eina_Stringshare *getter = eolian_class_c_get_function_name_get(cl);
   Class_Get get = (Class_Get) dlsym(RTLD_DEFAULT, getter);
   const Eolian_Class *c;
   const char *klass, *own;
   char group[256];
   Eo *obj;

   eina_stringshare_del(getter);
   if (!get || (eolian_class_type_get(cl) != EOLIAN_CLASS_REGULAR)) return;
   if (!efl_isa(get(), EFL_UI_WIDGET_CLASS) || efl_isa(get(), EFL_UI_WIN_CLASS)) return;

   obj = efl_add(get(), win);
   klass = obj ? elm_widget_theme_klass_get(obj) : NULL;
   if (!klass) goto end;

   own = efl_ui_widget_style_get(obj);
   if (own && strcmp(own, "default"))
     {
        snprintf(group, sizeof(group), "efl/%s:%s", klass, own);
        eina_hash_set(declared, group, eolian_class_name_get(cl));
     }
   for (c = cl; c; c = eolian_class_parent_get(c))
     {
        Eina_Iterator *styles = eolian_class_styles_get(c);
        const Eolian_Style *st;

        EINA_ITERATOR_FOREACH(styles, st)
          {
             snprintf(group, sizeof(group), "efl/%s:%s", klass, eolian_style_name_get(st));
             eina_hash_set(declared, group, eolian_class_name_get(cl));
          }
        eina_iterator_free(styles);
     }
   /* The name itself, so groups of names no class loads are left alone. */
   snprintf(group, sizeof(group), "efl/%s:", klass);
   eina_hash_set(declared, group, eolian_class_name_get(cl));

 end:
   efl_del(obj);
}

static Eina_Bool
_internal_is(const char *group)
{
   int i;

   for (i = 0; _internal[i].group; i++)
     if (!strcmp(_internal[i].group, group)) return EINA_TRUE;
   return EINA_FALSE;
}

/* Says which styles of the default theme are for a class but declared by
   none, and returns how many. */
static int
_undeclared(Eina_Hash *declared)
{
   Eina_List *groups = edje_file_collection_list(elm_theme_list_item_path_get("default", NULL));
   const char *group, *colon;
   char klass[256];
   Eina_List *l;
   int n = 0;

   EINA_LIST_FOREACH(groups, l, group)
     {
        const char *who;

        if (strncmp(group, "efl/", 4)) continue;
        colon = strchr(group, ':');
        if (!colon || ((size_t)(colon - group) + 2 > sizeof(klass))) continue;
        memcpy(klass, group, colon - group + 1);
        klass[colon - group + 1] = '\0';
        who = eina_hash_find(declared, klass);
        if (!who) continue;
        if (eina_hash_find(declared, group) || _internal_is(group)) continue;

        fprintf(stderr, "%s: the default theme has %s, which no class declares\n",
                who, group);
        n++;
     }
   edje_file_collection_list_free(groups);
   return n;
}

/* Says which efl/ groups of the default theme lack a version, and returns how
   many. */
static int
_without_version(Eo *win)
{
   const char *path = elm_theme_list_item_path_get("default", NULL);
   Eina_List *groups = edje_file_collection_list(path);
   Evas_Object *edje = edje_object_add(evas_object_evas_get(win));
   const char *group;
   Eina_List *l;
   int i, n = 0;

   EINA_LIST_FOREACH(groups, l, group)
     {
        if (strncmp(group, "efl/", 4)) continue;
        for (i = 0; _unversioned[i]; i++)
          {
             if (!strcmp(_unversioned[i], group)) break;
          }
        if (_unversioned[i]) continue;
        if (!edje_object_file_set(edje, path, group))
          {
             fprintf(stderr, "%s: the default theme lists it, but it does not load\n", group);
             n++;
             continue;
          }
        if (edje_object_data_get(edje, "version")) continue;
        fprintf(stderr, "%s: the default theme has no version item for it\n", group);
        n++;
     }
   evas_object_del(edje);
   edje_file_collection_list_free(groups);
   return n;
}

int
main(int argc, char **argv)
{
   const Eolian_Class *cl;
   Eolian_State *eos;
   Eina_Iterator *classes;
   int i, missing = 0, checked = 0, undeclared, unversioned;
   Eina_Hash *declared;
   Eo *win;

   setenv("ELM_ENGINE", "buffer", 1);
   eolian_init();
   eos = eolian_state_new();
   for (i = 1; i < argc; i++)
     {
        if (!strcmp(argv[i], "-I") && (i + 1 < argc))
          eolian_state_directory_add(eos, argv[++i]);
     }
   if (!eolian_state_all_eo_files_parse(eos))
     {
        fprintf(stderr, "could not parse the .eo files\n");
        return 1;
     }

   elm_init(argc, argv);
   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC));

   declared = eina_hash_string_superfast_new(NULL);
   classes = eolian_state_classes_get(eos);
   EINA_ITERATOR_FOREACH(classes, cl)
     _class_collect(cl, win, declared);
   eina_iterator_free(classes);
   undeclared = _undeclared(declared);
   eina_hash_free(declared);
   printf("%d styles in the default theme not declared\n", undeclared);

   classes = eolian_state_classes_get(eos);
   EINA_ITERATOR_FOREACH(classes, cl)
     missing += _class_check(cl, win, &checked);
   eina_iterator_free(classes);

   printf("%d declared styles checked, %d not in the default theme\n", checked, missing);

   unversioned = _without_version(win);
   printf("%d efl/ groups of the default theme without a version\n", unversioned);

   efl_del(win);
   elm_shutdown();
   eolian_state_free(eos);
   eolian_shutdown();

   /* nothing declared is a check that checked nothing */
   return (missing || undeclared || unversioned || !checked) ? 1 : 0;
}
