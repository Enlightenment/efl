#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif


#define EFL_ACCESS_OBJECT_BETA
#define EFL_ACCESS_OBJECT_PROTECTED
#define EFL_ACCESS_ACTION_PROTECTED

#include <string.h>
#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_priv.h"
#include "efl_ui_suite.h"

static Evas_Object *g_win, *g_btn, *g_bg;

void generate_app(void)
{
   g_win = win_add(NULL, "Title", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_position_set(g_win, EINA_POSITION2D(100, 100));
   efl_gfx_entity_size_set(g_win, EINA_SIZE2D(100, 100));

   g_bg = efl_add(EFL_UI_BG_CLASS, g_win);

   g_btn = efl_add(EFL_UI_BUTTON_CLASS, g_win);

   efl_gfx_entity_visible_set(g_btn, EINA_TRUE);
   efl_gfx_entity_visible_set(g_bg, EINA_TRUE);
   efl_gfx_entity_visible_set(g_win, EINA_TRUE);
}

EFL_START_TEST(test_efl_access_app_obj_name_get)
{
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   ck_assert(root != NULL);

   const char *ret = NULL;

   elm_app_name_set("Test name");

   ret = efl_access_object_i18n_name_get(root);

   ck_assert_str_eq(ret, "Test name");

   efl_unref(root);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_i18n_name_get)
{
   generate_app();

   const char *name;

   name = efl_access_object_i18n_name_get(g_btn);

   if (name && name[0]) {
      ck_assert(0);
   }

   // Set name with additional text tags
   efl_text_set(g_btn, "Some<br>text");

   name = efl_access_object_i18n_name_get(g_btn);

   // Accessible name should have cleared tags
   ck_assert(name != NULL);
   ck_assert_str_eq(name, "Some\ntext");

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_i18n_name_set)
{
   generate_app();

   const char *name;

   efl_text_set(g_btn, "Other text");
   efl_access_object_i18n_name_set(g_btn, "Test name");

   name = efl_access_object_i18n_name_get(g_btn);

   ck_assert(name != NULL);
   ck_assert_str_eq(name, "Test name");

   efl_access_object_i18n_name_set(g_btn, NULL);
   name = efl_access_object_i18n_name_get(g_btn);

   ck_assert(name != NULL);
   ck_assert_str_eq(name, "Other text");

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_role_get)
{
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   Efl_Access_Role role;

   role = efl_access_object_role_get(root);

   ck_assert(role == EFL_ACCESS_ROLE_APPLICATION);

   efl_unref(root);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_role_set)
{
   generate_app();
   Efl_Access_Role role;

   efl_access_object_role_set(g_btn, EFL_ACCESS_ROLE_ACCELERATOR_LABEL);
   role = efl_access_object_role_get(g_btn);

   if (role != EFL_ACCESS_ROLE_ACCELERATOR_LABEL)
      ck_assert(0);

   efl_access_object_role_set(g_btn, EFL_ACCESS_ROLE_ENTRY);
   role = efl_access_object_role_get(g_btn);

   if (role != EFL_ACCESS_ROLE_ENTRY)
      ck_assert(0);

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_role_name_get)
{
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   const char *ret = NULL;

   ret = efl_access_object_role_name_get(root);

   ck_assert(ret != NULL);

   efl_unref(root);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_localized_role_name_get)
{
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   const char *ret = NULL;

   ret = efl_access_object_localized_role_name_get(root);

   ck_assert(ret != NULL);

   efl_unref(root);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_description_set)
{
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   const char *ret = NULL;

   const char *desc = "Test description";

   ret = efl_access_object_description_get(root);

   ck_assert(ret == NULL);

   efl_access_object_description_set(root, desc);
   ret = efl_access_object_description_get(root);

   ck_assert(ret != NULL);
   ck_assert_str_eq(ret, "Test description");

   efl_access_object_description_set(root, NULL);
   ret = efl_access_object_description_get(root);

   ck_assert(ret == NULL);

   efl_unref(root);
}
EFL_END_TEST

/* Test if initial description value is NULL */
EFL_START_TEST(test_efl_access_object_description_get)
{
   generate_app();

   const char *descr;
   descr = efl_access_object_description_get(g_bg);

   ck_assert(descr == NULL);

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_children_and_parent)
{
   generate_app();
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   Eina_List *child_list = NULL;

   child_list = access_children_list_get(root);

   //bg_child_list = efl_access_object_access_children_get(eina_list_nth(child_list, 0));

   ck_assert_int_eq(eina_list_count(child_list), 1);

   Eo *win = NULL;

   win = eina_list_nth(child_list, 0);

   ck_assert_ptr_ne(win, NULL);
   ck_assert_ptr_eq(win, g_win);

   eina_list_free(child_list);
   efl_unref(root);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_children_and_parent2)
{
   generate_app();
   Eo* root = efl_add_ref(ELM_ATSPI_APP_OBJECT_CLASS, NULL);

   Eo *win = NULL;

   Eina_List *root_children;
   root_children = access_children_list_get(root);
   win = eina_list_nth(root_children, 0);

   Eina_List *win_children;
   win_children = access_children_list_get(win);

   ck_assert(eina_list_count(win_children) == 1);

   Eo *btn = NULL;

   btn = eina_list_nth(win_children, 0);
   ck_assert(btn != NULL);
   ck_assert(btn == g_btn);

   eina_list_free(win_children);
   eina_list_free(root_children);
   efl_unref(root);
}
EFL_END_TEST

/* Initial value of translation domain should be NULL */
EFL_START_TEST(test_efl_access_object_translation_domain_get)
{
   generate_app();

   const char *domain;

   domain = efl_access_object_translation_domain_get(g_btn);

   ck_assert(domain == NULL);

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_translation_domain_set)
{
   generate_app();

   const char *domain;

   efl_access_object_translation_domain_set(g_btn, "Test translation_domain");
   domain = efl_access_object_translation_domain_get(g_btn);

   ck_assert(domain != NULL);
   ck_assert_str_eq(domain, "Test translation_domain");

   efl_access_object_translation_domain_set(g_btn, NULL);
   domain = efl_access_object_translation_domain_get(g_btn);

   ck_assert(domain == NULL);

}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_relationship_append)
{
   generate_app();

   Efl_Access_Relation *rel, *rel_to, *rel_from;
   Eina_Iterator *it;
   unsigned int i = 0;

   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_win);
   it = efl_access_object_relations_get(g_btn);

   ck_assert(it != NULL);

   rel_to = rel_from = NULL;
   EINA_ITERATOR_FOREACH(it, rel)
   {
      i++;

      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO)
        rel_to = rel;
      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM)
        rel_from = rel;
   }

   ck_assert(i >= 2);
   ck_assert(rel_to != NULL);
   ck_assert(eina_list_data_find(rel_to->objects, g_bg) != NULL);

   ck_assert(rel_from != NULL);
   ck_assert(eina_list_data_find(rel_from->objects, g_win) != NULL);

   eina_iterator_free(it);

   /* Check if append do not procude duplicated relations */
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_win);
   it = efl_access_object_relations_get(g_btn); i = 0;

   rel_to = rel_from = NULL;
   EINA_ITERATOR_FOREACH(it, rel)
   {
      i++;

      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO)
        rel_to = rel;
      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM)
        rel_from = rel;
   }

   ck_assert(rel_to != NULL);
   ck_assert(rel_to->objects != NULL);
   rel_to->objects = eina_list_remove(rel_to->objects, g_bg);
   ck_assert(eina_list_data_find(rel_to->objects, g_bg) == NULL);

   ck_assert(rel_from != NULL);
   ck_assert(rel_from->objects != NULL);
   rel_from->objects = eina_list_remove(rel_from->objects, g_win);
   ck_assert(eina_list_data_find(rel_from->objects, g_win) == NULL);

   eina_iterator_free(it);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_relationship_remove)
{
   generate_app();

   Efl_Access_Relation *rel, *rel_to, *rel_from;
   Eina_Iterator *it;
   unsigned int i = 0;

   /* Test if removal of single relationship works */
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_win);
   efl_access_object_relationship_remove(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   it = efl_access_object_relations_get(g_btn);

   ck_assert(it != NULL);

   rel_to = rel_from = NULL;
   EINA_ITERATOR_FOREACH(it, rel)
   {
      i++;

      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO)
        rel_to = rel;
      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM)
        rel_from = rel;
   }

   ck_assert(i >= 1);

   if (rel_to) ck_assert(eina_list_data_find(rel_to->objects, g_bg) == NULL);
   ck_assert(rel_from != NULL);
   ck_assert(eina_list_data_find(rel_from->objects, g_win) != NULL);

   eina_iterator_free(it);

   /* Test if removal of type relationship works */
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_win);
   efl_access_object_relationship_remove(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, NULL);
   it = efl_access_object_relations_get(g_btn); i = 0;

   rel_to = rel_from = NULL;
   EINA_ITERATOR_FOREACH(it, rel)
   {
      i++;

      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO)
        rel_to = rel;
      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM)
        rel_from = rel;
   }

   ck_assert(rel_to == NULL);
   ck_assert(rel_from != NULL);
   ck_assert(eina_list_data_find(rel_from->objects, g_win) != NULL);

   eina_iterator_free(it);

   /* Test if relationship is implicity removed when object is deleted */
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_bg);
   efl_del(g_bg);
   it = efl_access_object_relations_get(g_btn); i = 0;

   rel_to = rel_from = NULL;
   EINA_ITERATOR_FOREACH(it, rel)
   {
      i++;

      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO)
        rel_to = rel;
      if (rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM)
        rel_from = rel;
   }

   if (rel_to) ck_assert(eina_list_data_find(rel_to->objects, g_bg) == NULL);
   if (rel_from) ck_assert(eina_list_data_find(rel_from->objects, g_bg) == NULL);

   eina_iterator_free(it);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_relationships_clear)
{
   Efl_Access_Relation *rel;
   Eina_Iterator *it;

   generate_app();

   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_bg);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_TO, g_win);
   efl_access_object_relationship_append(g_btn, EFL_ACCESS_RELATION_TYPE_FLOWS_FROM, g_win);

   efl_access_object_relationships_clear(g_btn);

   it = efl_access_object_relations_get(g_btn);
   EINA_ITERATOR_FOREACH(it, rel)
   {
      ck_assert(!((rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO) && eina_list_data_find(rel->objects, g_bg)));
      ck_assert(!((rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM) && eina_list_data_find(rel->objects, g_bg)));
      ck_assert(!((rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_TO) && eina_list_data_find(rel->objects, g_win)));
      ck_assert(!((rel->type == EFL_ACCESS_RELATION_TYPE_FLOWS_FROM) && eina_list_data_find(rel->objects, g_win)));
   }
   eina_iterator_free(it);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_attribute_append)
{
   Eina_List *attr_list = NULL, *l = NULL;
   Efl_Access_Attribute *attr = NULL;
   generate_app();
   efl_access_object_attribute_append(g_btn, "color1", "red");
   efl_access_object_attribute_append(g_btn, "color2", "blue");
   efl_access_object_attribute_append(g_btn, "color3", "green");
   attr_list = efl_access_object_attributes_get(g_btn);

   ck_assert(attr_list != NULL);
   EINA_LIST_FOREACH(attr_list, l, attr)
     {
        if (!strcmp(attr->key, "color1"))
          ck_assert_str_eq(attr->value, "red");
        else if (!strcmp(attr->key, "color2"))
          ck_assert_str_eq(attr->value, "blue");
        else if (!strcmp(attr->key, "color3"))
          ck_assert_str_eq(attr->value, "green");
     }
   EINA_LIST_FREE(attr_list, attr)
     {
        eina_stringshare_del(attr->key);
        eina_stringshare_del(attr->value);
        free(attr);
     }
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_attributes_get)
{
   Eina_List *attr_list = NULL, *l = NULL;
   Efl_Access_Attribute *attr = NULL;
   generate_app();
   efl_access_object_attribute_append(g_btn, "color1", "red");
   efl_access_object_attribute_append(g_btn, "color2", "blue");
   efl_access_object_attribute_append(g_btn, "color3", "green");
   attr_list = efl_access_object_attributes_get(g_btn);

   ck_assert(attr_list != NULL);
   EINA_LIST_FOREACH(attr_list, l, attr)
     {
        if (!strcmp(attr->key, "color1"))
          ck_assert_str_eq(attr->value, "red");
        else if (!strcmp(attr->key, "color2"))
          ck_assert_str_eq(attr->value, "blue");
        else if (!strcmp(attr->key, "color3"))
          ck_assert_str_eq(attr->value, "green");
     }
   EINA_LIST_FREE(attr_list, attr)
     {
        eina_stringshare_del(attr->key);
        eina_stringshare_del(attr->value);
        free(attr);
     }
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_attribute_del)
{
   Eina_List *attr_list = NULL;
   Efl_Access_Attribute *attr = NULL;
   int count1 = 0;
   int count2 = 0;
   generate_app();
   efl_access_object_attribute_append(g_btn, "color1", "red");
   efl_access_object_attribute_append(g_btn, "color2", "blue");
   efl_access_object_attribute_append(g_btn, "color3", "green");
   attr_list = efl_access_object_attributes_get(g_btn);//default attributes are added again
   ck_assert(attr_list != NULL);
   count1 = eina_list_count(attr_list);
   EINA_LIST_FREE(attr_list, attr)
     {
        eina_stringshare_del(attr->key);
        eina_stringshare_del(attr->value);
        free(attr);
     }
   attr_list = NULL;
   efl_access_object_attribute_del(g_btn, "color4");//non existent key deletion
   efl_access_object_attribute_del(g_btn, "color3");//existing key deletion
   attr_list = efl_access_object_attributes_get(g_btn);
   ck_assert(attr_list != NULL);
   count2 = eina_list_count(attr_list);
   ck_assert(count1 == (count2+1));
   EINA_LIST_FREE(attr_list, attr)
     {
        eina_stringshare_del(attr->key);
        eina_stringshare_del(attr->value);
        free(attr);
     }
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_attributes_clear)
{
   Eina_List *attr_list = NULL;
   Efl_Access_Attribute *attr = NULL;
   generate_app();
   efl_access_object_attribute_append(g_btn, "color1", "red");
   efl_access_object_attribute_append(g_btn, "color2", "blue");
   efl_access_object_attribute_append(g_btn, "color3", "green");
   efl_access_object_attributes_clear(g_btn);
   attr_list = efl_access_object_attributes_get(g_btn);//default attributes are added again
   ck_assert(attr_list != NULL);
   ck_assert(eina_list_count(attr_list) <= 2);
   EINA_LIST_FREE(attr_list, attr)
     {
        eina_stringshare_del(attr->key);
        eina_stringshare_del(attr->value);
        free(attr);
     }
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_reading_info_type_set)
{
   Efl_Access_Reading_Info_Type reading_info;
   generate_app();
   efl_access_object_reading_info_type_set(g_btn, EFL_ACCESS_READING_INFO_TYPE_NAME|
                                           EFL_ACCESS_READING_INFO_TYPE_ROLE);
   reading_info = efl_access_object_reading_info_type_get(g_btn);
   ck_assert(reading_info & EFL_ACCESS_READING_INFO_TYPE_NAME);
   ck_assert(reading_info & EFL_ACCESS_READING_INFO_TYPE_ROLE);
}
EFL_END_TEST

EFL_START_TEST(test_efl_access_object_reading_info_type_get)
{
   Efl_Access_Reading_Info_Type reading_info;
   generate_app();
   reading_info = efl_access_object_reading_info_type_get(g_btn);
   ck_assert(reading_info == 0);
}
EFL_END_TEST

typedef struct
{
   const Efl_Event_Description *desc;
   Eo *object;
   int count;
   Efl_Access_Event_State_Changed_Data state;
   Efl_Access_Event_Geometry_Changed_Data geometry;
   Efl_Access_Event_Children_Changed_Data children;
   Eo *descendant;
   char property[32];
   char content[16];
   Eina_Bool inserted;
   size_t pos, len;
} Access_Notified;

/* Keeps a copy of what the last accessibility event said: the payload of an
 * event only lives for the duration of the callback. */
static void
_access_notified(void *data, const Efl_Event *ev)
{
   Access_Notified *got = data;

   got->count++;
   got->desc = ev->desc;
   got->object = ev->object;
   if (ev->desc == EFL_ACCESS_OBJECT_EVENT_STATE_CHANGED)
     got->state = *(Efl_Access_Event_State_Changed_Data *)ev->info;
   else if (ev->desc == EFL_ACCESS_OBJECT_EVENT_BOUNDS_CHANGED)
     got->geometry = *(Efl_Access_Event_Geometry_Changed_Data *)ev->info;
   else if (ev->desc == EFL_ACCESS_OBJECT_EVENT_CHILDREN_CHANGED)
     got->children = *(Efl_Access_Event_Children_Changed_Data *)ev->info;
   else if (ev->desc == EFL_ACCESS_OBJECT_EVENT_ACTIVE_DESCENDANT_CHANGED)
     got->descendant = ev->info;
   else if (ev->desc == EFL_ACCESS_OBJECT_EVENT_PROPERTY_CHANGED)
     eina_strlcpy(got->property, ev->info, sizeof(got->property));
   else if ((ev->desc == EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_INSERTED) ||
            (ev->desc == EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_REMOVED))
     {
        const Efl_Access_Text_Change_Info *change = ev->info;

        eina_strlcpy(got->content, change->content, sizeof(got->content));
        got->inserted = change->inserted;
        got->pos = change->pos;
        got->len = change->len;
     }
}

/* A widget outside elementary: a box that is also a checkable thing. It uses
 * nothing but the protected members of Efl.Access.Object. */
typedef struct
{
   Eina_Bool checked;
   /* NULL terminated, so eina_carray_iterator_new() can walk it. */
   Efl_Access_Object *exposed[3];
} External_Widget_Data;

static const Efl_Class *_external_widget_class_get(void);
#define EXTERNAL_WIDGET_CLASS _external_widget_class_get()

static Efl_Access_State_Set
_external_widget_state_set_get(const Eo *obj, External_Widget_Data *pd)
{
   Efl_Access_State_Set states = efl_access_object_state_set_get(efl_super(obj, EXTERNAL_WIDGET_CLASS));

   if (pd->checked) STATE_TYPE_SET(states, EFL_ACCESS_STATE_TYPE_CHECKED);
   return states;
}

/* The objects it exposes to a screen reader are not its widget children. */
static Eina_Iterator *
_external_widget_access_children_get(const Eo *obj EINA_UNUSED, External_Widget_Data *pd)
{
   if (!pd->exposed[0]) return NULL;
   return eina_carray_iterator_new((void **)pd->exposed);
}

static Eina_Bool
_external_widget_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(efl_access_object_state_set_get, _external_widget_state_set_get),
      EFL_OBJECT_OP_FUNC(efl_access_object_access_children_get, _external_widget_access_children_get),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _external_widget_class_desc = {
   EO_VERSION,
   "External_Widget",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(External_Widget_Data),
   _external_widget_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(_external_widget_class_get, &_external_widget_class_desc,
                 EFL_UI_BOX_CLASS, NULL);

/* Every notification builds the payload its event carries from plain
 * arguments, and says nothing about an object that is not part of the
 * accessibility tree. */
EFL_START_TEST(test_efl_access_object_notify)
{
   Access_Notified got;
   Efl_Access_Event_Handler *hdl;
   Eo *win, *obj, *child, *plain;
   int count;

   win = win_add(NULL, "notify", EFL_UI_WIN_TYPE_BASIC);
   obj = efl_add(EFL_UI_BUTTON_CLASS, win);
   child = efl_add(EFL_UI_BUTTON_CLASS, win);
   memset(&got, 0, sizeof(got));
   hdl = efl_access_object_event_handler_add(_access_notified, &got);

   efl_access_object_state_notify(obj, EFL_ACCESS_STATE_TYPE_CHECKED, EINA_TRUE);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_STATE_CHANGED);
   ck_assert_ptr_eq(got.object, obj);
   ck_assert_int_eq(got.state.type, EFL_ACCESS_STATE_TYPE_CHECKED);
   ck_assert_int_eq(got.state.new_value, EINA_TRUE);
   efl_access_object_state_notify(obj, EFL_ACCESS_STATE_TYPE_CHECKED, EINA_FALSE);
   ck_assert_int_eq(got.state.new_value, EINA_FALSE);
   ck_assert_int_eq(got.count, 2);

   efl_access_object_property_notify(obj, EFL_ACCESS_PROPERTY_DESCRIPTION);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_PROPERTY_CHANGED);
   ck_assert_str_eq(got.property, "description");
   ck_assert_int_eq(got.count, 3);
   /* not a property, nothing to announce */
   efl_access_object_property_notify(obj, (Efl_Access_Property)99);
   ck_assert_int_eq(got.count, 3);

   efl_access_object_bounds_notify(obj, EINA_RECT(1, 2, 30, 40));
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_BOUNDS_CHANGED);
   ck_assert_int_eq(got.geometry.x, 1);
   ck_assert_int_eq(got.geometry.y, 2);
   ck_assert_int_eq(got.geometry.width, 30);
   ck_assert_int_eq(got.geometry.height, 40);

   efl_access_object_children_notify(obj, EINA_TRUE, child);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_CHILDREN_CHANGED);
   ck_assert_int_eq(got.children.is_added, EINA_TRUE);
   ck_assert_ptr_eq(got.children.child, child);
   efl_access_object_children_notify(obj, EINA_FALSE, child);
   ck_assert_int_eq(got.children.is_added, EINA_FALSE);
   ck_assert_int_eq(got.count, 6);
   /* a child that is not there cannot come or go; one that is out of the tree neither */
   efl_access_object_children_notify(obj, EINA_TRUE, NULL);
   ck_assert_int_eq(got.count, 6);
   /* changing the access type is announced by itself */
   efl_access_object_access_type_set(child, EFL_ACCESS_TYPE_DISABLED);
   count = got.count;
   efl_access_object_children_notify(obj, EINA_TRUE, child);
   ck_assert_int_eq(got.count, count);
   efl_access_object_access_type_set(child, EFL_ACCESS_TYPE_REGULAR);
   /* an object that is no access object is neither a child nor a descendant */
   plain = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   ck_assert_ptr_nonnull(plain);
   efl_access_object_children_notify(obj, EINA_TRUE, plain);
   efl_access_object_active_descendant_notify(obj, plain);
   ck_assert_int_eq(got.count, count);
   /* forget those announcements, the counts below start again from the notifications */
   got.count = 6;

   efl_access_object_active_descendant_notify(obj, child);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_ACTIVE_DESCENDANT_CHANGED);
   ck_assert_ptr_eq(got.descendant, child);

   efl_access_object_selection_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_SELECTION_EVENT_ACCESS_SELECTION_CHANGED);
   ck_assert_ptr_eq(got.object, obj);
   efl_access_object_visible_data_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_VISIBLE_DATA_CHANGED);
   efl_access_object_added_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_ADDED);
   efl_access_object_removed_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_REMOVED);
   ck_assert_int_eq(got.count, 11);

   efl_access_object_text_caret_moved_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_CARET_MOVED);
   efl_access_object_text_selection_notify(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_SELECTION_CHANGED);
   efl_access_object_text_changed_notify(obj, EINA_TRUE, "abc", 5, 3);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_INSERTED);
   ck_assert_str_eq(got.content, "abc");
   ck_assert_int_eq(got.inserted, EINA_TRUE);
   ck_assert_int_eq(got.pos, 5);
   ck_assert_int_eq(got.len, 3);
   efl_access_object_text_changed_notify(obj, EINA_FALSE, "bc", 6, 2);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_TEXT_EVENT_ACCESS_TEXT_REMOVED);
   ck_assert_str_eq(got.content, "bc");
   ck_assert_int_eq(got.inserted, EINA_FALSE);
   ck_assert_int_eq(got.pos, 6);
   ck_assert_int_eq(got.len, 2);
   ck_assert_int_eq(got.count, 15);

   /* the installed shorthands are the same notifications */
   efl_access_state_changed_signal_emit(obj, EFL_ACCESS_STATE_TYPE_SELECTED, EINA_TRUE);
   ck_assert_int_eq(got.state.type, EFL_ACCESS_STATE_TYPE_SELECTED);
   efl_access_bounds_changed_signal_emit(obj, 7, 8, 9, 10);
   ck_assert_int_eq(got.geometry.height, 10);
   efl_access_value_changed_signal_emit(obj);
   ck_assert_str_eq(got.property, "value");
   efl_access_i18n_name_changed_signal_emit(obj);
   ck_assert_str_eq(got.property, "i18n_name");
   efl_access_role_changed_signal_emit(obj);
   ck_assert_str_eq(got.property, "role");
   efl_access_parent_changed_signal_emit(obj);
   ck_assert_str_eq(got.property, "parent");
   efl_access_children_changed_added_signal_emit(obj, child);
   ck_assert_int_eq(got.children.is_added, EINA_TRUE);
   efl_access_children_changed_del_signal_emit(obj, child);
   ck_assert_int_eq(got.children.is_added, EINA_FALSE);
   efl_access_removed(obj);
   ck_assert_ptr_eq(got.desc, EFL_ACCESS_OBJECT_EVENT_REMOVED);
   ck_assert_int_eq(got.count, 24);

   /* an object outside the accessibility tree announces nothing */
   efl_access_object_access_type_set(obj, EFL_ACCESS_TYPE_SKIPPED);
   count = got.count;
   efl_access_object_state_notify(obj, EFL_ACCESS_STATE_TYPE_CHECKED, EINA_TRUE);
   efl_access_object_property_notify(obj, EFL_ACCESS_PROPERTY_ROLE);
   efl_access_object_bounds_notify(obj, EINA_RECT(0, 0, 1, 1));
   efl_access_object_visible_data_notify(obj);
   efl_access_object_selection_notify(obj);
   efl_access_object_text_changed_notify(obj, EINA_TRUE, "x", 0, 1);
   ck_assert_int_eq(got.count, count);

   efl_access_object_event_handler_del(hdl);
   efl_del(win);
}
EFL_END_TEST

/* What a widget written outside elementary does with the protected API: say
 * which states it has, and announce each change as it happens. */
EFL_START_TEST(test_efl_access_external_widget)
{
   Access_Notified got;
   Efl_Access_Event_Handler *hdl;
   External_Widget_Data *pd;
   Eo *win, *obj;

   win = win_add(NULL, "external", EFL_UI_WIN_TYPE_BASIC);
   obj = efl_add(EXTERNAL_WIDGET_CLASS, win);
   ck_assert_ptr_ne(obj, NULL);
   /* a box is skipped by default; this one is something a screen reader reads */
   efl_access_object_access_type_set(obj, EFL_ACCESS_TYPE_REGULAR);
   ck_assert(!STATE_TYPE_GET(efl_access_object_state_set_get(obj), EFL_ACCESS_STATE_TYPE_CHECKED));

   memset(&got, 0, sizeof(got));
   hdl = efl_access_object_event_handler_add(_access_notified, &got);

   pd = efl_data_scope_get(obj, EXTERNAL_WIDGET_CLASS);
   pd->checked = EINA_TRUE;
   efl_access_object_state_notify(obj, EFL_ACCESS_STATE_TYPE_CHECKED, EINA_TRUE);
   ck_assert_ptr_eq(got.object, obj);
   ck_assert_int_eq(got.state.type, EFL_ACCESS_STATE_TYPE_CHECKED);
   ck_assert_int_eq(got.state.new_value, EINA_TRUE);
   ck_assert(STATE_TYPE_GET(efl_access_object_state_set_get(obj), EFL_ACCESS_STATE_TYPE_CHECKED));

   efl_access_object_i18n_name_set(obj, "toggle");
   efl_access_object_property_notify(obj, EFL_ACCESS_PROPERTY_NAME);
   ck_assert_str_eq(got.property, "i18n_name");
   ck_assert_str_eq(efl_access_object_i18n_name_get(obj), "toggle");

   efl_access_object_event_handler_del(hdl);
   efl_del(win);
}
EFL_END_TEST

/* A container outside elementary says which objects it exposes, in which
 * order, by returning an iterator it does not have to drain. */
EFL_START_TEST(test_efl_access_children_override)
{
   External_Widget_Data *pd;
   Eina_Iterator *it;
   Eina_List *l;
   Eo *win, *ext, *a, *b, *other, *got;

   win = win_add(NULL, "exposed", EFL_UI_WIN_TYPE_BASIC);
   ext = efl_add(EXTERNAL_WIDGET_CLASS, win);
   a = efl_add(EFL_UI_BUTTON_CLASS, ext);
   b = efl_add(EFL_UI_BUTTON_CLASS, ext);
   other = efl_add(EFL_UI_BUTTON_CLASS, ext);
   pd = efl_data_scope_get(ext, EXTERNAL_WIDGET_CLASS);

   /* nothing exposed: no iterator, and no index either */
   ck_assert_ptr_eq(efl_access_object_access_children_get(ext), NULL);
   ck_assert_int_eq(efl_access_object_index_in_parent_get(a), -1);

   pd->exposed[0] = b;
   pd->exposed[1] = a;
   l = access_children_list_get(ext);
   ck_assert_int_eq(eina_list_count(l), 2);
   ck_assert_ptr_eq(eina_list_nth(l, 0), b);
   ck_assert_ptr_eq(eina_list_nth(l, 1), a);
   eina_list_free(l);

   /* freeing the iterator before its end is part of the contract */
   it = efl_access_object_access_children_get(ext);
   ck_assert(eina_iterator_next(it, (void **)&got));
   ck_assert_ptr_eq(got, b);
   eina_iterator_free(it);

   /* what a child is in its parent follows what the parent exposes */
   ck_assert_int_eq(efl_access_object_index_in_parent_get(b), 0);
   ck_assert_int_eq(efl_access_object_index_in_parent_get(a), 1);
   ck_assert_int_eq(efl_access_object_index_in_parent_get(other), -1);
   efl_del(win);
}
EFL_END_TEST

/* Without an override, the accessible children of a widget are its widget
 * children: one that is disabled is left out with its subtree, one that is
 * skipped is replaced by its own accessible children. */
EFL_START_TEST(test_efl_access_children_default)
{
   Eina_Iterator *it;
   Eina_List *l;
   Eo *win, *box, *a, *b, *inner, *d, *got;

   win = win_add(NULL, "default", EFL_UI_WIN_TYPE_BASIC);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   a = efl_add(EFL_UI_BUTTON_CLASS, box);
   b = efl_add(EFL_UI_BUTTON_CLASS, box);
   inner = efl_add(EFL_UI_BOX_CLASS, box);
   d = efl_add(EFL_UI_BUTTON_CLASS, inner);
   efl_pack_end(box, a);
   efl_pack_end(box, b);
   efl_pack_end(box, inner);
   efl_pack_end(inner, d);
   /* a box is skipped by default */
   efl_access_object_access_type_set(inner, EFL_ACCESS_TYPE_REGULAR);

   l = access_children_list_get(box);
   ck_assert_int_eq(eina_list_count(l), 3);
   ck_assert_ptr_eq(eina_list_nth(l, 0), a);
   ck_assert_ptr_eq(eina_list_nth(l, 1), b);
   ck_assert_ptr_eq(eina_list_nth(l, 2), inner);
   eina_list_free(l);

   /* the iterator owns what it walks: freeing it early leaks nothing */
   it = efl_access_object_access_children_get(box);
   ck_assert(eina_iterator_next(it, (void **)&got));
   ck_assert_ptr_eq(got, a);
   eina_iterator_free(it);

   efl_access_object_access_type_set(b, EFL_ACCESS_TYPE_DISABLED);
   efl_access_object_access_type_set(inner, EFL_ACCESS_TYPE_SKIPPED);
   l = access_children_list_get(box);
   ck_assert_int_eq(eina_list_count(l), 2);
   ck_assert_ptr_eq(eina_list_nth(l, 0), a);
   ck_assert_ptr_eq(eina_list_nth(l, 1), d);
   eina_list_free(l);
   efl_del(win);
}
EFL_END_TEST

/* What a screen reader is told each unified widget is. These used to fall
 * through to the generic filler role of Efl.Ui.Layout_Base, which says
 * nothing about what can be done with the widget. */
EFL_START_TEST(test_efl_ui_widget_roles)
{
   static const struct {
      const Efl_Class *(*klass)(void);
      Efl_Access_Role role;
   } expected[] = {
      { efl_ui_list_class_get, EFL_ACCESS_ROLE_LIST },
      { efl_ui_grid_class_get, EFL_ACCESS_ROLE_TREE_TABLE },
      { efl_ui_list_view_class_get, EFL_ACCESS_ROLE_LIST },
      { efl_ui_grid_view_class_get, EFL_ACCESS_ROLE_TREE_TABLE },
      { efl_ui_list_default_item_class_get, EFL_ACCESS_ROLE_LIST_ITEM },
      { efl_ui_grid_default_item_class_get, EFL_ACCESS_ROLE_LIST_ITEM },
      { efl_ui_tab_bar_class_get, EFL_ACCESS_ROLE_PAGE_TAB_LIST },
      { efl_ui_tab_bar_default_item_class_get, EFL_ACCESS_ROLE_PAGE_TAB },
      { efl_ui_popup_class_get, EFL_ACCESS_ROLE_DIALOG },
      { efl_ui_alert_popup_class_get, EFL_ACCESS_ROLE_ALERT },
      { efl_ui_datepicker_class_get, EFL_ACCESS_ROLE_DATE_EDITOR },
      { efl_ui_timepicker_class_get, EFL_ACCESS_ROLE_DATE_EDITOR },
      { efl_ui_navigation_bar_class_get, EFL_ACCESS_ROLE_HEADER },
      { efl_ui_separator_class_get, EFL_ACCESS_ROLE_SEPARATOR },
      { efl_ui_scroller_class_get, EFL_ACCESS_ROLE_SCROLL_PANE },
      { efl_ui_tags_class_get, EFL_ACCESS_ROLE_PANEL },
      { efl_ui_textpath_class_get, EFL_ACCESS_ROLE_LABEL },
      { efl_ui_vg_animation_class_get, EFL_ACCESS_ROLE_ANIMATION },
      { efl_ui_spin_class_get, EFL_ACCESS_ROLE_SPIN_BUTTON },
   };
   unsigned int i;
   Eo *win;

   win = win_add(NULL, "roles", EFL_UI_WIN_TYPE_BASIC);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(expected); i++)
     {
        Eo *obj = efl_add(expected[i].klass(), win);

        ck_assert_msg(obj != NULL, "could not create %s", efl_class_name_get(expected[i].klass()));
        ck_assert_msg(efl_access_object_role_get(obj) == expected[i].role,
                      "%s has role %d, expected %d", efl_class_name_get(obj),
                      efl_access_object_role_get(obj), expected[i].role);
        efl_del(obj);
     }
}
EFL_END_TEST

static int _value_changes;

static void
_count_value_change(void *data EINA_UNUSED, const Efl_Event *ev)
{
   if ((ev->desc == EFL_ACCESS_OBJECT_EVENT_PROPERTY_CHANGED) &&
       ev->info && !strcmp(ev->info, "value"))
     _value_changes++;
}

/* Widgets whose value a screen reader reads announce when it changes, and a
 * spin, which has nothing to do, answers that it has no actions. */
EFL_START_TEST(test_efl_ui_value_announced)
{
   Efl_Access_Event_Handler *hdl;
   Eina_Bool atspi = elm_config_atspi_mode_get();
   Eo *win, *progress, *spin, *spin_button;

   win = win_add(NULL, "values", EFL_UI_WIN_TYPE_BASIC);
   progress = efl_add(EFL_UI_PROGRESSBAR_CLASS, win);
   spin = efl_add(EFL_UI_SPIN_CLASS, win);
   spin_button = efl_add(EFL_UI_SPIN_BUTTON_CLASS, win);

   ck_assert_int_eq(efl_access_action_count_get(spin), 0);

   elm_config_atspi_mode_set(EINA_TRUE);
   _value_changes = 0;
   hdl = efl_access_object_event_handler_add(_count_value_change, NULL);
   efl_ui_range_value_set(progress, 0.5);
   ck_assert_int_eq(_value_changes, 1);
   efl_ui_range_value_set(spin, 3);
   ck_assert_int_eq(_value_changes, 2);
   efl_ui_range_value_set(spin_button, 4);
   ck_assert_int_eq(_value_changes, 3);
   efl_access_object_event_handler_del(hdl);
   elm_config_atspi_mode_set(atspi);
}
EFL_END_TEST

static int _selected_changes;
static int _selection_changes;
static Eo *_selection_changed_object;

static void
_count_selected_change(void *data EINA_UNUSED, const Efl_Event *ev)
{
   const Efl_Access_Event_State_Changed_Data *info = ev->info;

   if ((ev->desc == EFL_ACCESS_OBJECT_EVENT_STATE_CHANGED) &&
       (info->type == EFL_ACCESS_STATE_TYPE_SELECTED))
     _selected_changes++;
   else if (ev->desc == EFL_ACCESS_SELECTION_EVENT_ACCESS_SELECTION_CHANGED)
     {
        _selection_changes++;
        _selection_changed_object = ev->object;
     }
}

/* A container raises selection_changed once the main loop is idle again, and
 * announces it as it does. */
static void
_selection_settle(void)
{
   int i;

   for (i = 0; i < 5; i++) ecore_main_loop_iterate();
}

static int
_access_action_id_get(Eo *obj, const char *action)
{
   int i;

   for (i = 0; i < efl_access_action_count_get(obj); i++)
     {
        if (!strcmp(efl_access_action_name_get(obj, i), action)) return i;
     }
   return -1;
}

static void
_count_event(void *data, const Efl_Event *ev EINA_UNUSED)
{
   (*(int *) data)++;
}

/* An item in a list says it can be selected and whether it is, announces
 * the change, and a screen reader can select or activate it. */
EFL_START_TEST(test_efl_ui_item_accessible)
{
   Efl_Access_Event_Handler *hdl;
   Eina_Bool atspi = elm_config_atspi_mode_get();
   Eo *win, *list, *item;
   int clicked = 0, select_id, activate_id;

   win = win_add(NULL, "items", EFL_UI_WIN_TYPE_BASIC);
   list = efl_add(EFL_UI_LIST_CLASS, win);
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
   efl_pack_end(list, item);
   efl_event_callback_add(item, EFL_INPUT_EVENT_CLICKED, _count_event, &clicked);

   ck_assert(STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTABLE));
   ck_assert(!STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTED));

   elm_config_atspi_mode_set(EINA_TRUE);
   _selected_changes = 0;
   _selection_changes = 0;
   hdl = efl_access_object_event_handler_add(_count_selected_change, NULL);
   efl_ui_selectable_selected_set(item, EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(_selected_changes, 1);
   /* the list says that its selection changed too */
   ck_assert_int_eq(_selection_changes, 1);
   ck_assert_ptr_eq(_selection_changed_object, list);
   ck_assert(STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTED));
   efl_ui_selectable_selected_set(item, EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(_selection_changes, 1);
   efl_ui_selectable_selected_set(item, EINA_FALSE);
   _selection_settle();
   ck_assert_int_eq(_selected_changes, 2);
   ck_assert_int_eq(_selection_changes, 2);
   efl_access_object_event_handler_del(hdl);
   elm_config_atspi_mode_set(atspi);

   select_id = _access_action_id_get(item, "select");
   activate_id = _access_action_id_get(item, "activate");
   ck_assert_int_ge(select_id, 0);
   ck_assert_int_ge(activate_id, 0);

   ck_assert(efl_access_action_do(item, select_id));
   ck_assert_int_eq(efl_ui_selectable_selected_get(item), EINA_TRUE);
   ck_assert(efl_access_action_do(item, activate_id));
   ck_assert_int_eq(clicked, 1);
}
EFL_END_TEST

/* A list announces one change of its selection for each one it raises
 * selection_changed for, whatever the number of items that changed state. */
static void
_list_selection_check(Eo *list, Eo **items, Efl_Ui_Select_Mode mode)
{
   int changes = 0;

   efl_ui_multi_selectable_select_mode_set(list, mode);
   _selection_settle();
   efl_event_callback_add(list, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_event, &changes);
   _selected_changes = 0;
   _selection_changes = 0;

   efl_ui_selectable_selected_set(items[0], EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(_selection_changes, 1);
   ck_assert_int_eq(changes, 1);

   /* in single mode this deselects the first one: still one change */
   efl_ui_selectable_selected_set(items[1], EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(_selection_changes, 2);
   ck_assert_int_eq(changes, 2);
   ck_assert_int_eq(_selected_changes, (mode == EFL_UI_SELECT_MODE_SINGLE) ? 3 : 2);

   efl_ui_selectable_selected_set(items[1], EINA_FALSE);
   _selection_settle();
   ck_assert_int_eq(_selection_changes, 3);
   ck_assert_int_eq(changes, 3);

   /* one change, whatever the number of items it takes */
   if (mode == EFL_UI_SELECT_MODE_MULTI)
     {
        efl_ui_multi_selectable_all_select(list);
        _selection_settle();
        ck_assert_int_eq(_selection_changes, 4);
        ck_assert_int_eq(changes, 4);
        efl_ui_multi_selectable_all_unselect(list);
        _selection_settle();
        ck_assert_int_eq(_selection_changes, 5);
        ck_assert_int_eq(changes, 5);
     }
   efl_event_callback_del(list, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_event, &changes);
}

EFL_START_TEST(test_efl_ui_item_selection_announced)
{
   Efl_Access_Event_Handler *hdl;
   Eina_Bool atspi = elm_config_atspi_mode_get();
   Eo *win, *list, *items[3];
   int i;

   win = win_add(NULL, "announced", EFL_UI_WIN_TYPE_BASIC);
   list = efl_add(EFL_UI_LIST_CLASS, win);
   for (i = 0; i < 3; i++)
     {
        items[i] = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
        efl_pack_end(list, items[i]);
     }
   elm_config_atspi_mode_set(EINA_TRUE);
   hdl = efl_access_object_event_handler_add(_count_selected_change, NULL);

   _list_selection_check(list, items, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_multi_selectable_all_unselect(list);
   _selection_settle();
   _list_selection_check(list, items, EFL_UI_SELECT_MODE_MULTI);

   efl_access_object_event_handler_del(hdl);
   elm_config_atspi_mode_set(atspi);
   efl_del(win);
}
EFL_END_TEST

/* A handler of selection_changed that adds an item to the list does not make
 * the list miss the announcement of the change it is called for. */
static void
_pack_on_selection_changed(void *data, const Efl_Event *ev)
{
   Eo **extra = data;

   if (*extra) return;
   *extra = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, ev->object);
   efl_pack_end(ev->object, *extra);
}

EFL_START_TEST(test_efl_ui_item_selection_announced_while_packing)
{
   Efl_Access_Event_Handler *hdl;
   Eina_Bool atspi = elm_config_atspi_mode_get();
   Eo *win, *list, *item, *extra = NULL;

   win = win_add(NULL, "packing", EFL_UI_WIN_TYPE_BASIC);
   list = efl_add(EFL_UI_LIST_CLASS, win);
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
   efl_pack_end(list, item);
   efl_event_callback_add(list, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _pack_on_selection_changed, &extra);
   elm_config_atspi_mode_set(EINA_TRUE);
   hdl = efl_access_object_event_handler_add(_count_selected_change, NULL);
   _selection_changes = 0;

   efl_ui_selectable_selected_set(item, EINA_TRUE);
   _selection_settle();
   ck_assert_ptr_ne(extra, NULL);
   ck_assert_int_eq(_selection_changes, 1);
   efl_ui_selectable_selected_set(extra, EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(_selection_changes, 2);

   efl_access_object_event_handler_del(hdl);
   elm_config_atspi_mode_set(atspi);
   efl_del(win);
}
EFL_END_TEST

/* A tab bar announces its selection for each selection_changed it raises,
 * as a list does. When the selected tab is unselected and the fallback tab
 * takes over, it raises it twice, once for the fallback tab being selected
 * and once more as the unselection that triggered it ends, and so there are
 * two announcements. */
EFL_START_TEST(test_efl_ui_tab_bar_selection_announced)
{
   Efl_Access_Event_Handler *hdl;
   Eina_Bool atspi = elm_config_atspi_mode_get();
   Eo *win, *bar, *tabs[3];
   int i, changes = 0;

   win = win_add(NULL, "tabs", EFL_UI_WIN_TYPE_BASIC);
   bar = efl_add(EFL_UI_TAB_BAR_CLASS, win);
   for (i = 0; i < 3; i++)
     {
        tabs[i] = efl_add(EFL_UI_TAB_BAR_DEFAULT_ITEM_CLASS, bar);
        efl_pack_end(bar, tabs[i]);
     }
   efl_ui_selectable_fallback_selection_set(bar, tabs[0]);
   efl_event_callback_add(bar, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_event, &changes);
   elm_config_atspi_mode_set(EINA_TRUE);
   hdl = efl_access_object_event_handler_add(_count_selected_change, NULL);
   _selection_changes = 0;

   efl_ui_selectable_selected_set(tabs[1], EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(changes, 1);
   ck_assert_int_eq(_selection_changes, 1);
   ck_assert_ptr_eq(_selection_changed_object, bar);

   /* the first tab is deselected as the second is selected: one change */
   efl_ui_selectable_selected_set(tabs[2], EINA_TRUE);
   _selection_settle();
   ck_assert_int_eq(changes, 2);
   ck_assert_int_eq(_selection_changes, 2);

   efl_ui_selectable_selected_set(tabs[2], EINA_FALSE);
   _selection_settle();
   ck_assert(efl_ui_selectable_selected_get(tabs[0]));
   ck_assert_int_eq(changes, 4);
   ck_assert_int_eq(_selection_changes, 4);

   efl_access_object_event_handler_del(hdl);
   elm_config_atspi_mode_set(atspi);
   efl_del(win);
}
EFL_END_TEST

/* An item that cannot be selected does not say it can, and the actions that
 * would select it report that nothing happened. */
EFL_START_TEST(test_efl_ui_item_accessible_unavailable)
{
   Eo *win, *list, *item;
   int select_id, activate_id;

   win = win_add(NULL, "unavailable", EFL_UI_WIN_TYPE_BASIC);
   list = efl_add(EFL_UI_LIST_CLASS, win);
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
   efl_pack_end(list, item);
   select_id = _access_action_id_get(item, "select");
   activate_id = _access_action_id_get(item, "activate");

   efl_ui_widget_disabled_set(item, EINA_TRUE);
   ck_assert(!STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTABLE));
   ck_assert(!efl_access_action_do(item, select_id));
   ck_assert(!efl_ui_selectable_selected_get(item));
   ck_assert(!efl_access_action_do(item, activate_id));
   efl_ui_widget_disabled_set(item, EINA_FALSE);
   ck_assert(STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTABLE));

   efl_ui_multi_selectable_select_mode_set(list, EFL_UI_SELECT_MODE_NONE);
   ck_assert(!STATE_TYPE_GET(efl_access_object_state_set_get(item), EFL_ACCESS_STATE_TYPE_SELECTABLE));
   ck_assert(!efl_access_action_do(item, select_id));
   ck_assert(!efl_ui_selectable_selected_get(item));
   efl_ui_multi_selectable_select_mode_set(list, EFL_UI_SELECT_MODE_SINGLE);
   ck_assert(efl_access_action_do(item, select_id));
   ck_assert(efl_ui_selectable_selected_get(item));
   efl_del(win);
}
EFL_END_TEST

void efl_ui_test_atspi(TCase *tc)
{
   tcase_add_test(tc, test_efl_access_app_obj_name_get);
   tcase_add_test(tc, test_efl_access_object_i18n_name_get);
   tcase_add_test(tc, test_efl_access_object_i18n_name_set);
   tcase_add_test(tc, test_efl_access_object_role_get);
   tcase_add_test(tc, test_efl_access_object_role_set);
   tcase_add_test(tc, test_efl_access_object_role_name_get);
   tcase_add_test(tc, test_efl_access_object_localized_role_name_get);
   tcase_add_test(tc, test_efl_access_object_description_set);
   tcase_add_test(tc, test_efl_access_object_description_get);
   tcase_add_test(tc, test_efl_access_children_and_parent);
   tcase_add_test(tc, test_efl_access_children_and_parent2);
   tcase_add_test(tc, test_efl_access_object_translation_domain_get);
   tcase_add_test(tc, test_efl_access_object_translation_domain_set);
   tcase_add_test(tc, test_efl_access_object_relationship_append);
   tcase_add_test(tc, test_efl_access_object_relationship_remove);
   tcase_add_test(tc, test_efl_access_object_relationships_clear);
   tcase_add_test(tc, test_efl_access_object_attribute_append);
   tcase_add_test(tc, test_efl_access_object_attributes_get);
   tcase_add_test(tc, test_efl_access_object_attribute_del);
   tcase_add_test(tc, test_efl_access_object_attributes_clear);
   tcase_add_test(tc, test_efl_access_object_reading_info_type_set);
   tcase_add_test(tc, test_efl_access_object_reading_info_type_get);
   tcase_add_test(tc, test_efl_access_object_notify);
   tcase_add_test(tc, test_efl_access_external_widget);
   tcase_add_test(tc, test_efl_access_children_override);
   tcase_add_test(tc, test_efl_access_children_default);
   tcase_add_test(tc, test_efl_ui_widget_roles);
   tcase_add_test(tc, test_efl_ui_value_announced);
   tcase_add_test(tc, test_efl_ui_item_accessible);
   tcase_add_test(tc, test_efl_ui_item_selection_announced);
   tcase_add_test(tc, test_efl_ui_item_selection_announced_while_packing);
   tcase_add_test(tc, test_efl_ui_tab_bar_selection_announced);
   tcase_add_test(tc, test_efl_ui_item_accessible_unavailable);
}
